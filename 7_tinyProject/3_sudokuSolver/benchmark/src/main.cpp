#include <benchmark/benchmark.h>

#include <fstream>
#include <iostream>

// extern void BM_Addition(benchmark::State& state);
// extern void BM_Subtraction(benchmark::State& state);

// BENCHMARK(BM_Addition);
// BENCHMARK(BM_Subtraction);

int main(int argc, char** argv) {
    ::benchmark::Initialize(&argc, argv);
    if (::benchmark::ReportUnrecognizedArguments(argc, argv)) return 1;
    ::benchmark::RunSpecifiedBenchmarks();
    ::benchmark::Shutdown();
    return 0;
}
