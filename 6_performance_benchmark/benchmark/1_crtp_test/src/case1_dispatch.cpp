// case1_dispatch.cpp
// 研究问题：运行时多态（虚函数）vs CRTP 静态多态（std::variant + visit）的调用开销差多少？
// 变体：direct（零抽象基线）/ virtual（虚表分派）/ crtp_single（零分派上界参考）/
//       crtp_variant（静态多态混合类型）
// 参数：形状数 N ∈ {1e5, 1e6, 1e7}
// 预期：virtual 明显慢于 direct；crtp_variant 接近 direct；crtp_single 与 direct 持平。

#include <benchmark/benchmark.h>

#include <vector>

#include "polymorphism.h"

using namespace poly;

static void BM_direct(benchmark::State& state) {
    size_t n = static_cast<size_t>(state.range(0));
    std::vector<Circle> v;
    v.reserve(n);
    for (size_t i = 0; i < n; ++i) v.emplace_back(1.0 + (i % 7));  // 数据随索引变化
    for (auto _ : state) {
        double s = sum_concrete(v);
        benchmark::DoNotOptimize(s);
    }
}

static void BM_virtual(benchmark::State& state) {
    size_t n = static_cast<size_t>(state.range(0));
    auto v = make_shapes(n);
    for (auto _ : state) {
        double s = sum_virtual(v);
        benchmark::DoNotOptimize(s);
    }
}

static void BM_crtp_single(benchmark::State& state) {
    size_t n = static_cast<size_t>(state.range(0));
    std::vector<CircleCRTP> v;
    v.reserve(n);
    for (size_t i = 0; i < n; ++i) v.emplace_back(1.0 + (i % 7));
    for (auto _ : state) {
        double s = sum_crtp_single(v);
        benchmark::DoNotOptimize(s);
    }
}

static void BM_crtp_variant(benchmark::State& state) {
    size_t n = static_cast<size_t>(state.range(0));
    auto v = make_variants(n);
    for (auto _ : state) {
        double s = sum_variant(v);
        benchmark::DoNotOptimize(s);
    }
}

constexpr int64_t N1 = 100000;
constexpr int64_t N2 = 1000000;
constexpr int64_t N3 = 10000000;

BENCHMARK(BM_direct)->Arg(N1)->Arg(N2)->Arg(N3)->Unit(benchmark::kMillisecond);
BENCHMARK(BM_virtual)->Arg(N1)->Arg(N2)->Arg(N3)->Unit(benchmark::kMillisecond);
BENCHMARK(BM_crtp_single)->Arg(N1)->Arg(N2)->Arg(N3)->Unit(benchmark::kMillisecond);
BENCHMARK(BM_crtp_variant)->Arg(N1)->Arg(N2)->Arg(N3)->Unit(benchmark::kMillisecond);
