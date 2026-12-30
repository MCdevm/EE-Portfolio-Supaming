# 03 — 1D & 2D Signal Sampling and Aliasing Analysis (`MATLAB 2024a`)

**Author:** Supaming Prombut (`670910628`) & Supattra Phimthongngam (`670910411`)  
**Course:** Signals and Systems (`631231-165`), Silpakorn University  
**Full 52-Page Engineering Report (PDF):** [View in Google Drive Portfolio](https://drive.google.com/drive/folders/174BKtkVf_Ubdo43VF4w_Hqb6aRzn5h1B?usp=sharing)

---

## Overview & Methodology

Implemented end-to-end **`MATLAB 2024a`** simulations verifying the **Nyquist-Shannon Sampling Theorem** across both 1D time-series waveforms (`1D CTFT / DTFT / DFT / FFT`) and 2D digital images (`2D-DFT`):

### 1. 1D Signal Sampling (`f0 = 50 Hz` Sine Wave)
Compared continuous-time baseline (`fs_analog >= 10 kHz`, Dirac Delta CTFT peaks at `±100π rad/s`) against 4 sampling regimes:

| Case | Sampling Rate (`fs`) | Digital Freq (`ωd`) | Behavior & Frequency-Domain Finding |
|---|---|---|---|
| **Case A — Oversampling** | `600 Hz` (`fs >> 2*f0`) | `±π/6` | Wide spectral guard band; `FFT` peaks at `k = N/12, 11N/12`; 100% lossless reconstruction |
| **Case B — Slightly Above Nyquist** | `110 Hz` (`fs > 2*f0`) | `±10π/11` | Spectra move close to `±π` without overlap; `FFT` peaks near `5N/11, 6N/11`; `50 Hz` preserved |
| **Case C — Critical Sampling** | `100 Hz` (`fs = 2*f0`) | `±π` | Zero-crossing alignment yields `x[n] = sin(πn) = 0`, demonstrating practical signal loss at exact Nyquist rate |
| **Case D — Undersampling (Aliasing)** | `75 Hz` (`fs < 2*f0`) | `4π/3` -> folds to `2π/3` | Spectral overlap folds `50 Hz` down to aliased `25 Hz` (`FFT` peaks at `N/3, 2N/3`) |

### 2. 2D Spatial Frequency & Image Aliasing (`2D-DFT`)
- Computed 2D spatial spectrum using `fft2`, `fftshift` (centering DC), and logarithmic compression `log(1 + |X|)` across both **`cycles/pixel`** (`[-0.5, 0.5]`) and **`radians/pixel`** (`[-π, π]`).
- Simulated 8x unfiltered downsampling (`factor = 8`) on grayscale and multi-channel RGB images, demonstrating edge stair-stepping (**Jaggies**), directional spectral overlap, **Moiré patterns**, and false color artifacts.

---

## Simulation Results (`MATLAB 2024a`)

### 1D Time-Domain Sampling (4 Cases)
![1D Sampling 4 Cases](./figures/01_1d_sampling_4cases_time_domain.png)

### 1D Frequency-Domain Spectra (DTFT & DFT/FFT)

| DTFT Magnitude Spectrum (`[-3π, 3π]`) | DFT / FFT Magnitude Spectrum (`k = 0..N-1`) |
|---|---|
| ![DTFT 4 Cases](./figures/02_1d_dtft_spectrum_4cases.png) | ![DFT/FFT 4 Cases](./figures/03_1d_dft_fft_spectrum_4cases.png) |

### 2D Spatial Frequency & Aliasing Demonstration

![Original vs 8x Aliased Image Comparison](./figures/05_2d_image_aliasing_comparison.png)

| Original 2D-DFT Spectrum (`cycles/pixel`) | Spectrum After 8x Downsampling (Overlap / Aliasing) |
|---|---|
| ![2D-DFT Spectrum](./figures/04_2d_spatial_frequency_spectrum.jpg) | ![2D Aliased Spectrum](./figures/06_2d_aliased_spectrum_overlap.png) |

---

## Reproducible MATLAB Scripts

- [`scripts/sampling_1d_nyquist_aliasing.m`](./scripts/sampling_1d_nyquist_aliasing.m) — Reproduces the 4 sampling regimes (`600 / 110 / 100 / 75 Hz`) across time domain, DTFT, and DFT/FFT.
- [`scripts/spatial_2d_dft_aliasing.m`](./scripts/spatial_2d_dft_aliasing.m) — Computes centered `2D-DFT` log-magnitude spectra and demonstrates unfiltered `8x` spatial downsampling.
