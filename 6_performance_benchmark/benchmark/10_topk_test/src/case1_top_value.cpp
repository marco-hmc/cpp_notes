// case1_top_value.cpp
// 研究问题：数值 Top-K 的六种实现，NlogN 全排序 vs NlogK 增量方案差多少？
// 变体：full_sort（基线）/ partial_sort / nth_element / local_elimination /
//       min_heap / quickselect（nth_element 即 STL 的快速选择）
// 参数：N = 1e7 固定，K ∈ {10, 1000}
// 预期：K 很小时增量方案完胜全排序；nth_element 与 partial_sort 接近，
//       min_heap 与 local_elimination 接近（同为 NlogK 单遍扫描）。

#include <benchmark/benchmark.h>

#include <cstddef>
#include <random>
#include <vector>

#include "topk.h"

using namespace topk;

constexpr size_t kN = 10'000'000;

static std::vector<int> make_data() {
    std::vector<int> v(kN);
    std::mt19937 gen(42);
    for (size_t i = 0; i < kN; ++i) v[i] = static_cast<int>(gen());
    return v;
}

#define DEF_BM(name, impl)                                                       \
    static void name(benchmark::State& state) {                                  \
        int k = static_cast<int>(state.range(0));                                \
        std::vector<int> data = make_data();                                     \
        for (auto _ : state) {                                                   \
            std::vector<int> top = impl(data, k);                                \
            benchmark::DoNotOptimize(top[0]);                                    \
        }                                                                        \
    }

DEF_BM(BM_full_sort, by_full_sort)
DEF_BM(BM_partial_sort, by_partial_sort)
DEF_BM(BM_nth_element, by_nth_element)
DEF_BM(BM_local_elimination, by_local_elimination)
DEF_BM(BM_min_heap, by_min_heap)

#undef DEF_BM

#define REGISTER(fn)                        \
    BENCHMARK(fn)                           \
        ->Arg(10)                           \
        ->Arg(1000)                         \
        ->Unit(benchmark::kMillisecond)

REGISTER(BM_full_sort);
REGISTER(BM_partial_sort);
REGISTER(BM_nth_element);
REGISTER(BM_local_elimination);
REGISTER(BM_min_heap);

#undef REGISTER
