// case2_partial_eval.cpp
// 研究问题：当只需要部分结果时，延迟计算（按需求值）相比立即全算能省多少？
// 变体：eager_all（立即全算基线）/ lazy_partial（惰性只求值前 k%）
// 参数：N = 1e5 固定，k ∈ {1, 10, 100}（求值比例 1% / 10% / 100%）
// 预期：k=1% 时 lazy 约为 eager 的 1/100；k=100% 时 lazy 反超 eager（间接调用开销）。

#include <benchmark/benchmark.h>

#include <cstddef>
#include <vector>

#include "late_eval.h"

using namespace late_eval;

constexpr size_t kN = 100000;

static void BM_eager_all(benchmark::State& state) {
    std::vector<int> a(kN), b(kN), c(kN);
    for (size_t i = 0; i < kN; ++i) {
        a[i] = static_cast<int>(i % 11);
        b[i] = static_cast<int>(i % 13);
        c[i] = static_cast<int>(i % 17);
    }
    for (auto _ : state) {
        int sum = 0;
        for (size_t i = 0; i < kN; ++i) {
            sum += a[i] * b[i] + c[i];  // 全部立即算完（即使只需要 k%）
        }
        benchmark::DoNotOptimize(sum);
    }
}

static void BM_lazy_partial(benchmark::State& state) {
    size_t k = static_cast<size_t>(state.range(0));  // 求值的数量
    std::vector<int> a(kN), b(kN), c(kN);
    for (size_t i = 0; i < kN; ++i) {
        a[i] = static_cast<int>(i % 11);
        b[i] = static_cast<int>(i % 13);
        c[i] = static_cast<int>(i % 17);
    }
    LateEvaluation eval;
    for (size_t i = 0; i < kN; ++i) {
        eval.add_task([&a, &b, &c, i] { return a[i] * b[i] + c[i]; });
    }
    for (auto _ : state) {
        int sum = eval.evaluate_first(k);  // 只求值前 k 个
        benchmark::DoNotOptimize(sum);
    }
}

BENCHMARK(BM_eager_all)->Unit(benchmark::kMillisecond);
BENCHMARK(BM_lazy_partial)->Arg(kN / 100)->Arg(kN / 10)->Arg(kN)->Unit(benchmark::kMillisecond);
