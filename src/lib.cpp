#include "lib.hpp"

#include <stdexcept>
#include <bit>

#include <iostream>

namespace fft {

std::size_t reverseBits(std::size_t x, short suff_size) noexcept {
    std::size_t ans = 0;
    for(std::size_t i = 0; i < suff_size; ++i) {
        ans <<= 1;
        ans |= x & 1;
        x >>= 1;
    }
    return ans;
}

void fft(std::span<cd> in, std::span<cd> out) {
    std::size_t N = in.size();
    if (std::popcount(N) != 1) {
        throw std::logic_error("The size of in must be power of 2");
    }

    if (in.size() > out.size()) {
        throw std::logic_error("Too few space in out, must be at least in.size()");
    }
    std::size_t k = std::countr_zero(N);
    for (std::size_t i = 0; i < N; ++i) {
        out[i] = in[reverseBits(i, k)];
    }

    for (std::size_t len = 2; len <= N; len *= 2) {
        double angle = -2.0 * std::numbers::pi / len;
        cd w0{std::cos(angle), std::sin(angle)};
        for (std::size_t i = 0; i < N; i += len) {
            cd w{1.0, 0.0};
            for (std::size_t k = 0; k < len/2; ++k) {
                cd even = out[i + k];
                cd odd = out[i + k + len / 2] * w;
                out[i + k] = even + odd;
                out[i + k + len / 2] = even - odd;
                w *= w0;
            }
        }
    }
}

std::vector<cd> fft(std::span<cd> in) {
    std::vector<cd> out(in.size());
    fft(in, out);
    return out;
}

std::vector<double> make_hann(std::size_t N) {
    std::vector<double> hann(N);

    for (std::size_t i = 0; i < N; ++i) {
        hann[i] = 0.5 * (1 - std::cos(2 * std::numbers::pi * i / (N - 1)));
    }

    return hann;
}
}