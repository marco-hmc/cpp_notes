// case1_access.cpp
// 研究问题：边界检查的真实代价——无检查 vs if 检查（合法索引，分支预测命中）vs
//           if 检查（50% 越界，分支预测混乱）。
// 变体：raw_read / checked_read_hit / checked_read_mixed
// 参数：操作次数 1e7，缓冲区 1e7 元素，随机索引（mt19937 固定种子）
// 预期：hit 场景检查开销极小（分支预测命中）；mixed 场景开销显著（预测失败惩罚）。

#include <benchmark/benchmark.h>

#include <cstddef>
#include <random>
#include <vector>

#include "data_buffer.h"

using namespace bounds_check;

constexpr size_t kBufferSize = 10'000'000;
constexpr size_t kOps = 10'000'000;

// 预生成随机索引（计时循环外），消除 RNG 开销
static std::vector<size_t> make_indices(size_t n, bool half_invalid) {
    std::vector<size_t> idx(n);
    std::mt19937 gen(42);
    std::uniform_int_distribution<size_t> dist(0, kBufferSize - 1);
    for (size_t i = 0; i < n; ++i) {
        if (half_invalid && i % 2 == 0) {
            idx[i] = kBufferSize + dist(gen) % kBufferSize;  // 越界
        } else {
            idx[i] = dist(gen);
        }
    }
    return idx;
}

static void BM_raw_read(benchmark::State& state) {
    DataBuffer buffer(kBufferSize);
    std::vector<size_t> idx = make_indices(kOps, false);
    for (auto _ : state) {
        int sum = 0;
        for (size_t i = 0; i < kOps; ++i) {
            sum += buffer.performance_read(idx[i]);  // 无检查
        }
        benchmark::DoNotOptimize(sum);
    }
}

static void BM_checked_read_hit(benchmark::State& state) {
    DataBuffer buffer(kBufferSize);
    std::vector<size_t> idx = make_indices(kOps, false);
    for (auto _ : state) {
        int sum = 0;
        for (size_t i = 0; i < kOps; ++i) {
            int v = buffer.checked_read(idx[i]);  // 全部合法，分支预测命中
            sum += v;
        }
        benchmark::DoNotOptimize(sum);
    }
}

static void BM_checked_read_mixed(benchmark::State& state) {
    DataBuffer buffer(kBufferSize);
    std::vector<size_t> idx = make_indices(kOps, true);  // 50% 越界
    for (auto _ : state) {
        int sum = 0;
        for (size_t i = 0; i < kOps; ++i) {
            int v = buffer.checked_read(idx[i]);  // 分支预测失败
            sum += v;
        }
        benchmark::DoNotOptimize(sum);
    }
}

BENCHMARK(BM_raw_read)->Unit(benchmark::kMillisecond);
BENCHMARK(BM_checked_read_hit)->Unit(benchmark::kMillisecond);
BENCHMARK(BM_checked_read_mixed)->Unit(benchmark::kMillisecond);
