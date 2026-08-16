// case1_layout.cpp
// 研究问题：数据布局（AoS vs SoA）与并行化（串行 vs 多线程）各自的贡献与叠加效果。
// 2×2 分解：{AoS, SoA} × {串行, MT}，AoS+串行 为基线。
// 参数：粒子数 N ∈ {2^18, 2^20, 2^22}（AoS 约 6MB / 24MB / 96MB，跨越 L3=12MB 边界）。
// 预期：SoA 在 N 超过 L3 容量后优势扩大；MT 收益受 N 影响；叠加 < 单点收益乘积。

#include <benchmark/benchmark.h>

#include <thread>

#include "particles.h"

using namespace aos_soa;

static void BM_aos_st(benchmark::State& state) {
    size_t n = static_cast<size_t>(state.range(0));
    std::vector<Particle> p;
    init_aos(p, n);  // 初始化在计时循环外
    for (auto _ : state) {
        update_aos_st(p);
        benchmark::DoNotOptimize(p.data());
    }
}

static void BM_aos_mt(benchmark::State& state) {
    size_t n = static_cast<size_t>(state.range(0));
    int nthreads = static_cast<int>(std::thread::hardware_concurrency());
    std::vector<Particle> p;
    init_aos(p, n);
    for (auto _ : state) {
        update_aos_mt(p, nthreads);
        benchmark::DoNotOptimize(p.data());
    }
}

static void BM_soa_st(benchmark::State& state) {
    size_t n = static_cast<size_t>(state.range(0));
    Particles p;
    init_soa(p, n);
    for (auto _ : state) {
        update_soa_st(p, n);
        benchmark::DoNotOptimize(p.x.data());
    }
}

static void BM_soa_mt(benchmark::State& state) {
    size_t n = static_cast<size_t>(state.range(0));
    int nthreads = static_cast<int>(std::thread::hardware_concurrency());
    Particles p;
    init_soa(p, n);
    for (auto _ : state) {
        update_soa_mt(p, n, nthreads);
        benchmark::DoNotOptimize(p.x.data());
    }
}

constexpr int64_t N1 = 1 << 18;
constexpr int64_t N2 = 1 << 20;
constexpr int64_t N3 = 1 << 22;

BENCHMARK(BM_aos_st)->Arg(N1)->Arg(N2)->Arg(N3)->Unit(benchmark::kMillisecond);
BENCHMARK(BM_aos_mt)->Arg(N1)->Arg(N2)->Arg(N3)->Unit(benchmark::kMillisecond);
BENCHMARK(BM_soa_st)->Arg(N1)->Arg(N2)->Arg(N3)->Unit(benchmark::kMillisecond);
BENCHMARK(BM_soa_mt)->Arg(N1)->Arg(N2)->Arg(N3)->Unit(benchmark::kMillisecond);
