#include <benchmark/benchmark.h>

void BM_Addition(benchmark::State& state) {
    for (auto _ : state) {
        int x = 1 + 2;
        benchmark::DoNotOptimize(x);
    }
}

BENCHMARK(BM_Addition);
