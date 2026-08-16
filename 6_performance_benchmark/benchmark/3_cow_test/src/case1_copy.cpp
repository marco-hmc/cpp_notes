// case1_copy.cpp
// 研究问题：COW（Copy On Write）在"复制多、修改少"场景下能省多少？修改场景的
//           detach 惩罚有多大？
// 2×2 分解：{深拷贝(std::string), COW(CowString)} × {只读, 修改(detach)}，
//           深拷贝+只读 为基线。
// 参数：串长 L ∈ {16B, 1KB, 1MB}，复制次数 1e3（1MB 串复制 1e3 次内存压力可控）
// 预期：只读场景 COW 收益随 L 增大（O(1) vs O(L)）；修改场景 COW ≈ 深拷贝 + 引用计数开销。

#include <benchmark/benchmark.h>

#include <memory>
#include <string>
#include <vector>

#include "cow_string.h"

using namespace cow;

static std::string make_string(size_t len) {
    std::string s(len, 'a');
    s[0] = 'b';  // 内容确定
    s[len / 2] = 'c';
    return s;
}

// ---- 只读场景：复制 N 次后读取首字符 ----
static void BM_deepcopy_read(benchmark::State& state) {
    const size_t len = static_cast<size_t>(state.range(0));
    const int copies = static_cast<int>(state.range(1));
    std::string src = make_string(len);
    for (auto _ : state) {
        std::vector<std::string> v;
        v.reserve(static_cast<size_t>(copies));
        for (int i = 0; i < copies; ++i) v.push_back(src);  // O(L) 深拷贝
        int sum = 0;
        for (auto& s : v) sum += s[0];
        benchmark::DoNotOptimize(sum);
    }
}

static void BM_cow_read(benchmark::State& state) {
    const size_t len = static_cast<size_t>(state.range(0));
    const int copies = static_cast<int>(state.range(1));
    CowString src(make_string(len));
    for (auto _ : state) {
        std::vector<CowString> v;
        v.reserve(static_cast<size_t>(copies));
        for (int i = 0; i < copies; ++i) v.push_back(src);  // O(1) 引用计数
        int sum = 0;
        for (auto& s : v) sum += s.first_char();
        benchmark::DoNotOptimize(sum);
    }
}

// ---- 修改场景：复制 N 次后全部修改（触发 detach） ----
static void BM_deepcopy_modify(benchmark::State& state) {
    const size_t len = static_cast<size_t>(state.range(0));
    const int copies = static_cast<int>(state.range(1));
    std::string src = make_string(len);
    for (auto _ : state) {
        std::vector<std::string> v;
        v.reserve(static_cast<size_t>(copies));
        for (int i = 0; i < copies; ++i) v.push_back(src);
        for (auto& s : v) s[0] = 'z';  // 各自独立修改
        benchmark::DoNotOptimize(v[0][0]);
    }
}

static void BM_cow_modify(benchmark::State& state) {
    const size_t len = static_cast<size_t>(state.range(0));
    const int copies = static_cast<int>(state.range(1));
    CowString src(make_string(len));
    for (auto _ : state) {
        std::vector<CowString> v;
        v.reserve(static_cast<size_t>(copies));
        for (int i = 0; i < copies; ++i) v.push_back(src);
        for (auto& s : v) s.modify_first();  // 共享状态 → detach 深拷贝
        benchmark::DoNotOptimize(v[0].get()[0]);
    }
}

constexpr int kCopies = 1000;

#define REGISTER2(fn)                       \
    BENCHMARK(fn)                           \
        ->Args({16, kCopies})               \
        ->Args({1024, kCopies})             \
        ->Args({1024 * 1024, kCopies})      \
        ->Unit(benchmark::kMillisecond)

REGISTER2(BM_deepcopy_read);
REGISTER2(BM_cow_read);
REGISTER2(BM_deepcopy_modify);
REGISTER2(BM_cow_modify);

#undef REGISTER2
