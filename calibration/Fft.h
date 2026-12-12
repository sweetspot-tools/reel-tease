#pragma once

// A small radix-2 FFT, enough for offline alignment and analysis. Not for the audio callback.

#include <complex>
#include <cstddef>
#include <vector>

namespace reeltease::calibration
{
std::size_t nextPowerOfTwo(std::size_t n) noexcept;

// In place; the size must be a power of two. `inverse` includes the 1/N scaling.
void fft(std::vector<std::complex<double>>& data, bool inverse = false);

// Cross-correlation: result[k] = sum_n reference[n] * signal[n + k] for k = 0 .. signal.size() - reference.size().
// Empty when the signal is shorter than the reference.
std::vector<double> crossCorrelate(const std::vector<float>& reference, const std::vector<float>& signal);

// The same for several references against one signal, sharing the signal's transform and packing two real transforms
// into each complex one: roughly a third of the work of calling crossCorrelate for each. result[i] belongs to refs[i].
std::vector<std::vector<double>> crossCorrelateMany(const std::vector<std::vector<float>>& references, const std::vector<float>& signal);
} // namespace reeltease::calibration
