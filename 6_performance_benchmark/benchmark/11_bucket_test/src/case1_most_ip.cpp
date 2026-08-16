// case1_most_ip.cpp
// 研究问题：海量日志找出现最多的 IP，内存分桶相比全量统计多出的开销有多少？
//           桶数 B 的影响？（分桶是内存受限时的分治策略，内存版模拟）
// 变体：memory（单 unordered_map 基线）/ bucketed（B ∈ {4, 16}）
// 参数：记录数 N ∈ {1e6, 1e7}；IP 池大小 N/10（zipf 式分布：前 10% 的 IP 占 90% 流量）
// 预期：分桶多出一次分发与逐桶建表的开销，但同量级；B 增大开销略增。

#include <benchmark/benchmark.h>

#include <cstddef>
#include <random>
#include <string>
#include <vector>

#include "bucket_algorithms.h"

using namespace bucket;

static std::vector<std::string> make_ips(size_t n) {
    std::vector<std::string> v;
    v.reserve(n);
    std::mt19937 gen(42);
    size_t pool = n / 10;
    for (size_t i = 0; i < n; ++i) {
        // 前 10% 的 IP 以 90% 概率出现（热点分布）
        size_t r = gen();
        size_t ip_id = (r % 10 == 0) ? (r % pool) : (gen() % (pool / 10));
        v.push_back("ip_" + std::to_string(ip_id));
    }
    return v;
}

static void BM_memory(benchmark::State& state) {
    size_t n = static_cast<size_t>(state.range(0));
    std::vector<std::string> ips = make_ips(n);
    for (auto _ : state) {
        auto best = most_frequent_memory(ips);
        benchmark::DoNotOptimize(best.second);
    }
}

static void BM_bucketed(benchmark::State& state) {
    size_t n = static_cast<size_t>(state.range(0));
    int b = static_cast<int>(state.range(1));
    std::vector<std::string> ips = make_ips(n);
    for (auto _ : state) {
        auto best = most_frequent_bucketed(ips, b);
        benchmark::DoNotOptimize(best.second);
    }
}

constexpr int64_t N1 = 1000000;
constexpr int64_t N2 = 10000000;

BENCHMARK(BM_memory)->Arg(N1)->Arg(N2)->Unit(benchmark::kMillisecond);
BENCHMARK(BM_bucketed)->Args({N1, 4})->Args({N1, 16})->Args({N2, 4})->Args({N2, 16})
    ->Unit(benchmark::kMillisecond);
