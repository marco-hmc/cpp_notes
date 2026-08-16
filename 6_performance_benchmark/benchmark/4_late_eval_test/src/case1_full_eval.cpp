// case1_full_eval.cpp
// 研究问题：延迟计算（std::function 惰性队列）相比立即求值，全量求值场景下
//           额外开销（间接调用）有多大？
// 变体：eager（循环直算基线）/ lazy_full（std::function 队列全量求值）
// 参数：表达式数 N ∈ {1e4, 1e5, 1e6}
// 预期：lazy_full 慢于 eager（std::function 间接调用 + 无法内联），
//       差距约 1-2 倍，即延迟计算的"全量求值"代价。

#include <benchmark/benchmark.h>

#include <cstddef>
#include <vector>

#include "late_eval.h"

using namespace late_eval;

// 与 lazy 队列等价的"表达式"：a[i]*b[i] + c[i]，数据随索引变化
static void BM_eager(benchmark::State& state) {
    size_t n = static_cast<size_t>(state.range(0));
    std::vector<int> a(n), b(n), c(n);
    for (size_t i = 0; i < n; ++i) {
        a[i] = static_cast<int>(i % 11);
        b[i] = static_cast<int>(i % 13);
        c[i] = static_cast<int>(i % 17);
    }
    for (auto _ : state) {
        int sum = 0;
        for (size_t i = 0; i < n; ++i) {
            sum += a[i] * b[i] + c[i];  // 立即求值
        }
        benchmark::DoNotOptimize(sum);
    }
}

static void BM_lazy_full(benchmark::State& state) {
    size_t n = static_cast<size_t>(state.range(0));
    std::vector<int> a(n), b(n), c(n);
    for (size_t i = 0; i < n; ++i) {
        a[i] = static_cast<int>(i % 11);
        b[i] = static_cast<int>(i % 13);
        c[i] = static_cast<int>(i % 17);
    }
    LateEvaluation eval;
    for (size_t i = 0; i < n; ++i) {
        eval.add_task([&a, &b, &c, i] { return a[i] * b[i] + c[i]; });
    }
    for (auto _ : state) {
        int sum = eval.evaluate_all();  // 全量求值
        benchmark::DoNotOptimize(sum);
    }
}

constexpr int64_t N1 = 10000;
constexpr int64_t N2 = 100000;
constexpr int64_t N3 = 1000000;

BENCHMARK(BM_eager)->Arg(N1)->Arg(N2)->Arg(N3)->Unit(benchmark::kMillisecond);
BENCHMARK(BM_lazy_full)->Arg(N1)->Arg(N2)->Arg(N3)->Unit(benchmark::kMillisecond);
