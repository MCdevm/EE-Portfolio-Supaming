# 03 — 1D & 2D Signal Sampling and Aliasing Analysis (`MATLAB 2024a`)

**Author:** Supaming Prombut (`670910628`) & Supattra Phimthongngam (`670910411`)  
**Course:** Signals and Systems (`631231-165`), Silpakorn University  
**Full 52-Page Engineering Report (PDF):** [View in Google Drive Portfolio](https://drive.google.com/drive/folders/174BKtkVf_Ubdo43VF4w_Hqb6aRzn5h1B?usp=sharing)

---

## Overview & Methodology

Implemented end-to-end **`MATLAB 2024a`** simulations verifying the **Nyquist-Shannon Sampling Theorem** across both 1D time-series waveforms (`1D CTFT / DTFT / DFT / FFT`) and 2D digital images (`2D-DFT`):

### 1. 1D Signal Sampling (`f0 = 50 Hz` Sine Wave, `T_dur = 0.06s`)
Compared continuous-time baseline (`fs_analog >= 10 kHz`, Dirac Delta CTFT peaks at `±100π rad/s`) against 4 sampling regimes:

| Case | Sampling Rate (`fs`) | Digital Freq (`ωd`) | Behavior & Frequency-Domain Finding |
|---|---|---|---|
| **Case A — Oversampling** | `600 Hz` (`fs >> 2*f0`) | `±π/6` | Wide spectral guard band; `FFT` peaks at `k = N/12, 11N/12`; 100% lossless reconstruction |
| **Case B — Slightly Above Nyquist** | `110 Hz` (`fs > 2*f0`) | `±10π/11` | Spectra move close to `±π` without overlap; `FFT` peaks near `5N/11, 6N/11`; `50 Hz` preserved |
| **Case C — Critical Sampling** | `100 Hz` (`fs = 2*f0`) | `±π` | Zero-crossing alignment yields `x[n] = sin(πn) = 0`, demonstrating practical signal loss at exact Nyquist rate |
| **Case D — Undersampling (Aliasing)** | `75 Hz` (`fs < 2*f0`) | `4π/3` -> folds to `2π/3` | Spectral overlap folds `50 Hz` down to aliased `25 Hz` (`FFT` peaks at `N/3, 2N/3`) |

### 2. 2D Spatial Frequency & Image Aliasing (`2D-DFT`)
- Computed 2D spatial spectrum using `fft2`, `fftshift` (centering DC), and logarithmic compression `log(1 + |X|)` across both **`cycles/pixel`** (`[-0.5, 0.5]`) and **`radians/pixel`** (`[-π, π]`).
- Simulated 8x unfiltered downsampling (`factor = 8`) on grayscale and multi-channel RGB images (green channel reference), demonstrating edge stair-stepping (**Jaggies**), directional spectral overlap, **Moiré patterns**, and false color artifacts.
