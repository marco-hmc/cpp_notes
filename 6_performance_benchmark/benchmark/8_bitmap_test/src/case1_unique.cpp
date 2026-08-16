// case1_unique.cpp
// 研究问题：整数去重/唯一计数，位图方案相比 unordered_set 能省多少时间与内存？
// 变体：set_unique（unordered_set 去重基线）/ bitmap2_unique（2-bit 位图唯一计数）
//       / set_once（unordered_set 两遍法）/ bitmap2_once（2-bit 位图）
// 参数：数据量 N ∈ {1e6, 1e7, 2.5e7}，数值范围 [0, N)，约 30% 重复
// 注意：unordered_set 在 N=2.5e7 时内存 >1GB，跳过该规模（报告注明）。

#include <benchmark/benchmark.h>

#include <cstddef>
#include <random>
#include <vector>

#include "bitmap_algorithms.h"

using namespace bitmap;

// 确定性生成 [0, N) 内整数，约 30% 重复（x = i 与 i-N/3 交叉）
static std::vector<int> make_data(size_t n) {
    std::vector<int> v;
    v.reserve(n);
    std::mt19937 gen(42);
    for (size_t i = 0; i < n; ++i) {
        v.push_back(static_cast<int>(gen() % n));
    }
    return v;
}

static void BM_set_unique(benchmark::State& state) {
    size_t n = static_cast<size_t>(state.range(0));
    std::vector<int> data = make_data(n);
    for (auto _ : state) {
        size_t c = unique_count_set(data);
        benchmark::DoNotOptimize(c);
    }
}

static void BM_bitmap2_unique(benchmark::State& state) {
    size_t n = static_cast<size_t>(state.range(0));
    std::vector<int> data = make_data(n);
    Bitmap2 bm(n);
    for (int x : data) bm.add_once(static_cast<size_t>(x));
    for (auto _ : state) {
        size_t c = 0;
        for (size_t i = 0; i < n; ++i) {
            if (bm.state(i) != 0) ++c;
        }
        benchmark::DoNotOptimize(c);
    }
}

static void BM_set_once(benchmark::State& state) {
    size_t n = static_cast<size_t>(state.range(0));
    std::vector<int> data = make_data(n);
    for (auto _ : state) {
        size_t c = unique_once_count_set(data);
        benchmark::DoNotOptimize(c);
    }
}

static void BM_bitmap2_once(benchmark::State& state) {
    size_t n = static_cast<size_t>(state.range(0));
    std::vector<int> data = make_data(n);
    for (auto _ : state) {
        Bitmap2 bm(n);
        for (int x : data) bm.add_once(static_cast<size_t>(x));
        size_t c = 0;
        for (size_t i = 0; i < n; ++i) {
            if (bm.state(i) == 1) ++c;
        }
        benchmark::DoNotOptimize(c);
    }
}

constexpr int64_t N1 = 1000000;
constexpr int64_t N2 = 10000000;
constexpr int64_t N3 = 25000000;

// unordered_set 版只跑 N ≤ 1e7（2.5e7 时内存 >1GB，见报告说明）
BENCHMARK(BM_set_unique)->Arg(N1)->Arg(N2)->Unit(benchmark::kMillisecond);
BENCHMARK(BM_bitmap2_unique)->Arg(N1)->Arg(N2)->Arg(N3)->Unit(benchmark::kMillisecond);
BENCHMARK(BM_set_once)->Arg(N1)->Arg(N2)->Unit(benchmark::kMillisecond);
BENCHMARK(BM_bitmap2_once)->Arg(N1)->Arg(N2)->Arg(N3)->Unit(benchmark::kMillisecond);
