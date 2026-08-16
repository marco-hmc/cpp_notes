// case2_presence.cpp
// 研究问题：存在性查询，位图 O(1) 查询相比 unordered_set 查询差多少？
// 变体：set_query（unordered_set::contains 基线）/ bitmap_query（1-bit 位图 test）
// 参数：数据量 N = 1e7，查询 1e7 次（命中率 50%）
// 预期：位图查询快一个数量级（无哈希计算 + 顺序内存访问 + 无缓存缺失）。

#include <benchmark/benchmark.h>

#include <cstddef>
#include <random>
#include <vector>

#include "bitmap_algorithms.h"

using namespace bitmap;

constexpr size_t kN = 10'000'000;
constexpr size_t kQueries = 10'000'000;

static void BM_set_query(benchmark::State& state) {
    std::vector<int> data(kN);
    std::mt19937 gen(42);
    for (size_t i = 0; i < kN; ++i) data[i] = static_cast<int>(gen() % kN);
    std::unordered_set<int> s(data.begin(), data.end());
    std::vector<int> queries(kQueries);
    for (size_t i = 0; i < kQueries; ++i) queries[i] = static_cast<int>(gen() % (2 * kN));

    for (auto _ : state) {
        int found = 0;
        for (int q : queries) {
            if (s.count(q) > 0) ++found;
        }
        benchmark::DoNotOptimize(found);
    }
}

static void BM_bitmap_query(benchmark::State& state) {
    std::vector<int> data(kN);
    std::mt19937 gen(42);
    for (size_t i = 0; i < kN; ++i) data[i] = static_cast<int>(gen() % kN);
    Bitmap1 bm(2 * kN);
    for (int x : data) bm.set(static_cast<size_t>(x));
    std::vector<int> queries(kQueries);
    for (size_t i = 0; i < kQueries; ++i) queries[i] = static_cast<int>(gen() % (2 * kN));

    for (auto _ : state) {
        int found = 0;
        for (int q : queries) {
            if (bm.test(static_cast<size_t>(q))) ++found;
        }
        benchmark::DoNotOptimize(found);
    }
}

BENCHMARK(BM_set_query)->Unit(benchmark::kMillisecond);
BENCHMARK(BM_bitmap_query)->Unit(benchmark::kMillisecond);
