// case2_top_frequency.cpp
// 研究问题：词频 Top-K，统计后全排序 vs 统计中维护小根堆差多少？
// 变体：freq_sort（unordered_map + 全排序基线）/ freq_heap（unordered_map + 小根堆）
// 参数：词数 N ∈ {1e6, 1e7}（词表大小 ~N/10），K = 100
// 预期：N 越大、词表越大，堆方案优势越明显（O(M log K) vs O(M log M)，M 为词表大小）。

#include <benchmark/benchmark.h>

#include <cstddef>
#include <random>
#include <string>
#include <unordered_map>
#include <vector>

#include "topk.h"

using namespace topk;

constexpr int64_t kK = 100;

static std::unordered_map<std::string, int> make_freq_map(size_t n) {
    std::unordered_map<std::string, int> mp;
    mp.reserve(n / 10);
    std::mt19937 gen(42);
    for (size_t i = 0; i < n; ++i) {
        // 词表大小约 n/10，保证每个词平均出现 ~10 次
        std::string word = "word_" + std::to_string(gen() % (n / 10));
        ++mp[word];
    }
    return mp;
}

static void BM_freq_sort(benchmark::State& state) {
    size_t n = static_cast<size_t>(state.range(0));
    auto mp = make_freq_map(n);
    for (auto _ : state) {
        auto top = freq_by_sort(mp, kK);
        benchmark::DoNotOptimize(top[0].second);
    }
}

static void BM_freq_heap(benchmark::State& state) {
    size_t n = static_cast<size_t>(state.range(0));
    auto mp = make_freq_map(n);
    for (auto _ : state) {
        auto top = topk_from_map(mp, kK);
        benchmark::DoNotOptimize(top[0].second);
    }
}

constexpr int64_t N1 = 1000000;
constexpr int64_t N2 = 10000000;

BENCHMARK(BM_freq_sort)->Arg(N1)->Arg(N2)->Unit(benchmark::kMillisecond);
BENCHMARK(BM_freq_heap)->Arg(N1)->Arg(N2)->Unit(benchmark::kMillisecond);
