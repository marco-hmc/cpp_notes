// case1_merge.cpp
// 研究问题：内存受限场景下，外部排序（chunk 内排 + k 路归并）相比一次性全排
//           多出的归并开销有多大？归并路数 k 的影响？
// 变体：sort_full（std::sort 全排基线）/ chunked_k4（chunk=4）/ chunked_k16（chunk=16）
// 参数：N ∈ {1e6, 1e7}；数据随机打乱（mt19937 固定种子）
// 预期：全排最快；chunked 多出归并的堆操作与拷贝开销，但保持 O(N log N) 量级；
//       k 越大单 chunk 越小（更贴近真实外部排序的内存限制），开销略增。

#include <benchmark/benchmark.h>

#include <algorithm>
#include <cstddef>
#include <random>
#include <vector>

#include "external_sort.h"

using namespace external_sort;

static std::vector<int> make_data(size_t n) {
    std::vector<int> v(n);
    std::mt19937 gen(42);
    for (size_t i = 0; i < n; ++i) v[i] = static_cast<int>(gen());
    return v;
}

static void BM_sort_full(benchmark::State& state) {
    size_t n = static_cast<size_t>(state.range(0));
    std::vector<int> data = make_data(n);
    for (auto _ : state) {
        std::vector<int> work = data;
        std::sort(work.begin(), work.end());
        benchmark::DoNotOptimize(work[0]);
    }
}

static void BM_chunked(benchmark::State& state) {
    size_t n = static_cast<size_t>(state.range(0));
    size_t k = static_cast<size_t>(state.range(1));
    std::vector<int> data = make_data(n);
    for (auto _ : state) {
        std::vector<int> out = chunked_merge_sort(data, k);
        benchmark::DoNotOptimize(out[0]);
    }
}

constexpr int64_t N1 = 1000000;
constexpr int64_t N2 = 10000000;

BENCHMARK(BM_sort_full)->Arg(N1)->Arg(N2)->Unit(benchmark::kMillisecond);
BENCHMARK(BM_chunked)->Args({N1, 4})->Args({N1, 16})->Args({N2, 4})->Args({N2, 16})
    ->Unit(benchmark::kMillisecond);
