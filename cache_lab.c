#define WIN32_LEAN_AND_MEAN

#include <windows.h>
#include <malloc.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static LARGE_INTEGER g_qpc_freq;
static volatile uint64_t g_sink64;
static volatile uintptr_t g_sink_ptr;

static double seconds_now(void) {
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return (double)t.QuadPart / (double)g_qpc_freq.QuadPart;
}

static void *xaligned_malloc(size_t alignment, size_t bytes) {
    void *p = _aligned_malloc(bytes, alignment);
    if (p == NULL) {
        fprintf(stderr, "allocation failed: %zu bytes\n", bytes);
        exit(1);
    }
    return p;
}

static void try_pin_thread(void) {
    SetThreadAffinityMask(GetCurrentThread(), (DWORD_PTR)1);
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
}

static void address_demo(void) {
    int a[8];
    double d[4];
    int m[2][4];

    puts("\n== 1. Address demo ==");
    puts("int array:");
    for (int i = 0; i < 8; i++) {
        uintptr_t cur = (uintptr_t)&a[i];
        uintptr_t prev = i == 0 ? cur : (uintptr_t)&a[i - 1];
        printf("  &a[%d] = %p, delta = %llu bytes\n",
               i, (void *)&a[i], (unsigned long long)(cur - prev));
    }

    puts("double array:");
    for (int i = 0; i < 4; i++) {
        uintptr_t cur = (uintptr_t)&d[i];
        uintptr_t prev = i == 0 ? cur : (uintptr_t)&d[i - 1];
        printf("  &d[%d] = %p, delta = %llu bytes\n",
               i, (void *)&d[i], (unsigned long long)(cur - prev));
    }

    puts("2D int array, C row-major layout:");
    for (int i = 0; i < 2; i++) {
        for (int j = 0; j < 4; j++) {
            printf("  &m[%d][%d] = %p\n", i, j, (void *)&m[i][j]);
        }
    }
}

static double row_scan(const int *a, size_t n, uint64_t *out_sum) {
    const volatile int *v = (const volatile int *)a;
    uint64_t sum = 0;
    double t0 = seconds_now();

    for (size_t i = 0; i < n; i++) {
        size_t base = i * n;
        for (size_t j = 0; j < n; j++) {
            sum += (uint32_t)v[base + j];
        }
    }

    double t1 = seconds_now();
    *out_sum = sum;
    g_sink64 = sum;
    return t1 - t0;
}

static double col_scan(const int *a, size_t n, uint64_t *out_sum) {
    const volatile int *v = (const volatile int *)a;
    uint64_t sum = 0;
    double t0 = seconds_now();

    for (size_t j = 0; j < n; j++) {
        for (size_t i = 0; i < n; i++) {
            sum += (uint32_t)v[i * n + j];
        }
    }

    double t1 = seconds_now();
    *out_sum = sum;
    g_sink64 = sum;
    return t1 - t0;
}

static void row_col_demo(size_t n) {
    size_t count = n * n;
    size_t bytes = count * sizeof(int);
    int *a = (int *)xaligned_malloc(64, bytes);

    puts("\n== 2. Row-major vs column-major scan ==");
    printf("matrix: %zu x %zu int, %.1f MiB\n", n, n, (double)bytes / 1048576.0);

    for (size_t i = 0; i < count; i++) {
        a[i] = (int)(i & 1023u);
    }

    uint64_t sum1 = 0;
    uint64_t sum2 = 0;
    double row_t = row_scan(a, n, &sum1);
    double col_t = col_scan(a, n, &sum2);

    printf("row scan:    %8.3f ms, sum = %llu\n",
           row_t * 1000.0, (unsigned long long)sum1);
    printf("column scan: %8.3f ms, sum = %llu\n",
           col_t * 1000.0, (unsigned long long)sum2);
    printf("column / row = %.2fx\n", col_t / row_t);

    _aligned_free(a);
}

static double stride_scan(const uint64_t *a, size_t n, size_t stride, uint64_t *out_sum) {
    const volatile uint64_t *v = (const volatile uint64_t *)a;
    uint64_t sum = 0;
    double t0 = seconds_now();

    for (size_t offset = 0; offset < stride; offset++) {
        for (size_t i = offset; i < n; i += stride) {
            sum += v[i];
        }
    }

    double t1 = seconds_now();
    *out_sum = sum;
    g_sink64 = sum;
    return t1 - t0;
}

static void stride_demo(size_t n) {
    size_t bytes = n * sizeof(uint64_t);
    uint64_t *a = (uint64_t *)xaligned_malloc(64, bytes);

    puts("\n== 3. Stride scan and cache-line effect ==");
    printf("array: %zu uint64_t, %.1f MiB\n", n, (double)bytes / 1048576.0);
    puts("The program touches the same number of elements for every stride,");
    puts("but changes the visiting order: offset 0, offset 1, ... offset stride-1.");

    for (size_t i = 0; i < n; i++) {
        a[i] = (uint64_t)i;
    }

    puts("\n stride_elems  stride_bytes     ms      ns/access");
    for (size_t stride = 1; stride <= 8192; stride <<= 1) {
        uint64_t sum = 0;
        double t = stride_scan(a, n, stride, &sum);
        double ns_per_access = t * 1e9 / (double)n;
        printf("%12zu  %12zu  %7.2f  %10.3f\n",
               stride, stride * sizeof(uint64_t), t * 1000.0, ns_per_access);
    }

    _aligned_free(a);
}

typedef struct Chain {
    uint8_t *buf;
    void *start;
    size_t bytes;
} Chain;

static uint32_t lcg_next(uint32_t *state) {
    *state = (*state * 1664525u) + 1013904223u;
    return *state;
}

static void shuffle_u32(uint32_t *a, uint32_t n, uint32_t seed) {
    uint32_t state = seed;
    for (uint32_t i = 0; i < n; i++) {
        a[i] = i;
    }
    for (uint32_t i = n - 1; i > 0; i--) {
        uint32_t j = lcg_next(&state) % (i + 1);
        uint32_t tmp = a[i];
        a[i] = a[j];
        a[j] = tmp;
    }
}

static Chain make_pointer_chain(uint32_t lines, size_t spacing, uint32_t seed) {
    Chain c;
    uint32_t *perm = (uint32_t *)malloc((size_t)lines * sizeof(uint32_t));
    if (perm == NULL) {
        fprintf(stderr, "allocation failed: permutation\n");
        exit(1);
    }

    c.bytes = (size_t)lines * spacing + 64;
    c.buf = (uint8_t *)xaligned_malloc(64, c.bytes);
    memset(c.buf, 0, c.bytes);

    shuffle_u32(perm, lines, seed);
    for (uint32_t i = 0; i < lines; i++) {
        uint32_t cur = perm[i];
        uint32_t next = perm[(i + 1) % lines];
        uintptr_t *slot = (uintptr_t *)(void *)(c.buf + (size_t)cur * spacing);
        *slot = (uintptr_t)(void *)(c.buf + (size_t)next * spacing);
    }

    c.start = (void *)(c.buf + (size_t)perm[0] * spacing);
    free(perm);
    return c;
}

__declspec(noinline)
static double chase_chain(void *start, uint64_t iters) {
    uintptr_t p = (uintptr_t)start;
    double t0 = seconds_now();

    for (uint64_t i = 0; i < iters; i++) {
        p = *(volatile uintptr_t *)(void *)p;
    }

    double t1 = seconds_now();
    g_sink_ptr = p;
    return t1 - t0;
}

static void conflict_demo(void) {
    const size_t line_bytes = 64;
    const size_t same_set_spacing = 4096;
    const uint64_t iters = 30000000ull;
    const uint32_t counts[] = {4, 8, 12, 16, 24, 32};

    puts("\n== 4. Cache set conflict pointer chasing ==");
    puts("Assumption for common x86 L1D: 64B cache line and 64 cache sets.");
    puts("Addresses spaced by 4096B have the same low set-index bits.");
    puts("The random pointer chain makes every load depend on the previous load.");

    puts("\n active_lines  distributed_64B ns/load   same_set_4096B ns/load");
    for (size_t k = 0; k < sizeof(counts) / sizeof(counts[0]); k++) {
        uint32_t lines = counts[k];
        Chain distributed = make_pointer_chain(lines, line_bytes, 0x12340000u + lines);
        Chain same_set = make_pointer_chain(lines, same_set_spacing, 0x56780000u + lines);

        double t_dist = chase_chain(distributed.start, iters);
        double t_same = chase_chain(same_set.start, iters);

        printf("%12u  %23.3f  %24.3f\n",
               lines,
               t_dist * 1e9 / (double)iters,
               t_same * 1e9 / (double)iters);

        _aligned_free(distributed.buf);
        _aligned_free(same_set.buf);
    }
}

int main(void) {
    QueryPerformanceFrequency(&g_qpc_freq);
    try_pin_thread();

    puts("Cache/array experiment for C + computer organization");
    puts("Compiler optimization should be enabled, for example: cl /O2 cache_lab.c");

    address_demo();
    row_col_demo(4096);
    stride_demo(16u * 1024u * 1024u);
    conflict_demo();

    printf("\nignore sinks: %llu %p\n",
           (unsigned long long)g_sink64, (void *)g_sink_ptr);
    return 0;
}
