#include "Fft.h"

#include <cmath>

namespace reeltease::calibration
{
namespace
{
constexpr double kPi = 3.14159265358979323846;
}

std::size_t nextPowerOfTwo(std::size_t n) noexcept
{
    std::size_t p = 1;
    while (p < n)
        p <<= 1;
    return p;
}

void fft(std::vector<std::complex<double>>& a, bool inverse)
{
    const std::size_t n = a.size();
    if (n < 2)
        return;
    for (std::size_t i = 1, j = 0; i < n; ++i)
    {
        std::size_t bit = n >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j)
            std::swap(a[i], a[j]);
    }
    for (std::size_t len = 2; len <= n; len <<= 1)
    {
        const double angle = 2.0 * kPi / static_cast<double>(len) * (inverse ? 1.0 : -1.0);
        const std::complex<double> wlen(std::cos(angle), std::sin(angle));
        for (std::size_t i = 0; i < n; i += len)
        {
            std::complex<double> w(1.0, 0.0);
            for (std::size_t k = 0; k < len / 2; ++k)
            {
                const auto u = a[i + k];
                const auto v = a[i + k + len / 2] * w;
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
                w *= wlen;
            }
        }
    }
    if (inverse)
        for (auto& x : a)
            x /= static_cast<double>(n);
}

std::vector<double> crossCorrelate(const std::vector<float>& reference, const std::vector<float>& signal)
{
    if (reference.empty() || signal.size() < reference.size())
        return {};
    const std::size_t size = nextPowerOfTwo(reference.size() + signal.size());
    std::vector<std::complex<double>> a(size), b(size);
    for (std::size_t i = 0; i < reference.size(); ++i)
        a[i] = reference[i];
    for (std::size_t i = 0; i < signal.size(); ++i)
        b[i] = signal[i];
    fft(a);
    fft(b);
    for (std::size_t i = 0; i < size; ++i)
        a[i] = std::conj(a[i]) * b[i];
    fft(a, true);
    std::vector<double> out(signal.size() - reference.size() + 1);
    for (std::size_t k = 0; k < out.size(); ++k)
        out[k] = a[k].real();
    return out;
}
} // namespace reeltease::calibration
