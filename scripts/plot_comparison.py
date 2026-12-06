#!/usr/bin/env python3
"""Графики сравнения undine 1.0.0 с CoolProp и freesteam для README демо.

Числа — замер 6 декабря 2026 (МСК), те же, что в документации undine 1.0.0.
Пересчёт: python3 scripts/plot_comparison.py
"""
from __future__ import annotations

from pathlib import Path

import matplotlib.pyplot as plt
import numpy as np
from matplotlib.ticker import LogLocator, NullFormatter

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "docs" / "images"

# нс на вызов, медиана 7 раундов, undine 1.0.0 (683a99a).
SPEED_LABELS = [
    "(p,T) liquid",
    "(p,T) region 3",
    "(p,h) liquid",
    "(p,h) VVER",
    "(p,h) mixture",
    "T_s(p)",
]
SPEED = {
    "undine IF97": [118, 344, 1157, 1453, 535, 103],
    "undine cache": [162, 118, 868, 818, 417, 72],
    "undine spline": [180, 131, 102, 79, 350, 523],
    "CoolProp IF97.h": [870, 6276, 7430, 8035, 14955, 9.3],
    "CoolProp SVDSBTL": [459, 414, 476, 396, 210, 48],
    "freesteam": [1363, 6200, 1513, 3710, 3295, 23],
}

# Относительная |ΔT| для (p,h) на случайных наборах (медиана / максимум).
ACC_LABELS = ["median", "maximum"]
ACC = {
    "undine IF97": [2e-16, 1e-13],
    "undine cache": [3e-8, 3e-6],
    "undine spline": [1e-11, 2e-5],
    "CoolProp IF97.h": [7e-6, 8e-5],
    "CoolProp SVDSBTL": [2e-8, 1e-3],
    "freesteam": [6e-7, 8e-5],
}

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

CAPTION = (
    "undine 1.0.0  ·  6 Dec 2026 (MSK)  ·  gcc 15.2, −O3 −march=native  ·  "
    "median of 7 rounds, 8192 points  ·  VM with background load"
)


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


def finish(fig, path: Path, title: str):
    fig.suptitle(title, y=1.02)
    fig.text(0.0, -0.04, CAPTION, fontsize=8, color="#555555")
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


def main():
    style()
    fig, ax = plt.subplots(figsize=(11.2, 5.6))
    grouped_bars(ax, SPEED_LABELS, SPEED, "ns per call", 5, 4e4)
    finish(
        fig,
        OUT / "comparison-speed-1.0.0.png",
        "Time per call, undine 1.0.0 vs CoolProp 8.1.0 and freesteam",
    )

    fig, ax = plt.subplots(figsize=(11.2, 5.2))
    grouped_bars(
        ax,
        ACC_LABELS,
        ACC,
        "relative |ΔT| for T(p, h)",
        5e-17,
        5e-3,
    )
    finish(
        fig,
        OUT / "comparison-inverse-1.0.0.png",
        "Inverse T(p, h) error vs undine IF97, random point sets",
    )


if __name__ == "__main__":
    main()
