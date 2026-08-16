// case1_intersection.cpp
// 研究问题：求两集合交集（URL 共同出现），Bloom Filter 相比 unordered_set
//           能省多少内存/时间？假阳性率与 bits/元素的关系？
// 变体：set_intersect（精确基线）/ bloom_intersect（bits/elem ∈ {8, 12, 16}）
// 参数：元素数 N ∈ {1e5, 1e6}；字符串为 "url_<i>" 形式（确定性生成，同种子）
// 注意：Bloom 变体在计时循环外报告假阳性数（FP），证明"以假阳性换内存"。

#include <benchmark/benchmark.h>

#include <cstddef>
#include <string>
#include <vector>

#include "bloom_filter.h"

using namespace bloom;

static std::vector<std::string> make_urls(size_t n) {
    std::vector<std::string> v;
    v.reserve(n);
    for (size_t i = 0; i < n; ++i) {
        v.push_back("url_" + std::to_string(i));
    }
    return v;
}

// 集合 A = [0, N)，集合 B = [N/2, 3N/2) → 真实交集 = [N/2, N)，大小 N/2
static void BM_set_intersect(benchmark::State& state) {
    size_t n = static_cast<size_t>(state.range(0));
    std::vector<std::string> a = make_urls(n);
    std::vector<std::string> b = make_urls(n + n / 2);
    for (size_t i = 0; i < n / 2; ++i) {
        b[i] = "url_" + std::to_string(n / 2 + i);  // B 前半段与 A 后半段相同
    }
    for (auto _ : state) {
        size_t inter = intersect_unordered(a, b);
        benchmark::DoNotOptimize(inter);
    }
}

static void BM_bloom_intersect(benchmark::State& state) {
    size_t n = static_cast<size_t>(state.range(0));
    size_t bits_per_elem = static_cast<size_t>(state.range(1));
    std::vector<std::string> a = make_urls(n);
    std::vector<std::string> b = make_urls(n + n / 2);
    for (size_t i = 0; i < n / 2; ++i) {
        b[i] = "url_" + std::to_string(n / 2 + i);
    }
    // 计时循环外统计假阳性（用真实交集验证：B = [N/2, 3N/2)，A = [0, N)，
    // 故 v >= N 的元素在 B 中但不在 A 中 → 被判存在即假阳性）
    {
        BloomFilter fp_bf(n, bits_per_elem);
        for (const auto& s : a) fp_bf.insert(s);
        size_t fp_count = 0;
        for (const auto& s : b) {
            if (fp_bf.may_contain(s)) {
                std::string num = s.substr(4);
                size_t v = static_cast<size_t>(std::stoull(num));
                if (v >= n) ++fp_count;  // 不在 A 中却被判存在 → FP
            }
        }
        state.counters["FP"] = static_cast<double>(fp_count);
        state.counters["bits_elem"] = static_cast<double>(bits_per_elem);
        state.counters["mem_MB"] = static_cast<double>(fp_bf.bit_size()) / 8.0 / 1024.0 / 1024.0;
    }

    for (auto _ : state) {
        // 与基线同口径：构建 + 查询全流程计时（set 基线的构建也在计时内）
        BloomFilter bf(n, bits_per_elem);
        for (const auto& s : a) bf.insert(s);
        size_t inter = 0;
        for (const auto& s : b) {
            if (bf.may_contain(s)) ++inter;  // 含假阳性
        }
        benchmark::DoNotOptimize(inter);
    }
}

constexpr int64_t N1 = 100000;
constexpr int64_t N2 = 1000000;

BENCHMARK(BM_set_intersect)->Arg(N1)->Arg(N2)->Unit(benchmark::kMillisecond);
BENCHMARK(BM_bloom_intersect)->Args({N1, 8})->Args({N1, 12})->Args({N1, 16})
    ->Args({N2, 8})->Args({N2, 12})->Args({N2, 16})->Unit(benchmark::kMillisecond);
