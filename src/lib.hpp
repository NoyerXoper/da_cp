#pragma once

#include <span>
#include <complex>
#include <vector>

namespace fft{
using cd = std::complex<double>;
void fft(std::span<cd> in, std::span<cd> out);
std::vector<cd> fft(std::span<cd> in);

std::vector<double> make_hann(std::size_t N);
} // namesapce fft