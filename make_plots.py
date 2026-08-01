from pathlib import Path

import matplotlib.pyplot as plt


OUT = Path("plots")
OUT.mkdir(exist_ok=True)


def save_current(name: str) -> None:
    path = OUT / name
    plt.tight_layout()
    plt.savefig(path, dpi=180, bbox_inches="tight")
    print(path)
    plt.close()


def plot_row_col() -> None:
    labels = ["Row scan", "Column scan"]
    ms = [7.890, 138.662]

    fig, ax = plt.subplots(figsize=(7.2, 4.2))
    bars = ax.bar(labels, ms, color=["#2f7ed8", "#d94f45"], width=0.56)
    ax.set_title("Row-major vs Column-major Scan")
    ax.set_ylabel("Time (ms)")
    ax.grid(axis="y", alpha=0.25)

    for bar, value in zip(bars, ms):
        ax.text(
            bar.get_x() + bar.get_width() / 2,
            value + 3,
            f"{value:.1f} ms",
            ha="center",
            va="bottom",
            fontsize=10,
        )

    ax.text(
        0.5,
        0.88,
        "Column scan is 17.58x slower",
        transform=ax.transAxes,
        ha="center",
        fontsize=11,
        color="#333333",
    )
    save_current("01_row_vs_column.png")


def plot_stride() -> None:
    stride_bytes = [
        8,
        16,
        32,
        64,
        128,
        256,
        512,
        1024,
        2048,
        4096,
        8192,
        16384,
        32768,
        65536,
    ]
    ns_access = [
        0.803,
        1.286,
        1.988,
        3.839,
        6.663,
        8.043,
        6.933,
        7.329,
        9.233,
        14.691,
        14.731,
        14.072,
        11.896,
        5.703,
    ]

    fig, ax = plt.subplots(figsize=(8.2, 4.8))
    ax.plot(stride_bytes, ns_access, marker="o", linewidth=2.2, color="#2f7ed8")
    ax.set_xscale("log", base=2)
    ax.set_title("Stride Scan: Cache-line and 4096B Effects")
    ax.set_xlabel("Stride bytes")
    ax.set_ylabel("ns / access")
    ax.grid(True, which="both", alpha=0.25)

    ax.axvline(64, color="#d94f45", linestyle="--", linewidth=1.5)
    ax.text(64, max(ns_access) * 0.88, "64B cache line", rotation=90, va="top", ha="right")

    ax.axvline(4096, color="#7a55c7", linestyle="--", linewidth=1.5)
    ax.text(4096, max(ns_access) * 0.88, "4096B set/page span", rotation=90, va="top", ha="right")

    ax.set_xticks(stride_bytes)
    ax.set_xticklabels([str(x) for x in stride_bytes], rotation=45, ha="right")
    save_current("02_stride_scan.png")


def plot_conflict() -> None:
    active_lines = [4, 8, 12, 16, 24, 32]
    distributed = [1.624, 1.581, 1.592, 1.580, 1.582, 1.584]
    same_set = [1.592, 1.631, 1.654, 5.122, 5.100, 5.253]

    fig, ax = plt.subplots(figsize=(7.6, 4.6))
    ax.plot(active_lines, distributed, marker="o", linewidth=2.2, label="Distributed 64B")
    ax.plot(active_lines, same_set, marker="s", linewidth=2.2, label="Same set 4096B")
    ax.set_title("Cache Set Conflict: Pointer Chasing")
    ax.set_xlabel("Active cache lines")
    ax.set_ylabel("ns / load")
    ax.grid(True, alpha=0.25)
    ax.legend()

    ax.axvline(16, color="#d94f45", linestyle="--", linewidth=1.4)
    ax.text(16.2, 4.45, "conflict jump", color="#d94f45")

    save_current("03_cache_set_conflict.png")


def plot_summary() -> None:
    names = ["Row scan", "Column scan", "Stride 64B", "Stride 4096B", "Same-set conflict"]
    values = [7.890, 138.662, 3.839, 14.691, 5.122]
    units = ["ms", "ms", "ns/access", "ns/access", "ns/load"]
    colors = ["#2f7ed8", "#d94f45", "#6f9d33", "#7a55c7", "#c77c2f"]

    fig, axes = plt.subplots(1, 2, figsize=(10.0, 4.2))
    axes[0].bar(names[:2], values[:2], color=colors[:2], width=0.55)
    axes[0].set_title("2D Array Scan")
    axes[0].set_ylabel("Time (ms)")
    axes[0].grid(axis="y", alpha=0.25)

    axes[1].bar(names[2:], values[2:], color=colors[2:], width=0.55)
    axes[1].set_title("Latency Hotspots")
    axes[1].set_ylabel("ns per operation")
    axes[1].grid(axis="y", alpha=0.25)

    for ax, vals, unit_list in [(axes[0], values[:2], units[:2]), (axes[1], values[2:], units[2:])]:
        for tick, value, unit in zip(ax.get_xticklabels(), vals, unit_list):
            tick.set_rotation(18)
            tick.set_ha("right")
        for patch, value, unit in zip(ax.patches, vals, unit_list):
            ax.text(
                patch.get_x() + patch.get_width() / 2,
                patch.get_height() * 1.02,
                f"{value:.2f} {unit}",
                ha="center",
                va="bottom",
                fontsize=9,
            )

    save_current("04_summary.png")


if __name__ == "__main__":
    plt.rcParams.update(
        {
            "font.size": 10,
            "axes.spines.top": False,
            "axes.spines.right": False,
            "figure.facecolor": "white",
            "axes.facecolor": "white",
        }
    )
    plot_row_col()
    plot_stride()
    plot_conflict()
    plot_summary()
