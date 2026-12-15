#!/usr/bin/env python3
"""Графики и таблицы сравнения undine 1.1.0 с CoolProp и freesteam для README демо.

Числа читаются из docs/data/comparison-summary-1.1.0.json — копии tools/compare/data/summary-1.1.0.json
из репозитория undine (ветка с документацией сравнения). Вписанных руками чисел в скрипте нет.

    python3 scripts/plot_comparison.py            # пересобрать оба PNG
    python3 scripts/plot_comparison.py --readme   # обновить блоки сравнения в README.md и README.ru.md
    python3 scripts/plot_comparison.py --check    # проверить, что README совпадают с json
"""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

import matplotlib.pyplot as plt
import numpy as np
from matplotlib.ticker import LogLocator, NullFormatter

from comparison_text import update_readme

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "docs" / "images"

# Источник чисел — summary-<версия>.json из undine (tools/compare/data), копия лежит в docs/data.
SUMMARY = ROOT / "docs" / "data" / "comparison-summary-1.1.0.json"

# (подпись, функция, набор) для столбцов графика скорости
SPEED_ROWS = [
    ("(p,T) liquid", "pT", "R1"),
    ("(p,T) region 3", "pT", "R3"),
    ("(p,h) liquid", "ph", "R1"),
    ("(p,h) VVER", "ph", "VVER"),
    ("(p,h) mixture", "ph", "MIX"),
    ("T_s(p)", "tsat", "SATP"),
    ("sat pair", "sat", "SATP"),
]
LIBS = {
    "undine IF97": "undine-if97",
    "undine cache": "undine-cache",
    "undine spline": "undine-spline",
    "CoolProp IF97.h": "coolprop-if97h",
    "CoolProp SVDSBTL": "coolprop-svdsbtl",
    "freesteam": "freesteam",
}
# Точность T(p,h): сводный пул однофазных наборов R1, R2, R3, VVER (в них отвечают все библиотеки), эталон — IF97 в
# четверной точности (tools/compare/ref в undine), не undine.
ACC_LABELS = ["median", "maximum"]

COLORS = {
    "undine IF97": "#0B5F8A",
    "undine cache": "#1A9B8A",
    "undine spline": "#1F3A5F",
    "CoolProp IF97.h": "#D06A2B",
    "CoolProp SVDSBTL": "#C4A35A",
    "freesteam": "#6E6E6E",
}
HATCH = {
    "undine IF97": "",
    "undine cache": "",
    "undine spline": "",
    "CoolProp IF97.h": "///",
    "CoolProp SVDSBTL": "\\\\\\",
    "freesteam": "...",
}


def load_summary(path: Path = SUMMARY) -> dict:
    return json.loads(path.read_text(encoding="utf-8"))


def speed_series(summary: dict) -> dict:
    return {name: [summary["time"][f"{lib}|{func}|{st}"]["median"] for _, func, st in SPEED_ROWS]
            for name, lib in LIBS.items()}


def accuracy_series(summary: dict) -> dict:
    out = {}
    for name, lib in LIBS.items():
        e = summary["acc"][f"{lib}|ph|POOL"]["T"]
        out[name] = [e["median"], e["max"]]
    return out


def caption(summary: dict, speed: bool) -> str:
    m = summary["meta"]
    base = f"undine {m['undine_version']}  ·  {m['date_msk']} (MSK)  ·  {m['compiler']}, {m['flags']}"
    if speed:
        return f"{base}  ·  median of {m['rounds']} rounds, {m['points_per_set']} points  ·  VM with background load"
    return (f"{base}  ·  {m['points_per_set']} points per set, R1+R2+R3+VVER pooled  ·  "
            "reference: IF97 in quadruple precision (independent of undine)")


def style():
    plt.rcParams.update(
        {
            "font.family": "DejaVu Sans",
            "font.size": 10,
            "axes.titlesize": 13,
            "axes.titleweight": "semibold",
            "axes.labelsize": 10.5,
            "axes.edgecolor": "#222222",
            "axes.linewidth": 0.7,
            "xtick.labelsize": 9.5,
            "ytick.labelsize": 9,
            "legend.fontsize": 9,
            "figure.facecolor": "white",
            "axes.facecolor": "white",
            "savefig.facecolor": "white",
            "savefig.bbox": "tight",
            "savefig.dpi": 160,
        }
    )


def grouped_bars(ax, labels, series, ylabel, ymin, ymax):
    names = list(series)
    n_grp = len(labels)
    n_ser = len(names)
    x = np.arange(n_grp, dtype=float)
    width = min(0.8 / n_ser, 0.13)
    offset = (n_ser - 1) * width / 2
    for i, name in enumerate(names):
        ax.bar(
            x - offset + i * width,
            series[name],
            width=width * 0.92,
            color=COLORS[name],
            edgecolor="#222222",
            linewidth=0.35,
            hatch=HATCH[name],
            label=name,
            zorder=3,
        )
    ax.set_yscale("log")
    ax.set_ylim(ymin, ymax)
    ax.yaxis.set_major_locator(LogLocator(base=10))
    ax.yaxis.set_minor_formatter(NullFormatter())
    ax.set_ylabel(ylabel)
    ax.set_xticks(x)
    ax.set_xticklabels(labels)
    ax.grid(axis="y", which="major", color="#D0D0D0", linewidth=0.7, zorder=0)
    ax.grid(axis="y", which="minor", color="#EFEFEF", linewidth=0.5, zorder=0)
    ax.set_axisbelow(True)
    ax.spines["top"].set_visible(False)
    ax.spines["right"].set_visible(False)
    ax.tick_params(length=3, color="#555555")


def finish(fig, path: Path, title: str, note: str):
    fig.suptitle(title, y=1.02)
    fig.text(0.0, -0.04, note, fontsize=8, color="#555555")
    handles, labels = fig.axes[0].get_legend_handles_labels()
    fig.legend(
        handles,
        labels,
        loc="upper center",
        bbox_to_anchor=(0.5, -0.09),
        ncol=3,
        frameon=False,
        handlelength=1.6,
        columnspacing=1.4,
    )
    path.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(path, pad_inches=0.15)
    plt.close(fig)
    print(f"wrote {path}")


def draw_charts(summary: dict):
    style()
    fig, ax = plt.subplots(figsize=(11.2, 5.6))
    grouped_bars(ax, [r[0] for r in SPEED_ROWS], speed_series(summary), "ns per call", 5, 4e4)
    finish(fig, OUT / "comparison-speed-1.1.0.png", "Time per call, undine 1.1.0 vs CoolProp 8.1.0 and freesteam",
           caption(summary, True))

    fig, ax = plt.subplots(figsize=(11.2, 5.2))
    grouped_bars(ax, ACC_LABELS, accuracy_series(summary), "relative |ΔT| for T(p, h)", 5e-17, 5e-3)
    finish(fig, OUT / "comparison-inverse-1.1.0.png", "Inverse T(p, h) error vs IF97 in quadruple precision",
           caption(summary, False))


def update_readmes(summary: dict, check: bool) -> int:
    ok = True
    for name, ru in (("README.md", False), ("README.ru.md", True)):
        same = update_readme(ROOT / name, summary, ru, check)
        if not same:
            print(f"{name}: " + ("расходится с json, запустите --readme" if check else "обновлён"))
        ok = ok and (same or not check)
    return 0 if ok else 1


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--summary", type=Path, default=SUMMARY)
    ap.add_argument("--readme", action="store_true", help="обновить блоки сравнения в README.md и README.ru.md")
    ap.add_argument("--check", action="store_true", help="проверить, что README совпадают с json (код 1 при расхождении)")
    args = ap.parse_args()
    summary = load_summary(args.summary)
    if args.readme or args.check:
        return update_readmes(summary, check=args.check)
    draw_charts(summary)
    return 0


if __name__ == "__main__":
    sys.exit(main())
