// case1_construct.cpp
// 研究问题：手写 SSO 与 std::string 在短串/长串下的构造与拷贝开销对比。
// 2×2 分解：{手写 SSOString, std::string} × {短串 5B, 长串 100B}，另加 15B 边界串。
// 参数：串长 ∈ {5, 15, 100}，操作次数 1e5
// 预期：短串两者接近（std::string 也内置 SSO）；长串手写版略优或持平
//       （std::string 的实现已高度优化，教学点在于"SSO 如何消除堆分配"）。

#include <benchmark/benchmark.h>

#include <cstddef>
#include <string>
#include <vector>

#include "sso_string.h"

using namespace sso;

constexpr int kOps = 100000;

static std::string make_src(size_t len) {
    std::string s(len, 'a');
    s[0] = 'b';
    return s;
}

static void BM_sso_construct(benchmark::State& state) {
    size_t len = static_cast<size_t>(state.range(0));
    std::string src = make_src(len);
    for (auto _ : state) {
        std::vector<SSOString> v;
        v.reserve(kOps);
        for (int i = 0; i < kOps; ++i) v.emplace_back(src.c_str());  // 构造
        benchmark::DoNotOptimize(v[0].c_str());
    }
}

static void BM_sso_copy(benchmark::State& state) {
    size_t len = static_cast<size_t>(state.range(0));
    SSOString src(make_src(len).c_str());
    for (auto _ : state) {
        std::vector<SSOString> v;
        v.reserve(kOps);
        for (int i = 0; i < kOps; ++i) v.push_back(src);  // 拷贝
        benchmark::DoNotOptimize(v[0].c_str());
    }
}

static void BM_std_string_construct(benchmark::State& state) {
    size_t len = static_cast<size_t>(state.range(0));
    std::string src = make_src(len);
    for (auto _ : state) {
        std::vector<std::string> v;
        v.reserve(kOps);
        for (int i = 0; i < kOps; ++i) v.emplace_back(src);  // 构造
        benchmark::DoNotOptimize(v[0].c_str());
    }
}

static void BM_std_string_copy(benchmark::State& state) {
    size_t len = static_cast<size_t>(state.range(0));
    std::string src = make_src(len);
    for (auto _ : state) {
        std::vector<std::string> v;
        v.reserve(kOps);
        for (int i = 0; i < kOps; ++i) v.push_back(src);  // 拷贝
        benchmark::DoNotOptimize(v[0].c_str());
    }
}

#define REGISTER(fn)                        \
    BENCHMARK(fn)                           \
        ->Arg(5)                            \
        ->Arg(15)                           \
        ->Arg(100)                          \
        ->Unit(benchmark::kMillisecond)

REGISTER(BM_sso_construct);
REGISTER(BM_sso_copy);
REGISTER(BM_std_string_construct);
REGISTER(BM_std_string_copy);

#undef REGISTER
