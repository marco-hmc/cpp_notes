// case2_operator.cpp
// 研究问题：operator!= 的两种实现——虚函数 isEqual + dynamic_cast vs CRTP 编译期分派，
//           运行时类型检查（dynamic_cast）的惩罚有多大？
// 变体：op_virtual（基类引用比较，dynamic_cast）/ op_crtp（具体类型直接比较，零运行时检查）
// 参数：比较次数 N ∈ {1e6, 1e7}
// 预期：op_crtp 与普通比较持平；op_virtual 明显更慢（虚调用 + dynamic_cast 双重开销）。

#include <benchmark/benchmark.h>

#include <memory>
#include <vector>

#include "polymorphism.h"

using namespace poly;

static void BM_op_virtual(benchmark::State& state) {
    size_t n = static_cast<size_t>(state.range(0));
    namespace ROP = RegularOperatorOverloading;
    // 两个同值对象反复比较；基类引用迫使走虚函数 + dynamic_cast
    std::vector<std::unique_ptr<ROP::Base>> a;
    std::vector<std::unique_ptr<ROP::Base>> b;
    a.reserve(n);
    b.reserve(n);
    for (size_t i = 0; i < n; ++i) {
        a.emplace_back(new ROP::Derived(static_cast<int>(i)));
        b.emplace_back(new ROP::Derived(static_cast<int>(i)));
    }
    for (auto _ : state) {
        int count = 0;
        for (size_t i = 0; i < n; ++i) {
            if (*a[i] != *b[i]) ++count;
        }
        benchmark::DoNotOptimize(count);
    }
}

static void BM_op_crtp(benchmark::State& state) {
    size_t n = static_cast<size_t>(state.range(0));
    namespace OCP = OperatorOverloadingByCRTP;
    std::vector<OCP::Derived> a;
    std::vector<OCP::Derived> b;
    a.reserve(n);
    b.reserve(n);
    for (size_t i = 0; i < n; ++i) {
        a.emplace_back(static_cast<int>(i));
        b.emplace_back(static_cast<int>(i));
    }
    for (auto _ : state) {
        int count = 0;
        for (size_t i = 0; i < n; ++i) {
            if (a[i] != b[i]) ++count;
        }
        benchmark::DoNotOptimize(count);
    }
}

constexpr int64_t N1 = 1000000;
constexpr int64_t N2 = 10000000;

BENCHMARK(BM_op_virtual)->Arg(N1)->Arg(N2)->Unit(benchmark::kMillisecond);
BENCHMARK(BM_op_crtp)->Arg(N1)->Arg(N2)->Unit(benchmark::kMillisecond);
