"""Draw docs/img/architecture.png: the firmware layers of the calculator.

Run:  uv run --with matplotlib python docs/draw_architecture.py
"""
from pathlib import Path

import matplotlib.pyplot as plt
from matplotlib.patches import FancyBboxPatch

OUT = Path(__file__).resolve().parent / "img" / "architecture.png"

GIVEN = "#e8edf3"      # code given by the teachers or by NXP
GIVEN_EDGE = "#8a9bb0"
LAB = "#fde8c8"        # code written in the lab
LAB_EDGE = "#d9822b"
HW = "#dfeee0"         # hardware
HW_EDGE = "#6b9b6f"
TEXT = "#1f2933"


def box(ax, x, y, w, h, title, lines, face, edge, title_size=11):
    ax.add_patch(FancyBboxPatch((x, y), w, h, boxstyle="round,pad=0.02,rounding_size=0.12",
                                facecolor=face, edgecolor=edge, linewidth=1.6))
    ax.text(x + w / 2, y + h - 0.28, title, ha="center", va="top",
            fontsize=title_size, fontweight="bold", color=TEXT)
    for i, line in enumerate(lines):
        ax.text(x + w / 2, y + h - 0.72 - 0.36 * i, line, ha="center", va="top",
                fontsize=8.6, color=TEXT)


def main():
    fig, ax = plt.subplots(figsize=(12, 7.2), dpi=150)
    ax.set_xlim(0, 12)
    ax.set_ylim(0, 7.2)
    ax.axis("off")

    ax.text(6, 7.05, "Scientific calculator on the NXP LPC55S69 — firmware layers",
            ha="center", va="top", fontsize=14, fontweight="bold", color=TEXT)

    # application
    box(ax, 0.3, 5.15, 11.4, 1.35, "calc interpreter",
        ["expressions, matrices, complex numbers, user functions, plots, fft()",
         "calls the porting layer through sysdep.h"], GIVEN, GIVEN_EDGE)

    # porting layer (lab work)
    box(ax, 0.3, 2.75, 2.7, 2.15, "Terminal",
        ["VT100 over USART0", "cursor, clear line", "arrow / Home / F-key", "decoding"], LAB, LAB_EDGE)
    box(ax, 3.2, 2.75, 1.9, 2.15, "Clock",
        ["SysTick 1 ms", "time(), wait()", "23-bit counter"], LAB, LAB_EDGE)
    box(ax, 5.3, 2.75, 2.7, 2.15, "Files",
        ["SD card detection", "FatFs: mount, cd, mkdir, rm", "fopen/fprintf via the", "newlib syscalls"], LAB, LAB_EDGE)
    box(ax, 8.2, 2.75, 1.85, 2.15, "DSP",
        ["PowerQuad", "pqfft, pqifft", "(q31) and", "pqcos (float)"], LAB, LAB_EDGE)
    box(ax, 10.25, 2.75, 1.45, 2.15, "Sensor",
        ["accel()", "MMA8652", "over I2C"], LAB, LAB_EDGE)

    # drivers
    box(ax, 0.3, 1.45, 11.4, 1.05, "NXP MCUXpresso SDK drivers · FatFs · SD/MMC stack · LCD driver",
        ["USART, SDIF, I2C, PowerQuad, CMSIS SysTick, ILI9341 + touch"], GIVEN, GIVEN_EDGE, title_size=10)

    # hardware
    box(ax, 0.3, 0.1, 11.4, 1.1, "LPCXpresso55S69",
        ["Cortex-M33 150 MHz + PowerQuad · USB-UART console · microSD · MMA8652 accelerometer · TFT LCD"],
        HW, HW_EDGE, title_size=10)

    # legend
    for i, (face, edge, label) in enumerate([(LAB, LAB_EDGE, "lab work (this repository)"),
                                             (GIVEN, GIVEN_EDGE, "given: teachers / NXP / FatFs"),
                                             (HW, HW_EDGE, "hardware")]):
        x = 0.35 + i * 3.9
        ax.add_patch(FancyBboxPatch((x, 6.62), 0.28, 0.18, boxstyle="round,pad=0.01",
                                    facecolor=face, edgecolor=edge, linewidth=1.2))
        ax.text(x + 0.4, 6.71, label, va="center", fontsize=9, color=TEXT)

    OUT.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(OUT, bbox_inches="tight", facecolor="white")
    print(f"written {OUT}")


if __name__ == "__main__":
    main()
