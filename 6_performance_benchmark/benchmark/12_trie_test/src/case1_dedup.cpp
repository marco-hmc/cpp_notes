// case1_dedup.cpp
// 研究问题：字符串去重，前缀树相比 unordered_set 更快还是更慢？串长的影响？
// 变体：set_dedup（unordered_set 基线）/ trie_dedup（前缀树）
// 参数：字符串数 N ∈ {1e5, 1e6}，串长 ∈ {8, 32}；词表大小 N/2（50% 重复）
// 预期：unordered_set 更快（O(L) 哈希 vs O(L) 逐字符寻址 + 节点指针跳转）；
//       Trie 的适用场景是前缀查询/自动补全，而非去重——用数据验证这一点。

#include <benchmark/benchmark.h>

#include <cstddef>
#include <random>
#include <string>
#include <vector>

#include "trie.h"

using namespace trie;

static std::vector<std::string> make_strings(size_t n, size_t len) {
    std::vector<std::string> v;
    v.reserve(n);
    std::mt19937 gen(42);
    size_t pool = n / 2;  // 词表大小：50% 重复率
    for (size_t i = 0; i < n; ++i) {
        size_t id = gen() % pool;
        std::string s = "str_" + std::to_string(id);
        while (s.size() < len) s += 'a';
        v.push_back(s);
    }
    return v;
}

static void BM_set_dedup(benchmark::State& state) {
    size_t n = static_cast<size_t>(state.range(0));
    size_t len = static_cast<size_t>(state.range(1));
    std::vector<std::string> strs = make_strings(n, len);
    for (auto _ : state) {
        size_t c = dedup_set_count(strs);
        benchmark::DoNotOptimize(c);
    }
}

static void BM_trie_dedup(benchmark::State& state) {
    size_t n = static_cast<size_t>(state.range(0));
    size_t len = static_cast<size_t>(state.range(1));
    std::vector<std::string> strs = make_strings(n, len);
    for (auto _ : state) {
        size_t c = dedup_trie_count(strs);
        benchmark::DoNotOptimize(c);
    }
}

constexpr int64_t N1 = 100000;
constexpr int64_t N2 = 1000000;

BENCHMARK(BM_set_dedup)->Args({N1, 8})->Args({N1, 32})->Args({N2, 8})->Args({N2, 32})
    ->Unit(benchmark::kMillisecond);
BENCHMARK(BM_trie_dedup)->Args({N1, 8})->Args({N1, 32})->Args({N2, 8})->Args({N2, 32})
    ->Unit(benchmark::kMillisecond);
