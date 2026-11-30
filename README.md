# Scientific calculator on the NXP LPC55S69 (bare-metal porting layer)

*[Version française](README.fr.md)*

A MATLAB-like calculator running bare-metal on the **LPCXpresso55S69** board (Arm Cortex-M33, MCUXpresso SDK). The interpreter was given. The work is the **hardware layer underneath it**:
- a VT100 terminal on the UART;
- a 1 ms system clock;
- the SD card, with FatFs and the C library file functions;
- FFTs and cosines on the **PowerQuad** DSP coprocessor;
- an I2C accelerometer.

> **How this project was made.** This was a lab of the embedded systems module (SEN) at ENIB, in February 2024.
> - **Given by the teachers:** the calc interpreter (R. Grothmann, E. Bouchare), the NXP SDK drivers, FatFs, the LCD driver and the board files.
> - **Student work:** the porting layer, marked `A COMPLETER` in the starter. My original 2024 code was lost.
> - **This repository:** it starts from the teachers' starter (first commit) and rebuilds that layer in 2026, with the help of an AI coding assistant.
> - **Status:** it builds with `arm-none-eabi-gcc`, and the DSP code is unit-tested on a PC with a simulated PowerQuad. It **has not been run on the board again yet**.

![Firmware layers](docs/img/architecture.png)

## What the porting layer does

| Part | File | What it does |
|---|---|---|
| Terminal | `source/sysdep.c` | Console on USART0 at 115200 bauds, with interrupt-driven ring buffers. VT100 sequences for the line editor (cursor left/right, clear to end of line, clear screen). Decoding of the sequences sent by the arrows, Home/End, Delete, Page Up/Down, Ctrl+arrows and F1–F12. |
| Clock | `source/sysdep.c` | SysTick at 1 ms. `time()` and `wait(s)`, which a key press interrupts. The counter is kept on 23 bits, so the time in seconds stays exact in a float. |
| Files | `source/sysdep.c` | SD card detection by interrupt. FatFs mount and unmount follow the card state. `cd`, `mkdir` and `rm`. The newlib functions `_open`, `_close`, `_read` and `_write` (see below) make `fopen` and `fprintf` work on the SD card. |
| DSP | `source/dsp.c` | `pqfft` and `pqifft`: FFT of 16 to 512 points on the PowerQuad. `pqcos`: cosine on the PowerQuad float coprocessor. |
| Sensor | `source/dsp.c` | `accel()`: the MMA8652FC accelerometer on I2C4, in the ±2 g range. It returns `[ax, ay, az]` in g. |

In the newlib functions, descriptors 0 to 2 are the UART and the others are FatFs files. This is what makes the `mread`, `mwrite`, `dump` and `load` commands work on the SD card.

## The PowerQuad FFT

The LPC55S69 includes the **PowerQuad**, a coprocessor that computes FFTs, filters, matrix operations and transcendental functions in hardware.

Its FFT engine works in **32-bit fixed point**: the internal format must be q31 for transforms, and float for everything else. It handles 16 to 512 points. The calculator works in float, so `pqfft` converts in both directions without losing precision or overflowing:

1. **Scaling.** The input is multiplied by the largest power of two that keeps `max|x|` below 2³⁰/N. A transform of N points can grow by a factor N, so the result still fits in an int32. The input also uses as many bits as possible, because small signals are scaled up.
2. **Engine gain.** In fixed point, the engine may scale its output down to avoid overflow. It does so by a power of two that depends on the transform and the length. Rather than rely on this, `pqfft` measures it once per length with an impulse: the transform of an impulse is flat, and every bin equals the impulse amplitude. The result is then divided by `scale × gain`.
3. **Real signals.** They use the real FFT. Only bins 0 to N/2 are used, and the others are rebuilt by conjugate symmetry, `X[N−k] = conj(X[k])`.
4. **Inverse.** `pqifft` is normalised by 1/N, so `pqifft(pqfft(x))` gives `x` back. `pqfft(x)` equals `N*fft(x)`, because the calculator's own `fft()` is normalised by 1/N.

The machine format is switched to q31 for each transform, then back to float.

## Usage

Connect a terminal (PuTTY, minicom, screen) to the board's USB virtual COM port at 115200 bauds, 8N1.

| Command | Effect |
|---|---|
| `x=-1:0.1:3; plot(x,(x-1)^2-2)` | plots a parabola on the LCD |
| `s=zeros([1,256]); s[1:6]=[10,30,10,30,-50,70];` | builds a 256-point test signal |
| `S0=256*fft(s); S1=pqfft(s); S0[1:4], S1[1:4]` | compares the software FFT with the PowerQuad |
| `max(abs(pqifft(S1)-s))` | measures the error of the round trip |
| `pqcos((0:11)/12*pi)` | computes cosines on the PowerQuad |
| `accel()` | reads the accelerometer |
| `ls`, `cd`, `mkdir`, `rm`, `dump`, `load` | manage the files on the SD card |

[docs/lab_test_commands.txt](docs/lab_test_commands.txt) holds more test commands from the teachers.

## Build

You need the Arm GNU toolchain and GNU make.

```
make            # build/lpc55s69_calc.axf, .bin and .hex
make test       # host unit tests of the DSP code
```

The Makefile reproduces the MCUXpresso configuration: same defines, and a linker script ([gcc/lpc55s69_calc.ld](gcc/lpc55s69_calc.ld)) with the project's memory map:
- 96 KB of SRAM for data, heap and stack;
- 96 KB reserved for the calculator's own stack (`CALC_RAM`);
- a shared-memory region;
- the PowerQuad's private RAM, left free.

To use MCUXpresso IDE instead: *File > Import > Existing Projects into Workspace*. Then build, and flash through the on-board LPC-Link2.

## Tests

`make test` compiles the real `source/dsp.c` on a PC against fakes in [tests/host](tests/host):
- a PowerQuad that computes exact DFTs in fixed point. It runs with and without 1/N output scaling, and puts junk above N/2 in real FFTs;
- an MMA8652 behind the I2C helpers;
- the few calc stack functions that `dsp.c` calls.

The tests cover every length from 16 to 512, real and complex signals, and both audio-sized and tiny amplitudes. They check that:
- `pqfft` matches a double-precision DFT, with a relative error below 1e-5;
- `pqifft(pqfft(x))` gives `x` back, with an error below 1e-4 (2e-5 when the engine scales by 1/N);
- the engine never saturates, and always runs with the q31 machine format;
- the argument checks, `pqcos` and `accel` behave correctly.

Any host C compiler works: `make test HOSTCC=gcc`, or `make test HOSTCC="python -m ziglang cc"`.

## Not included

The starter has two optional extensions, disabled in its configuration. Most of their code is absent from the starter, and they are not rebuilt here:
- `PCM_ENABLE`: audio playback and recording through the WM8904 codec (I2S + DMA), and a real-time filter;
- `MULTICORE_APP`: the LCD driven by the second Cortex-M33 core, with drawing commands sent through the mailbox.

## Repository layout

```
source/                calc interpreter (given), sysdep.c and dsp.c (lab work)
board/ device/ drivers/ startup/ CMSIS/ component/ utilities/
                       NXP SDK and board files
fatfs/ sdmmc/ codec/ lcd/
                       FatFs, SD/MMC stack, audio codec and LCD drivers
gcc/                   linker script and newlib support for the Makefile build
tests/host/            unit tests of dsp.c with a simulated PowerQuad
docs/                  architecture figure, its script, the teachers' test commands
```

## Credits and licences

- calc interpreter: © 1993–2021 R. Grothmann, © 2021–2022 E. Bouchare. ENIB course material; the rights remain with the authors.
- NXP MCUXpresso SDK (drivers, board files, SD/MMC stack, codec, LCD): BSD-3-Clause; some CMSIS files are Apache-2.0.
- FatFs R0.14b: © ChaN, FatFs licence (BSD style).
- Lab code (the completed functions of `source/sysdep.c` and `source/dsp.c`), `gcc/`, `tests/`, `docs/` and the `Makefile`: Théo de Morais.
