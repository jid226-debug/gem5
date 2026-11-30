#!/usr/bin/env python3
"""Make the report figures and tables from results/summary.csv.

    python3 ece401/scripts/make_plots.py

Writes PNG figures to ece401/results/figures/ and CSV/Markdown tables to
ece401/results/tables/. Aggregate accuracy follows the paper: the
misprediction rate shown for a set of workloads is 1 - (harmonic mean of
the per-workload prediction accuracies).
"""

import csv
import os
from collections import defaultdict

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt  # noqa: E402

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
RES = os.path.join(ROOT, "ece401", "results")
FIG = os.path.join(RES, "figures")
TAB = os.path.join(RES, "tables")

WORKLOADS = ["qsort", "lzss", "interp", "dijkstra", "nqueens", "hashmap"]
TESTS = ["t_xor", "t_and", "t_longhist"]
TEST_LABELS = {
    "t_xor": "XOR (inseparable)",
    "t_and": "AND (separable)",
    "t_longhist": "Long history (distance 21)",
}
TEST_TICKS = {
    "t_xor": "XOR\n(inseparable)",
    "t_and": "AND\n(separable)",
    "t_longhist": "Long history\n(distance 21)",
}
BUDGETS = [1, 2, 4, 8, 16, 32, 64]

# Fixed categorical slots (validated palette, light mode): the color follows
# the predictor in every figure.
COLORS = {
    "perceptron": "#257de0",
    "gshare": "#f47230",
    "bimode": "#00b894",
    "default": "#f2a600",
}
LABELS = {
    "perceptron": "Perceptron",
    "gshare": "gshare",
    "bimode": "Bi-mode",
    "default": "gem5 default (Tournament)",
}
ORDER = ["perceptron", "gshare", "bimode"]

TEXT = "#191919"
TEXT2 = "#666666"
GRID = "#e5e5e5"

plt.rcParams.update(
    {
        "font.family": "DejaVu Sans",
        "font.size": 10,
        "axes.edgecolor": GRID,
        "axes.labelcolor": TEXT2,
        "axes.titlecolor": TEXT,
        "axes.titlesize": 11,
        "axes.titleweight": "bold",
        "xtick.color": TEXT2,
        "ytick.color": TEXT2,
        "legend.frameon": False,
        "legend.labelcolor": TEXT,
        "savefig.dpi": 200,
        "savefig.bbox": "tight",
    }
)


def load():
    path = os.path.join(RES, "summary.csv")
    with open(path) as f:
        rows = list(csv.DictReader(f))
    for r in rows:
        for k in ("mispred_rate", "mpki", "ipc", "budget_kb"):
            r[k] = float(r[k]) if r.get(k) not in (None, "") else None
        for k in ("cond_mispred", "cond_branches", "sim_insts"):
            r[k] = int(r[k]) if r.get(k) not in (None, "") else 0
    return rows


def hm_mispred(rates):
    """1 - harmonic mean of accuracies (the paper's aggregate)."""
    accs = [1.0 - r for r in rates]
    return 1.0 - len(accs) / sum(1.0 / a for a in accs)


def style(ax, ylabel, xlabel=None):
    ax.grid(axis="y", color=GRID, linewidth=0.8)
    ax.set_axisbelow(True)
    for side in ("top", "right", "left"):
        ax.spines[side].set_visible(False)
    ax.tick_params(length=0)
    ax.set_ylabel(ylabel)
    if xlabel:
        ax.set_xlabel(xlabel)


def line(ax, xs, ys, bp, label_end=True, fmt="{:.2f}%"):
    ax.plot(
        xs,
        ys,
        color=COLORS[bp],
        linewidth=2,
        solid_capstyle="round",
        solid_joinstyle="round",
        marker="o",
        markersize=6,
        markeredgecolor="white",
        markeredgewidth=1.5,
        label=LABELS[bp],
        zorder=3,
    )


def label_ends(ax, ends, fmt):
    """ends: [(bp, x, y)]. Direct labels at line ends, pushed apart so
    they never overlap (min gap = 6% of the y range)."""
    lo, hi = ax.get_ylim()
    gap = 0.06 * (hi - lo)
    ends = sorted(ends, key=lambda e: e[2])
    placed = []
    for bp, x, y in ends:
        ly = y if not placed or y - placed[-1] >= gap else placed[-1] + gap
        placed.append(ly)
        ax.annotate(
            f"{LABELS[bp]} {fmt.format(y)}",
            (x, y),
            xytext=(x, ly),
            textcoords="data",
            va="center",
            color=TEXT,
            fontsize=9,
            xycoords="data",
            annotation_clip=False,
            arrowprops=None,
        )
    return placed


def grouped_bars(ax, groups, series, values, fmt="{:.1f}", labels=None):
    """values[(group, series)] -> number. Thin bars, white gaps."""
    n = len(series)
    slot = 0.8 / n
    width = slot * 0.82
    for i, s in enumerate(series):
        xs = [g + (i - (n - 1) / 2) * slot for g in range(len(groups))]
        ys = [values.get((grp, s), 0) for grp in groups]
        ax.bar(xs, ys, width=width, color=COLORS[s], label=LABELS[s], zorder=3)
    ax.set_xticks(range(len(groups)))
    ax.set_xticklabels(labels or groups)


def write_table(name, header, rows):
    os.makedirs(TAB, exist_ok=True)
    with open(os.path.join(TAB, name + ".csv"), "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(header)
        w.writerows(rows)
    with open(os.path.join(TAB, name + ".md"), "w") as f:
        f.write("| " + " | ".join(header) + " |\n")
        f.write("|" + "---|" * len(header) + "\n")
        for r in rows:
            f.write("| " + " | ".join(str(c) for c in r) + " |\n")


def fig_budget(rows):
    """Paper Figure 3: misprediction rate vs. hardware budget."""
    sweep = [r for r in rows if r["suite"] == "sweep"]
    if not sweep:
        return
    agg = defaultdict(dict)  # bp -> kb -> (hm_mispred, mean_mpki)
    for bp in ORDER:
        for kb in BUDGETS:
            sel = [
                r
                for r in sweep
                if r["bp"] == bp
                and r["budget_kb"] == kb
                and r["mispred_rate"] is not None
            ]
            if len(sel) == len(WORKLOADS):
                agg[bp][kb] = (
                    100 * hm_mispred([r["mispred_rate"] for r in sel]),
                    sum(r["mpki"] for r in sel) / len(sel),
                )
    fig, axes = plt.subplots(1, 2, figsize=(12, 4.2))
    fig.subplots_adjust(wspace=0.35)
    for idx, (ax, title, ylab) in enumerate(
        (
            (
                axes[0],
                "Misprediction rate vs. hardware budget",
                "Mispredicted conditional branches (%)",
            ),
            (
                axes[1],
                "MPKI vs. hardware budget",
                "Mispredictions per 1000 instructions",
            ),
        )
    ):
        ends = []
        for bp in ORDER:
            kbs = sorted(agg[bp])
            ys = [agg[bp][k][idx] for k in kbs]
            line(ax, kbs, ys, bp)
            if kbs:
                ends.append((bp, kbs[-1] * 1.25, ys[-1]))
        ax.set_xscale("log", base=2)
        ax.set_xticks(BUDGETS)
        ax.set_xticklabels([f"{k}" for k in BUDGETS])
        ax.set_xlim(0.8, 64 * 6)
        ax.set_ylim(bottom=0)
        label_ends(ax, ends, "{:.2f}%" if idx == 0 else "{:.2f}")
        style(ax, ylab, "Hardware budget (KB)")
        ax.set_title(title, loc="left")
    axes[0].legend(loc="lower left")
    fig.text(
        0.0,
        -0.04,
        "Six workloads, atomic CPU (committed-path "
        "accuracy, like the paper's trace-driven runs). Left: 1 - "
        "harmonic mean of accuracies, as in the paper. Right: "
        "arithmetic mean MPKI.",
        color=TEXT2,
        fontsize=8.5,
    )
    fig.savefig(os.path.join(FIG, "fig3_budget_sweep.png"))
    plt.close(fig)

    header = (
        ["Budget (KB)"]
        + [f"{LABELS[b]} mispred %" for b in ORDER]
        + [f"{LABELS[b]} MPKI" for b in ORDER]
        + ["Perceptron reduction vs gshare", "Perceptron reduction vs bi-mode"]
    )
    table = []
    for kb in BUDGETS:
        if not all(kb in agg[b] for b in ORDER):
            continue
        p, g, bm = (agg[b][kb][0] for b in ORDER)
        table.append(
            [kb]
            + [f"{agg[b][kb][0]:.2f}" for b in ORDER]
            + [f"{agg[b][kb][1]:.2f}" for b in ORDER]
            + [f"{100 * (g - p) / g:.1f}%", f"{100 * (bm - p) / bm:.1f}%"]
        )
    write_table("budget_sweep", header, table)


def fig_per_benchmark(rows):
    """Paper Figures 4 and 5: per-workload rates at 4 KB and 16 KB."""
    sweep = [r for r in rows if r["suite"] == "sweep"]
    if not sweep:
        return
    fig, axes = plt.subplots(2, 1, figsize=(10, 7), sharex=True)
    for ax, kb in zip(axes, (4, 16), strict=True):
        vals = {}
        for r in sweep:
            if r["budget_kb"] == kb and r["mispred_rate"] is not None:
                vals[(r["workload"], r["bp"])] = 100 * r["mispred_rate"]
        grouped_bars(ax, WORKLOADS, ORDER, vals)
        style(ax, "Mispredicted (%)")
        ax.set_title(
            f"Per-workload misprediction rate at a {kb} KB budget", loc="left"
        )
        top = max(vals.values()) if vals else 1
        for gi, w in enumerate(WORKLOADS):  # label the perceptron bar only
            v = vals.get((w, "perceptron"))
            if v is not None:
                ax.annotate(
                    f"{v:.1f}",
                    (gi - 0.8 / 3, v),
                    xytext=(0, 3),
                    textcoords="offset points",
                    ha="center",
                    fontsize=8,
                    color=TEXT,
                )
        ax.set_ylim(0, top * 1.15)
    handles, labels = axes[0].get_legend_handles_labels()
    fig.legend(
        handles,
        labels,
        ncol=3,
        loc="upper center",
        bbox_to_anchor=(0.5, 1.05),
    )
    fig.savefig(os.path.join(FIG, "fig45_per_workload.png"))
    plt.close(fig)

    header = (
        ["Workload", "Budget (KB)"]
        + [LABELS[b] + " %" for b in ORDER]
        + [LABELS[b] + " MPKI" for b in ORDER]
        + ["Cond. branches", "Instructions"]
    )
    table = []
    for kb in (4, 16):
        for w in WORKLOADS:
            sel = {
                r["bp"]: r
                for r in sweep
                if r["workload"] == w and r["budget_kb"] == kb
            }
            if not all(b in sel for b in ORDER):
                continue
            table.append(
                [w, kb]
                + [f"{100 * sel[b]['mispred_rate']:.2f}" for b in ORDER]
                + [f"{sel[b]['mpki']:.2f}" for b in ORDER]
                + [
                    sel["perceptron"]["cond_branches"],
                    sel["perceptron"]["sim_insts"],
                ]
            )
    write_table("per_workload", header, table)


def fig_histlen(rows):
    """Paper Figure 7: accuracy vs. history length at a large budget."""
    hl = [
        r
        for r in rows
        if r["suite"] == "histlen" and r["mispred_rate"] is not None
    ]
    if not hl:
        return
    fig, ax = plt.subplots(figsize=(7.5, 4))
    table = []
    ends = []
    bests = []
    for bp in ("perceptron", "gshare"):
        hs = sorted({int(r["hist"]) for r in hl if r["bp"] == bp})
        xs, ys = [], []
        for h in hs:
            sel = [r for r in hl if r["bp"] == bp and int(r["hist"]) == h]
            if len(sel) == len(WORKLOADS):
                xs.append(h)
                ys.append(100 * hm_mispred([r["mispred_rate"] for r in sel]))
                table.append([LABELS[bp], h, f"{ys[-1]:.2f}"])
        line(ax, xs, ys, bp)
        if ys:
            ends.append((bp, xs[-1] + 2, ys[-1]))
            best = min(range(len(ys)), key=lambda i: ys[i])
            bests.append((bp, xs[best], ys[best]))
    ax.set_xlim(0, 84)
    ax.set_ylim(bottom=0)
    label_ends(ax, ends, "{:.2f}%")
    for bp, bx, by in bests:
        ax.annotate(
            f"best h = {bx}",
            (bx, by),
            xytext=(0, 12 if bp == "gshare" else -16),
            textcoords="offset points",
            ha="center",
            fontsize=8,
            color=TEXT2,
        )
    style(
        ax,
        "Mispredicted conditional branches (%)",
        "Global history length (bits)",
    )
    ax.set_title("Accuracy vs. history length (512 KB budget)", loc="left")
    ax.legend(loc="upper right")
    fig.savefig(os.path.join(FIG, "fig7_history_length.png"))
    plt.close(fig)
    write_table(
        "history_length",
        ["Predictor", "History length", "Mispredicted %"],
        table,
    )


def aggregate(sel):
    """Aggregate misprediction (%) of one configuration over the six
    workloads, or None unless every workload has a result. Duplicates (the
    same configuration run by two suites) collapse by workload."""
    by_w = {
        r["workload"]: r["mispred_rate"]
        for r in sel
        if r["mispred_rate"] is not None
    }
    if set(by_w) != set(WORKLOADS):
        return None
    return 100 * hm_mispred([by_w[w] for w in WORKLOADS])


def retune_results(rows):
    """Returns (grid, table1, bimode):
    grid[(bp, kb)][h] = aggregate % for every history length simulated
    (retune grid plus the sweep's Table 1 point), table1[(bp, kb)] =
    (h, aggregate %) with Table 1's history, bimode[kb] = aggregate %."""
    pool = [
        r
        for r in rows
        if r["suite"] in ("retune", "sweep") and r["cpu"] == "atomic"
    ]
    grid = defaultdict(dict)
    table1 = {}
    for bp in ("perceptron", "gshare"):
        for kb in BUDGETS:
            here = [r for r in pool if r["bp"] == bp and r["budget_kb"] == kb]
            for h in sorted({int(r["hist"]) for r in here}):
                agg = aggregate([r for r in here if int(r["hist"]) == h])
                if agg is not None:
                    grid[(bp, kb)][h] = agg
            sweep = [r for r in here if r["suite"] == "sweep"]
            agg = aggregate(sweep)
            if agg is not None:
                table1[(bp, kb)] = (int(sweep[0]["hist"]), agg)
    bimode = {}
    for kb in BUDGETS:
        agg = aggregate(
            [
                r
                for r in pool
                if r["suite"] == "sweep"
                and r["bp"] == "bimode"
                and r["budget_kb"] == kb
            ]
        )
        if agg is not None:
            bimode[kb] = agg
    return grid, table1, bimode


def fig_retune(rows):
    """Is the perceptron's lead an artifact of Table 1's SPEC-tuned history
    lengths? Re-tune gshare's and the perceptron's history per budget on
    these workloads (as the paper did on SPEC) and compare again."""
    if not any(r["suite"] == "retune" for r in rows):
        return
    grid, table1, bimode = retune_results(rows)
    best = {
        key: min(hs.items(), key=lambda kv: kv[1])
        for key, hs in grid.items()
        if hs
    }
    fig, ax = plt.subplots(figsize=(9, 4.6))
    ends = []
    for bp in ("perceptron", "gshare"):
        kbs = [kb for kb in BUDGETS if (bp, kb) in table1]
        ax.plot(
            kbs,
            [table1[(bp, kb)][1] for kb in kbs],
            color=COLORS[bp],
            linewidth=1.5,
            linestyle=(0, (2.5, 2)),
            marker="o",
            markersize=5,
            markerfacecolor="white",
            markeredgecolor=COLORS[bp],
            markeredgewidth=1.5,
            label=f"{LABELS[bp]}, Table 1 history",
            zorder=3,
        )
        kbs = [kb for kb in BUDGETS if (bp, kb) in best]
        ys = [best[(bp, kb)][1] for kb in kbs]
        line(ax, kbs, ys, bp)
        ax.lines[-1].set_label(f"{LABELS[bp]}, best history")
        if kbs:
            ends.append((bp, kbs[-1] * 1.25, ys[-1]))
    kbs = sorted(bimode)
    ax.plot(
        kbs,
        [bimode[kb] for kb in kbs],
        color=COLORS["bimode"],
        linewidth=1.5,
        marker="s",
        markersize=4,
        label=LABELS["bimode"],
        zorder=2,
    )
    ax.set_xscale("log", base=2)
    # Under each budget: the best history length of gshare (g) and of the
    # perceptron (p), instead of labels that would crowd the lines.
    ax.set_xticks(BUDGETS)
    ticks = []
    for kb in BUDGETS:
        g, p = best.get(("gshare", kb)), best.get(("perceptron", kb))
        ticks.append(f"{kb}\ng {g[0]}\np {p[0]}" if g and p else f"{kb}")
    ax.set_xticklabels(ticks)
    ax.set_xlim(0.8, 64 * 6)
    vals = [v for hs in grid.values() for v in hs.values()]
    vals += list(bimode.values())
    ax.set_ylim(
        max(0, int(min(vals)) - 1),
        int(max([table1[k][1] for k in table1] + list(bimode.values()))) + 1.5,
    )
    label_ends(ax, ends, "{:.2f}%")
    style(ax, "Mispredicted conditional branches (%)", "Hardware budget (KB)")
    ax.set_title(
        "History lengths re-tuned for these workloads vs. the paper's Table 1",
        loc="left",
    )
    ax.legend(
        loc="upper right",
        fontsize=8.5,
        handlelength=3.5,
        frameon=True,
        framealpha=1,
        facecolor="white",
        edgecolor="white",
    )
    fig.text(
        0.0,
        -0.17,
        "Solid: the best history length at each budget (under the axis: "
        "g = gshare, p = perceptron), picked on these workloads\nas the "
        "paper picked Table 1 on SPEC. Dashed: Table 1. Bi-mode: gem5's "
        "fixed history.",
        color=TEXT2,
        fontsize=8.5,
    )
    fig.savefig(os.path.join(FIG, "fig_retune.png"))
    plt.close(fig)

    header = [
        "Budget (KB)",
        "gshare Table 1 h",
        "gshare Table 1 %",
        "gshare best h",
        "gshare best %",
        "Perceptron Table 1 h",
        "Perceptron Table 1 %",
        "Perceptron best h",
        "Perceptron best %",
        "Bi-mode %",
        "Perceptron reduction vs gshare (Table 1)",
        "Perceptron reduction vs gshare (both re-tuned)",
        "Perceptron (re-tuned) reduction vs bi-mode",
    ]
    table = []
    for kb in BUDGETS:
        keys = [("gshare", kb), ("perceptron", kb)]
        if (
            not all(k in table1 and k in best for k in keys)
            or kb not in bimode
        ):
            continue
        gt, pt = table1[keys[0]], table1[keys[1]]
        gb, pb = best[keys[0]], best[keys[1]]
        table.append(
            [
                kb,
                gt[0],
                f"{gt[1]:.2f}",
                gb[0],
                f"{gb[1]:.2f}",
                pt[0],
                f"{pt[1]:.2f}",
                pb[0],
                f"{pb[1]:.2f}",
                f"{bimode[kb]:.2f}",
                f"{100 * (gt[1] - pt[1]) / gt[1]:.1f}%",
                f"{100 * (gb[1] - pb[1]) / gb[1]:.1f}%",
                f"{100 * (bimode[kb] - pb[1]) / bimode[kb]:.1f}%",
            ]
        )
    write_table("retune", header, table)
    write_table(
        "retune_grid",
        ["Predictor", "Budget (KB)", "History h", "Mispredicted %"],
        [
            [LABELS[bp], kb, h, f"{v:.3f}"]
            for (bp, kb), hs in sorted(grid.items())
            for h, v in sorted(hs.items())
        ],
    )


def fig_tests(rows):
    tests = [r for r in rows if r["suite"] == "tests"]
    if not tests:
        return
    fig, axes = plt.subplots(1, 2, figsize=(11, 3.8), sharey=True)
    table = []
    for ax, kb in zip(axes, (1, 4), strict=True):
        vals = {}
        for r in tests:
            if r["budget_kb"] == kb:
                vals[(r["workload"], r["bp"])] = r["cond_mispred"] / 20000
        grouped_bars(
            ax, TESTS, ORDER, vals, labels=[TEST_TICKS[t] for t in TESTS]
        )
        for gi, t in enumerate(TESTS):
            for si, bp in enumerate(ORDER):
                v = vals.get((t, bp))
                if v is not None:
                    x = gi + (si - 1) * 0.8 / 3
                    ax.annotate(
                        f"{v:.2f}",
                        (x, v),
                        xytext=(0, 3),
                        textcoords="offset points",
                        ha="center",
                        fontsize=7.5,
                        color=TEXT,
                    )
        style(ax, "Mispredictions per loop iteration" if kb == 1 else "")
        ax.set_title(f"Targeted tests at {kb} KB", loc="left")
        top = max([v for v in vals.values()] + [1.6])
        ax.set_ylim(0, top * 1.18)
        ax.axhline(1.0, color="#9c9c9c", linewidth=0.8, zorder=2)
    handles, labels = axes[0].get_legend_handles_labels()
    fig.legend(
        handles, labels, ncol=3, loc="upper center", bbox_to_anchor=(0.5, 1.08)
    )
    fig.text(
        0.0,
        -0.05,
        "Each iteration has random branches costing ~0.5 "
        "mispredictions each (gray line = 2 random branches). Lower is "
        "better.",
        color=TEXT2,
        fontsize=8.5,
    )
    fig.savefig(os.path.join(FIG, "fig_targeted_tests.png"))
    plt.close(fig)
    for r in sorted(
        tests,
        key=lambda r: (r["workload"], r["budget_kb"], ORDER.index(r["bp"])),
    ):
        table.append(
            [
                TEST_LABELS[r["workload"]],
                int(r["budget_kb"]),
                LABELS[r["bp"]],
                r["hist"],
                f"{r['cond_mispred'] / 20000:.3f}",
            ]
        )
    write_table(
        "targeted_tests",
        [
            "Test",
            "Budget (KB)",
            "Predictor",
            "History",
            "Mispredictions/iteration",
        ],
        table,
    )


def fig_o3(rows):
    o3 = [r for r in rows if r["suite"] == "o3" and r["ipc"]]
    if not o3:
        return
    base = {r["workload"]: r for r in o3 if r["bp"] == "default"}
    fig, axes = plt.subplots(2, 1, figsize=(10, 7), sharex=True)
    table = []
    for ax, kb in zip(axes, (4, 16), strict=True):
        vals = {}
        for r in o3:
            if (
                r["bp"] in ORDER
                and r["budget_kb"] == kb
                and r["workload"] in base
            ):
                vals[(r["workload"], r["bp"])] = (
                    r["ipc"] / base[r["workload"]]["ipc"]
                )
        vals = {k: 100.0 * (v - 1.0) for k, v in vals.items()}
        grouped_bars(ax, WORKLOADS, ORDER, vals)
        ax.axhline(0.0, color="#9c9c9c", linewidth=0.8, zorder=2)
        lo = min(list(vals.values()) + [0.0])
        hi = max(list(vals.values()) + [0.0])
        pad = max(0.5, 0.15 * (hi - lo))
        ax.set_ylim(lo - pad, hi + pad)
        style(ax, "IPC change vs. gem5 default (%)")
        ax.set_title(
            f"O3 core: IPC change with each {kb} KB predictor vs. "
            "gem5's default Tournament predictor",
            loc="left",
        )
        for gi, w in enumerate(WORKLOADS):
            v = vals.get((w, "perceptron"))
            if v is not None:
                ax.annotate(
                    f"{v:+.1f}%",
                    (gi - 0.8 / 3, v),
                    xytext=(0, 3 if v >= 0 else -11),
                    textcoords="offset points",
                    ha="center",
                    fontsize=8,
                    color=TEXT,
                )
    handles, labels = axes[0].get_legend_handles_labels()
    fig.legend(
        handles,
        labels,
        ncol=3,
        loc="upper center",
        bbox_to_anchor=(0.5, 1.05),
    )
    fig.savefig(os.path.join(FIG, "fig_o3_ipc.png"))
    plt.close(fig)
    for w in WORKLOADS:
        if w not in base:
            continue
        row = [w, f"{base[w]['ipc']:.3f}", f"{base[w]['mpki']:.2f}"]
        for kb in (4, 16):
            for bp in ORDER:
                sel = [
                    r
                    for r in o3
                    if r["workload"] == w
                    and r["bp"] == bp
                    and r["budget_kb"] == kb
                ]
                row += (
                    [f"{sel[0]['ipc']:.3f}", f"{sel[0]['mpki']:.2f}"]
                    if sel
                    else ["", ""]
                )
        table.append(row)
    header = ["Workload", "Default IPC", "Default MPKI"]
    for kb in (4, 16):
        for bp in ORDER:
            header += [f"{LABELS[bp]} {kb}KB IPC", f"{LABELS[bp]} {kb}KB MPKI"]
    write_table("o3_ipc", header, table)


def main():
    os.makedirs(FIG, exist_ok=True)
    rows = load()
    fig_budget(rows)
    fig_per_benchmark(rows)
    fig_histlen(rows)
    fig_retune(rows)
    fig_tests(rows)
    fig_o3(rows)
    print("figures:", ", ".join(sorted(os.listdir(FIG))))
    print("tables: ", ", ".join(sorted(os.listdir(TAB))))


if __name__ == "__main__":
    main()
