// case1_wrapper.cpp
// 研究问题：用 optional + reference_wrapper 包装的安全访问接口，相比裸 vector 直访，
//           额外开销有多大？有效索引与无效索引路径的开销各是多少？
// 变体：raw_read / wrapper_read / wrapper_read_invalid
// 参数：操作次数固定 1e6，数据量 1e6
// 预期：有效索引路径包装层几乎零开销（可内联）；无效索引路径受分支影响。

#include <benchmark/benchmark.h>

#include <cstddef>
#include <vector>

#include "vec_wrapper.h"

using namespace vec_wrapper;

constexpr size_t kDataSize = 1'000'000;
constexpr size_t kOps = 1'000'000;
constexpr size_t kValidIndex = 500'000;

static void BM_raw_read(benchmark::State& state) {
    std::vector<int> data(kDataSize, 42);
    for (auto _ : state) {
        int sum = 0;
        for (size_t i = 0; i < kOps; ++i) {
            sum += data[(kValidIndex + i) % kDataSize];  // 索引随 i 变化防提升
        }
        benchmark::DoNotOptimize(sum);
    }
}

static void BM_wrapper_read(benchmark::State& state) {
    std::vector<int> data(kDataSize, 42);
    VecWrapper vec(data);
    for (auto _ : state) {
        int sum = 0;
        for (size_t i = 0; i < kOps; ++i) {
            auto opt = vec.get((kValidIndex + i) % kDataSize);
            sum += opt.value().get();
        }
        benchmark::DoNotOptimize(sum);
    }
}

static void BM_wrapper_read_invalid(benchmark::State& state) {
    // size/bad 均为运行时 Arg（编译器无法证明越界关系），索引 bad+i 随迭代变化防 hoist
    const size_t size = static_cast<size_t>(state.range(0));
    const size_t bad = static_cast<size_t>(state.range(1));  // > size，恒越界
    std::vector<int> data(size, 42);
    VecWrapper vec(data);
    for (auto _ : state) {
        int sum = 0;
        for (size_t i = 0; i < kOps; ++i) {
            auto opt = vec.get(bad + i);  // 永远走空路径（运行时成立）
            if (opt.has_value()) sum += opt.value().get();
        }
        benchmark::DoNotOptimize(sum);
    }
}

BENCHMARK(BM_raw_read)->Unit(benchmark::kMillisecond);
BENCHMARK(BM_wrapper_read)->Unit(benchmark::kMillisecond);
BENCHMARK(BM_wrapper_read_invalid)->Args({1'000'000, 2'000'000})->Unit(benchmark::kMillisecond);
