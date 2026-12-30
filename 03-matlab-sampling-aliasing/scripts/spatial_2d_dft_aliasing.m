%% 2D Spatial Frequency Analysis & Image Aliasing (MATLAB 2024a)
% Course: Signals and Systems (631231-165), Silpakorn University
% Authors: Supaming Prombut (670910628) & Supattra Phimthongngam (670910411)
%
% Computes the centered 2D-DFT log-magnitude spectrum (cycles/pixel & rad/pixel)
% and demonstrates unfiltered 8x spatial downsampling (jaggies / moire aliasing).

clear; clc; close all;

%% 1. Load Image (Uses built-in test image if custom photo is not provided)
img_path = 'input_photo.jpg';
if isfile(img_path)
    rgb = imread(img_path);
else
    warning('input_photo.jpg not found; falling back to MATLAB cameraman/peppers.');
    rgb = imread('peppers.png');
end

if size(rgb, 3) == 3
    gray = double(rgb2gray(rgb));
else
    gray = double(rgb);
end

[M, N] = size(gray);

%% 2. Centered 2D-DFT & Logarithmic Dynamic Range Compression
F_shift = fftshift(fft2(gray));
mag_log = log(1 + abs(F_shift));

fu = linspace(-0.5, 0.5, N);        % cycles / pixel
fv = linspace(-0.5, 0.5, M);
wu = linspace(-pi, pi, N);          % radians / pixel

figure('Name', '2D-DFT Spatial Spectrum', 'Color', 'w');
subplot(1, 2, 1);
imagesc(fu, fv, mag_log);
axis xy; colormap('jet'); colorbar;
title('2D-DFT Spectrum (Cycles per Pixel)');
xlabel('f_u (cycles/pixel)'); ylabel('f_v (cycles/pixel)');

subplot(1, 2, 2);
mid_row = floor(M/2) + 1;
plot(wu, mag_log(mid_row, :), 'LineWidth', 1.1); grid on;
xlim([-pi pi]);
title('Horizontal Spatial Frequency Cross-Section');
xlabel('\omega_u (rad/pixel)'); ylabel('log(1 + |X|)');

%% 3. Unfiltered 8x Downsampling (Demonstrating Spatial & Color Aliasing)
factor = 8;
rgb_alias = rgb(1:factor:end, 1:factor:end, :);
gray_alias = gray(1:factor:end, 1:factor:end);
F_alias_log = log(1 + abs(fftshift(fft2(gray_alias))));

figure('Name', '2D Image Aliasing (8x Unfiltered Downsampling)', 'Color', 'w');
subplot(1, 3, 1);
imshow(rgb);
title(sprintf('Original (%dx%d)', size(rgb, 2), size(rgb, 1)));

subplot(1, 3, 2);
imshow(rgb_alias);
title(sprintf('Aliased %dx (%dx%d)', factor, size(rgb_alias, 2), size(rgb_alias, 1)));

subplot(1, 3, 3);
imagesc(F_alias_log);
axis xy; colormap('jet'); colorbar;
title('Spectrum with Spectral Overlap');
xlabel('u bin'); ylabel('v bin');
