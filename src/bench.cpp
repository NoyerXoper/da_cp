#include <benchmark/benchmark.h>

#include "lib.hpp"

#include <cmath>
#include <complex>
#include <ranges>
#include <random>
#include <string>
#include <vector>

namespace {

std::vector<fft::cd> make_signal(std::size_t N) {
    std::mt19937 rng(42);
    std::uniform_real_distribution<double> dist(-1.0, 1.0);
    std::vector<fft::cd> in(N);
    for (auto& x : in) {
        x = fft::cd(dist(rng), 0.0);
    }
    return in;
}

std::vector<fft::cd> naive_dft(const std::vector<fft::cd>& in) {
    const std::size_t N = in.size();
    std::vector<fft::cd> w(N);
    for (auto [j, wi] : std::views::enumerate(w)) {
        const double angle = -2.0 * std::numbers::pi * j / N;
        wi = fft::cd(std::cos(angle), std::sin(angle));
    }
    std::vector<fft::cd> out(N);
    for (auto [k, ok] : std::views::enumerate(out)) {
        fft::cd sum(0.0, 0.0);
        for (auto [j, x] : std::views::enumerate(in)) {
            sum += x * w[(j * k) % N];
        }
        ok = sum;
    }
    return out;
}

} // namespace

int main(int argc, char** argv) {
    benchmark::Initialize(&argc, argv);

    for (auto p : std::views::iota(6uz, 21uz)) {
        const std::size_t N = std::size_t(1) << p;

        benchmark::RegisterBenchmark(
            "FFT/" + std::to_string(N),
            [N](benchmark::State& state) {
                std::vector<fft::cd> in = make_signal(N);
                std::vector<fft::cd> out(N);
                for (auto _ : state) {
                    fft::fft(in, out);
                }
            })
            ->Unit(benchmark::kMicrosecond);

        if (p <= 13) {
            benchmark::RegisterBenchmark(
                "NaiveDFT/" + std::to_string(N),
                [N](benchmark::State& state) {
                    std::vector<fft::cd> in = make_signal(N);
                    for (auto _ : state) {
                        naive_dft(in);
                    }
                })
                ->Unit(benchmark::kMicrosecond);
        }
    }

    benchmark::RunSpecifiedBenchmarks();
    benchmark::Shutdown();
    return 0;
}
