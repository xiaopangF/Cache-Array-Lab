# 内存层次、数组与 Cache 实验记录

实验机器：

- CPU: Intel Core i7-14650HX
- Windows 侧编译器: Visual Studio/MSVC
- Windows 查询到的缓存信息: L2 24576 KB, L3 30720 KB
- 本实验使用计时结果观察缓存行为；Windows 下没有直接使用 Linux `perf stat`

## 1. 编译运行

进入目录：

```bat
cd C:\Users\Lenovo\cache_array_lab
build_msvc.bat
cache_lab.exe
```

或手动编译：

```bat
call "C:\Program Files\Microsoft Visual Studio\18\Insiders\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64
cl /nologo /O2 /std:c17 /W4 cache_lab.c /Fe:cache_lab.exe
```

## 2. 数组地址实验

核心理论：

```text
数组元素地址 = 基址 + 下标 * sizeof(type)
```

本机输出显示：

```text
int 相邻元素地址差 = 4 bytes
double 相邻元素地址差 = 8 bytes
二维 int 数组 m[0][0] ... m[0][3] ... m[1][0] 连续排列
```

这直接验证了 C 数组的连续存储，以及二维数组的行主序布局。

## 3. 行遍历 vs 列遍历

矩阵规模：

```text
4096 x 4096 int = 64 MiB
```

实验结果：

```text
row scan:       7.890 ms
column scan:  138.662 ms
column / row = 17.58x
```

解释：

行遍历访问 `a[i][j]` 后，接着访问 `a[i][j + 1]`，内存地址连续。CPU 取入一个 64B Cache line 后，里面能放 16 个 `int`，后续访问可以连续命中。

列遍历访问 `a[i][j]` 后，接着访问 `a[i + 1][j]`。对 `4096 x 4096 int` 来说，相邻两次访问间隔是：

```text
4096 * sizeof(int) = 16384 bytes = 16 KiB
```

这个跨度远大于 Cache line，空间局部性很差，所以列遍历明显变慢。

## 4. Stride 访问与 Cache line

实验数组：

```text
16777216 个 uint64_t = 128 MiB
```

实验方式不是简单只访问 `0, stride, 2*stride...`，而是对每个 stride 访问同样数量的元素，只改变访问顺序：

```c
for (offset = 0; offset < stride; offset++)
    for (i = offset; i < n; i += stride)
        sum += a[i];
```

结果：

```text
 stride_elems  stride_bytes     ms      ns/access
           1             8    13.47       0.803
           2            16    21.58       1.286
           4            32    33.36       1.988
           8            64    64.42       3.839
          16           128   111.79       6.663
          32           256   134.94       8.043
          64           512   116.31       6.933
         128          1024   122.96       7.329
         256          2048   154.90       9.233
         512          4096   246.47      14.691
        1024          8192   247.14      14.731
        2048         16384   236.10      14.072
        4096         32768   199.58      11.896
        8192         65536    95.69       5.703
```

关键观察：

```text
stride = 8 个 uint64_t = 64 bytes
```

到这个位置后，访问代价出现明显上升。这和常见 x86 机器的 64B Cache line 对应。

`stride = 512` 时：

```text
512 * sizeof(uint64_t) = 4096 bytes
```

这里又出现一个明显拐点，说明除了 Cache line，页面、TLB、Cache set 映射也开始影响访问代价。

## 5. Cache set 冲突实验

假设常见 x86 L1 Data Cache：

```text
Cache line = 64B
Cache set 数 = 64
同一个 set 的地址间隔 = 64 * 64B = 4096B
```

所以地址相差 `4096B` 时，低位 set index 很可能相同。

实验使用随机指针链：

```text
下一次访问地址依赖上一次 load 的结果
```

这样可以削弱硬件预取器的影响，更接近“真实 cache miss 延迟”。

结果：

```text
 active_lines  distributed_64B ns/load   same_set_4096B ns/load
           4                    1.624                     1.592
           8                    1.581                     1.631
          12                    1.592                     1.654
          16                    1.580                     5.122
          24                    1.582                     5.100
          32                    1.584                     5.253
```

解释：

`distributed_64B` 把活跃 Cache line 分散到不同 set，基本能留在 L1，所以延迟稳定在约 `1.6 ns/load`。

`same_set_4096B` 把活跃 Cache line 压到同一个 set。活跃行数达到 `16` 时，L1 的组相联容量装不下这些行，于是发生冲突失效，延迟跳到约 `5.1 ns/load`。

这就是组相联 Cache 中的冲突失效：

```text
不是数据总量太大，而是这些地址恰好挤在同一个 Cache set。
```

## 6. 技术贴结论

可以用这句话收尾：

```text
数组快，不只是因为下标访问是 O(1)。更深层原因是连续内存布局契合了 Cache line、空间局部性和 CPU 预取器。
```

进一步总结：

```text
同样是 O(n)，行遍历和列遍历性能可能差十几倍。
同样访问少量数据，只要地址映射到同一个 Cache set，也可能发生冲突失效。
所以数据结构的物理布局，是算法复杂度之外的第二层性能逻辑。
```
