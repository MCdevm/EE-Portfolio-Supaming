%% 1D Signal Sampling, DTFT, and DFT/FFT Aliasing Analysis (MATLAB 2024a)
% Course: Signals and Systems (631231-165), Silpakorn University
% Authors: Supaming Prombut (670910628) & Supattra Phimthongngam (670910411)
%
% Reproduces the 4 Nyquist-Shannon sampling regimes for x(t) = sin(2*pi*50*t):
%   Case A: fs = 600 Hz (Oversampling, fs >> 2*f0)
%   Case B: fs = 110 Hz (Slightly above Nyquist, fs > 2*f0)
%   Case C: fs = 100 Hz (Critical zero-crossing rate, fs = 2*f0)
%   Case D: fs =  75 Hz (Undersampling / Aliasing -> folds to 25 Hz)

clear; clc; close all;

%% 1. Parameters & Continuous-Time Baseline
f0 = 50;                    % Signal frequency (Hz)
T_dur = 0.15;               % Time-domain display window (s)
fs_analog = 10000;          % High-rate baseline approximating continuous-time
t_c = 0:1/fs_analog:T_dur;
x_c = sin(2*pi*f0*t_c);

fs_list = [600, 110, 100, 75];
labels = { ...
    'Case A: Oversampling (f_s = 600 Hz)', ...
    'Case B: Slightly Above Nyquist (f_s = 110 Hz)', ...
    'Case C: Critical Sampling (f_s = 100 Hz = 2f_0)', ...
    'Case D: Undersampling / Aliasing (f_s = 75 Hz)'};
colors = {'b', 'm', 'g', 'r'};

%% 2. Time-Domain Sampled Waveforms
figure('Name', '1D Sampling - Time Domain', 'Color', 'w');
for idx = 1:numel(fs_list)
    fs = fs_list(idx);
    n = 0:floor(T_dur * fs);
    t_s = n / fs;
    x_s = sin(2*pi*f0*t_s);

    subplot(4, 1, idx);
    plot(t_c, x_c, 'k:', 'LineWidth', 1.0); hold on;
    stem(t_s, x_s, colors{idx}, 'filled', 'LineWidth', 1.2, 'MarkerSize', 4);
    grid on; ylim([-1.25 1.25]);
    title(labels{idx});
    ylabel('x_s(t)');
    if idx == 4, xlabel('Time (s)'); end
end

%% 3. DTFT Magnitude Approximation across [-3*pi, 3*pi]
T_spec = 0.60;              % Duration giving crisp spectral peaks
w = linspace(-3*pi, 3*pi, 4001);

figure('Name', '1D DTFT Magnitude Spectrum', 'Color', 'w');
for idx = 1:numel(fs_list)
    fs = fs_list(idx);
    n = 0:round(T_spec * fs) - 1;
    x_n = sin(2*pi*(f0/fs)*n);
    % Normalized DTFT magnitude
    X_dtft = (2 / numel(n)) * abs(x_n * exp(-1j * (n.' * w)));

    subplot(4, 1, idx);
    plot(w, X_dtft, 'b', 'LineWidth', 1.2); grid on;
    xlim([-3*pi 3*pi]); ylim([0 1.3]);
    xticks([-3*pi -2*pi -pi 0 pi 2*pi 3*pi]);
    xticklabels({'-3\pi','-2\pi','-\pi','0','\pi','2\pi','3\pi'});
    title(sprintf('%s | \\omega_d = %.3f\\pi rad/sample', labels{idx}, 2*f0/fs));
    ylabel('|X(e^{j\omega})|');
    if idx == 4, xlabel('\omega (rad/sample)'); end
end

%% 4. DFT / FFT Magnitude Spectrum
figure('Name', '1D DFT/FFT Magnitude Spectrum', 'Color', 'w');
for idx = 1:numel(fs_list)
    fs = fs_list(idx);
    N = round(T_spec * fs);
    n = 0:N-1;
    x_n = sin(2*pi*(f0/fs)*n);
    k = 0:N-1;
    X_dft = (2 / N) * abs(fft(x_n));

    subplot(4, 1, idx);
    stem(k, X_dft, 'filled', 'MarkerSize', 3); hold on;
    xline(N/2, 'k--', 'Nyquist Limit (N/2)', 'LabelVerticalAlignment', 'bottom');
    grid on; ylim([0 1.3]);
    title(sprintf('%s | N = %d', labels{idx}, N));
    ylabel('|X[k]|');
    if idx == 4, xlabel('k (DFT bin index)'); end
end
