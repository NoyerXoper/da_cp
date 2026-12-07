#include <iostream>
#include <iomanip>

#include "lib.hpp"
#define MINIMP3_IMPLEMENTATION
#include "minimp3.h"
#include "minimp3_ex.h"

std::vector<short> decoder(const std::string& path) {
    mp3dec_t mp3d;
    mp3dec_file_info_t info;
    if (mp3dec_load(&mp3d, path.c_str(), &info, NULL, NULL)) {
        throw std::runtime_error("Decode error");
    }
    std::vector<short> res(info.buffer, info.buffer + info.samples);
    free(info.buffer);
    return res;
}

int main() {
    constexpr std::size_t w = 4096;
    constexpr std::size_t h = 1024;
    constexpr std::size_t prec = 10;
    const std::string path{"./input.mp3"};
    const std::vector<short> audio_decoded = decoder(path);
    const std::vector<double> hann = fft::make_hann(w);
    std::size_t N = audio_decoded.size();
    std::vector<fft::cd> transformed(w);
    std::vector<fft::cd> out(w);

    for (std::size_t i = 0; i + w <= N; i += h) {
        for (std::size_t j = 0; j < w; ++j) {
            transformed[j] = audio_decoded[i + j] * hann[j];
        }

        fft::fft(transformed, out);
        double ans = 0;
        for (fft::cd& v: out) {
            ans = std::max(ans, std::abs(v));
        }
        std::cout << std::fixed << std::setprecision(prec) << ans << "\n";
    }
}