# 10_topk — Top-K 算法 Benchmark 报告

**实验目标：** 量化 K≪N 时"只维护 K 个候选"的增量方案（O(N log K)）相对全排序（O(N log N)）的收益——Case 1 数值 Top-K 五变体对照（N=1e7，K ∈ {10, 1000}），Case 2 词频 Top-K 两变体对照（词数 1e6/1e7，K=100）。

**测试框架/依赖：** Google Benchmark 1.6.1（apt libbenchmark-dev），C++17

**测试环境：**

| 项 | 值 |
|----|----|
| CPU | 12th Gen Intel Core i7-1255U，12 X 2611.21 MHz（6 物理核 + 超线程）；L1d 48 KiB×6，L1i 32 KiB×6，L2 1280 KiB×6，L3 12288 KiB×1 |
| 系统 | Linux WSL2（Ubuntu 22.04，内核 6.18.33.1-microsoft-standard-WSL2） |
| 编译器 | g++ 11.4.0，CMAKE_BUILD_TYPE=Release（-O3 -DNDEBUG），C++17 |
| 基准框架 | Google Benchmark 1.6.1，`--benchmark_min_time=0.3s` |

> 说明：本机为 WSL2 虚拟机，CPU 频率受 Windows 调度影响（本次运行 Load Average 2.18），结论以相对比值（vs 基线）为主；`BM_full_sort` 仅 1 次迭代、`BM_nth_element` 仅 5 次迭代，样本量小，标注 ⚠️ 的数字建议重跑复核。

---

## [toc]

---

## 1. 实验设计概览

| Case | 研究问题 | 对比维度 | 规模/参数 |
|------|---------|---------|-----------|
| Case 1 | 数值 Top-K：全排序 vs 增量方案（partial_sort / nth_element / 局部淘汰 / 小根堆）差多少？增量方案之间谁最快？ | 5 变体线性对照，基线 = std::sort | N = 1e7（40 MB int）固定，K ∈ {10, 1000} |
| Case 2 | 词频 Top-K：统计后全排序 vs 统计后小根堆差多少？ | 2 变体对照，基线 = unordered_map + sort | 词数 N ∈ {1e6, 1e7}（词表 ~N/10），K = 100 |

方案集实现在 `src/topk.h`（局部淘汰 / 最小堆与词频小根堆等），benchmark 将数据量从演示的 1e6 提升到 1e7，并补充 STL 的 `sort` / `partial_sort` / `nth_element` 作对照（`nth_element` 即 STL 版的快速选择，故未再单列手写 quickselect）。

Case 1 为 40 MB 随机 int 数组上的选择负载（CPU-bound，数据超 L3）；Case 2 计时只覆盖"统计完成后选出 Top-K"阶段（哈希表构建在计时循环外）。

**变体说明（Case 1）：**

| 变体 | 实现 |
|------|------|
| `BM_full_sort`（基线） | 复制 → `std::sort` 降序 → 截取前 K（O(N log N)） |
| `BM_partial_sort` | 复制 → `std::partial_sort`（堆式部分排序，O(N log K)） |
| `BM_nth_element` | 复制 → `std::nth_element`（STL 快速选择，平均 O(N)，前 K 无序） |
| `BM_local_elimination` | 维护 K 个有序候选，扫描淘汰 + 插入移位（演示程序方案 1，最坏 O(NK)） |
| `BM_min_heap` | 小根堆单遍（演示程序方案 3，O(N log K)） |

**变体说明（Case 2）：**

| 变体 | 实现 |
|------|------|
| `BM_freq_sort`（基线） | 统计完成后全量复制 `(词, 频次)` 对到 vector，按频次 `std::sort`，截取前 100（O(M log M)，M = 词表大小） |
| `BM_freq_heap` | 统计完成后小根堆单遍选出前 100，堆顶为当前最小频次（O(M log K)） |

## 2. Case 1 — 数值 Top-K（N=1e7，K ∈ {10, 1000}）

### 2.1 测试设计

**研究问题：** 1e7 个 int 中取前 K 大（K≪N），全排序 O(N log N) 与"只维护 K 个候选"的增量方案差多少？增量方案内部（堆 vs 有序数组 vs 快速选择 vs 工程化 partial_sort）谁更快、为什么？

代码摘录（`src/topk.h` / `src/case1_top_value.cpp`）：

```cpp
constexpr size_t kN = 10'000'000;

static std::vector<int> make_data() {           // 计时循环外生成，固定种子
    std::vector<int> v(kN);
    std::mt19937 gen(42);
    for (size_t i = 0; i < kN; ++i) v[i] = static_cast<int>(gen());
    return v;
}

#define DEF_BM(name, impl)                                                       \
    static void name(benchmark::State& state) {                                  \
        int k = static_cast<int>(state.range(0));                                \
        std::vector<int> data = make_data();                                     \
        for (auto _ : state) {                                                   \
            std::vector<int> top = impl(data, k);                                \
            benchmark::DoNotOptimize(top[0]);       // 防死代码消除               \
        }                                                                        \
    }

// 局部淘汰法（演示程序方案 1）：维护 K 个有序候选
inline std::vector<int> by_local_elimination(const std::vector<int>& a, int k) {
    ...
    std::vector<int> l(a.begin(), a.begin() + k);
    std::sort(l.begin(), l.end());              // 升序，l[0] 为最小
    for (size_t i = static_cast<size_t>(k); i < a.size(); ++i) {
        int x = a[i];
        if (x > l[0]) { l[0] = x;
            while (j + 1 < k && l[j] > l[j + 1]) { std::swap(l[j], l[j + 1]); ++j; }
        }
    }
    std::sort(l.begin(), l.end(), std::greater<>());
    return l;
}

// 最小堆单遍扫描（演示程序方案 3）
inline std::vector<int> by_min_heap(const std::vector<int>& a, int k) {
    std::priority_queue<int, std::vector<int>, std::greater<>> pq;
    for (int x : a) {
        if (static_cast<int>(pq.size()) < k) { pq.push(x); }
        else if (x > pq.top()) { pq.pop(); pq.push(x); }
    }
    ...
}
```

- 数据生成（40 MB）与 K 取值均来自 `state.range(0)`，每次迭代 `DoNotOptimize(top[0])` 防死代码消除；
- 随机数据下第 i 个元素触发候选替换的概率 ≈ K/i（阈值随扫描升高），全程期望替换次数 ≈ K·ln(N/K)：K=10 约 138 次、K=1000 约 9210 次，相对 N=1e7 微乎其微——这是分析"堆操作不是瓶颈"的关键。

### 2.2 实测结果与分析

| 变体 | K=10 | K=1000 |
|------|------|--------|
| **full_sort（基线）** | 879 ms | 840 ms |
| partial_sort | 21.9 ms（**40.1×**） | 23.5 ms（**35.7×**） |
| nth_element | 104 ms（8.5× ⚠️） | 87.1 ms（9.6× ⚠️） |
| local_elimination | 4.40 ms（**199.8×** 🏆） | 7.38 ms（**113.8×** 🏆） |
| min_heap | 7.72 ms（**113.9×**） | 7.60 ms（**110.5×**） |

（括号内为 vs full_sort 基线的 speedup，>1 表示更快；⚠️ = 与理论预期相反，建议重跑复核）

**复杂度对照（K≪N，随机数据）：**

| 变体 | 理论复杂度 | K=10 实测 | K=1000 实测 |
|------|-----------|-----------|-------------|
| full_sort | O(N log N) | 879 ms | 840 ms |
| partial_sort | O(N log K)，平均 ≈ O(N) | 21.9 ms | 23.5 ms |
| nth_element | 平均 O(N)（⚠️ 实测反被 partial_sort 甩开） | 104 ms | 87.1 ms |
| local_elimination | 平均 ≈ O(N)，最坏 O(NK) | 4.40 ms | 7.38 ms |
| min_heap | O(N log K)，平均 ≈ O(N) | 7.72 ms | 7.60 ms |

**关键发现：**

1. **"只维护 K 个候选"把 Top-K 从 ~850 ms 压到 ~5 ms 量级。** 增量方案全面碾压全排序：K=10 时 local_elimination 4.40 ms（199.8×）、min_heap 7.72 ms（113.9×）、partial_sort 21.9 ms（40.1×）；K=1000 时分别为 7.38 ms（113.8×）、7.60 ms（110.5×）、23.5 ms（35.7×）。纯渐进对比只有 log₂N/log₂K ≈ 7× / 2.3×，实测 40~200× 远超——全排序对 40 MB（超 L3 12 MB）数组做 ~1.2e8 次随机读写的移动（基本每次 cache miss），而增量方案主体是一次顺序扫描 + L1 内的小结构操作，常数项把渐进差距放大了约一个数量级。

2. **堆方案耗时对 K 不敏感：K=10 与 K=1000 仅差 1.6%（7.72 vs 7.60 ms）。** 随机数据下期望替换次数 K·ln(N/K)（138 vs 9210 次）相对 N=1e7 的扫描微乎其微，瓶颈是顺序扫描本身而非堆操作——"O(N log K) 上界"在随机数据上平均兑现为 O(N)。这也解释了为什么把 K 从 10 提到 1000 几乎不花钱。

3. **nth_element 意外慢于 partial_sort（⚠️ 建议重跑复核）。** 教科书 O(N) 平均的快速选择实测 104 / 87.1 ms，反被 O(N log K) 的 partial_sort（21.9 / 23.5 ms）甩开 3.7~4.7×；且 K=10 反而比 K=1000 慢 19%（104 vs 87.1 ms），与"K 越小工作量越小"的直觉相反。疑因：随机 pivot 比较约 50% 分支误预测（1e7 次比较 → 数百万次误预测），加上多轮分区对 40 MB 数组的随机读写反复超 L3；而 partial_sort 的阈值比较分支预测接近完美（替换概率仅 0.09%）。两者迭代数都少（5 次 vs 17~19 次），建议重跑确认。

4. **局部淘汰法小 K 最快、堆最稳。** K=10 时 local_elimination 比 min_heap 快 1.75×（4.40 vs 7.72 ms）——有序数组 + 插入移位的常数低于堆的 sift 链；K=1000 时几乎持平（7.38 vs 7.60 ms，差 3% 在噪声内）。但局部淘汰法最坏 O(NK)：升序输入下每次替换都要移位 O(K) 次；小根堆最坏 O(N log K) 有界。这正是把堆标为"推荐方案"的工程理由，且堆天然支持流式 / 分布式逐桶合并（case2 与 `topk_from_map_bucketed` 的 bucket 模式即此思想）。

### 2.3 小结论

```
数值 Top-K（N=1e7，K ∈ {10,1000}）：
  "只维护 K 个候选"把全排序 879 ms 压到 4.4~7.7 ms（最快 199.8×）
  增量方案耗时不随 K 增长（顺序扫描主导，替换期望仅 K·ln(N/K) 次）
  局部淘汰法 K=10 最快，小根堆最稳（最坏复杂度有界）；nth_element 反输 partial_sort，待复核
```

---

## 3. Case 2 — 词频 Top-K（词数 1e6 / 1e7，K=100）

### 3.1 测试设计

**研究问题：** 词频统计完成后，全排序（O(M log M)）与小根堆（O(M log K)）选 Top-100 差多少？词表 M≈N/10 从 1e5 涨到 1e6（跨 L3 边界）时收益如何变化？

代码摘录（`src/topk.h` / `src/case2_top_frequency.cpp`）：

```cpp
constexpr int64_t kK = 100;

static std::unordered_map<std::string, int> make_freq_map(size_t n) {
    std::unordered_map<std::string, int> mp;
    mp.reserve(n / 10);
    std::mt19937 gen(42);
    for (size_t i = 0; i < n; ++i) {
        // 词表大小约 n/10，保证每个词平均出现 ~10 次
        std::string word = "word_" + std::to_string(gen() % (n / 10));
        ++mp[word];
    }
    return mp;
}

inline std::vector<std::pair<std::string, int>> freq_by_sort(   // 基线：全排序
    const std::unordered_map<std::string, int>& mp, size_t k) {
    std::vector<std::pair<std::string, int>> v(mp.begin(), mp.end());
    std::sort(v.begin(), v.end(),
              [](const auto& a, const auto& b) { return a.second > b.second; });
    v.resize(k);
    return v;
}

inline std::vector<std::pair<std::string, int>> topk_from_map(  // 小根堆单遍
    const std::unordered_map<std::string, int>& mp, size_t k) {
    auto cmp = [](const std::pair<int, std::string>& a,
                  const std::pair<int, std::string>& b) {
        return a.first > b.first;          // 小根堆：频次小的在堆顶
    };
    std::priority_queue<std::pair<int, std::string>,
                        std::vector<std::pair<int, std::string>>, decltype(cmp)> pq(cmp);
    for (const auto& kv : mp) {
        int cnt = kv.second;
        if (pq.size() < k) { pq.emplace(cnt, kv.first); }
        else if (cnt > pq.top().first) { pq.pop(); pq.emplace(cnt, kv.first); }
    }
    ...
}

static void BM_freq_sort(benchmark::State& state) {
    size_t n = static_cast<size_t>(state.range(0));
    auto mp = make_freq_map(n);            // 统计在计时循环外，只测"选 Top-K"
    for (auto _ : state) {
        auto top = freq_by_sort(mp, kK);
        benchmark::DoNotOptimize(top[0].second);
    }
}
```

- 哈希表构建（词频统计）在计时循环外，计时只覆盖"选出 Top-K"一步——收益全部来自"选"的复杂度差（O(M log M) vs O(M log K)）；
- 词表 M ≈ N/10：N=1e6 → 1e5 词（哈希表约 5 MB，L3 内）；N=1e7 → 1e6 词（约 50 MB，超 L3）。

### 3.2 实测结果与分析

| 变体 | 词数 N=1e6（词表 ~1e5） | 词数 N=1e7（词表 ~1e6） |
|------|--------------------------|--------------------------|
| **freq_sort（基线）** | 13.7 ms | 202 ms |
| freq_heap | 1.16 ms（**11.8×** 🏆） | 48.8 ms（**4.14×** 🏆） |

（括号内为 vs freq_sort 基线的 speedup，>1 表示更快）

**关键发现：**

1. **"统计 + 小根堆"全面胜出：11.8×（词表 1e5）/ 4.1×（词表 1e6）。** 渐进上 M log M vs M log K：M=1e6 时 log₂M≈20 vs log₂100≈7，对数差仅 ~2.9×，实测 4.1~11.8×——堆方案避免了把 1e6 个 `(string,int)` 对整体排序：省掉 ~30 MB 的 string 拷贝和排序时对 40+ MB 数据的随机访问比较，常数项再次放大了理论差距。

2. **词表超 L3 后，遍历哈希表成为共同瓶颈，加速比被压缩。** freq_heap 从 1.16 ms 涨到 48.8 ms——10 倍词数、42 倍耗时（超线性），正是词表从 ~5 MB（L3 内）跨到 ~50 MB（DRAM）的分水岭；freq_sort 同样涨了 14.7×。这是两种方案都要付的"过路费"，不是堆方案的退化：收益仍在（4.1×），但完整差距只在数据能留在缓存里时才兑现（WSL2 频率波动下该比值建议重跑复核确认）。

3. **增量方案在"统计完的哈希表"上依然有效，且与演示程序的分布式设计一脉相承。** `top100_words.cpp` 的 bucket 模式（每桶局部小根堆选 Top-100 → 全局小根堆归并）正是把这里的单机小根堆横向扩展；本实验证明单机阶段堆方案的常数也占优，桶内桶间两级堆的收益可叠加。

### 3.3 小结论

```
词频 Top-K（K=100，词表 M≈N/10）：
  "统计 + 小根堆"全面胜出：11.8×（M=1e5）/ 4.1×（M=1e6）
  M 超 L3 后哈希表遍历成共同瓶颈，加速比压缩但仍显著；收益全部来自"选"这一步
```

---

## 4. 综合结论

### 4.1 核心发现排名

| # | 发现 | 证据 | 强度 |
|---|------|------|------|
| 1 | K≪N 时"只维护 K 个候选"完胜全排序：最快 199.8×（K=10）/ 113.8×（K=1000），全排序 879 / 840 ms 被压到 4.40 / 7.38 ms | 五变体三方案一致（local_elimination / min_heap / partial_sort 全部 >35×） | 🟢 强 |
| 2 | 堆方案耗时对 K 不敏感（Δ1.6%）：随机数据期望替换仅 K·ln(N/K) ≪ N，瓶颈是顺序扫描 | 7.72 vs 7.60 ms（K=10 vs 1000）；词频堆同理（K=100 固定） | 🟢 强 |
| 3 | nth_element 反被 partial_sort 甩开 3.7~4.7×，且 K=10 比 K=1000 慢 19%——与教科书 O(N) < O(N log K) 相反 | 104 / 87.1 ms vs 21.9 / 23.5 ms（各 5 次迭代） | 🟡 中（⚠️ 待复核） |
| 4 | 词频 Top-K 堆方案 11.8×（词表 1e5）→ 4.1×（词表 1e6）；词表超 L3（~50 MB）后哈希表遍历成共同瓶颈，freq_heap 10 倍词数耗时涨 42×（超线性） | 13.7→1.16 ms；202→48.8 ms | 🟡 中 |
| 5 | 局部淘汰法小 K 下比堆快 1.75×，但最坏退化 O(NK)（升序输入每次替换移位 O(K)）；堆最坏 O(N log K) 有界 | K=10：4.40 vs 7.72 ms；K=1000 持平（7.38 vs 7.60） | 🟡 中 |

### 4.2 最佳实践

1. K≪N 的 Top-K 问题禁用全排序；默认选"小根堆单遍"（O(N log K) 有界、可流式 / 分布式归并），K 极小（≲100）且输入为随机数据时可换"局部淘汰法"再快 1.7×；
2. 不要被"堆操作"吓住：随机数据下触发堆更新的概率 ≈ K/i，期望总更新 ≈ K·ln(N/K)，堆方案的时间主要花在一次顺序扫描上——K 从 10 到 1000 几乎零成本；
3. 大数组随机数据的快速选择（`nth_element`）未必赢过 `partial_sort`：分支误预测 + 超 L3 的多轮分区会把 O(N) 平均的常数推高数倍，实现选型以本机实测为准；
4. 词频 Top-K："统计（unordered_map）+ 小根堆选 Top-K"；数据超缓存后收益被内存带宽压缩，但选词阶段从 O(M log M) 降到 O(M log K) 依然值得，且天然适配分桶 → 局部堆 → 全局堆的分布式流程；
5. 输出 Top-K 结果时只需对 K 个候选排序（O(K log K)），不影响渐进复杂度——所有变体都只在最后 `sort` K 个元素。

---

## 5. 原始数据 (Raw Data)

完整 benchmark 输出如下（Google Benchmark 原生格式）：

### 测试系统信息

```
Run on (12 X 2611.21 MHz CPU s)
CPU Caches:
  L1 Data 48 KiB (x6)
  L1 Instruction 32 KiB (x6)
  L2 Unified 1280 KiB (x6)
  L3 Unified 12288 KiB (x1)
Load Average: 2.18, 1.50, 0.69
```

### 完整 Benchmark 输出

```
2026-08-16T14:08:07+08:00
Running build/benchmark/10_topk_test/topk_benchmark
Run on (12 X 2611.21 MHz CPU s)
CPU Caches:
  L1 Data 48 KiB (x6)
  L1 Instruction 32 KiB (x6)
  L2 Unified 1280 KiB (x6)
  L3 Unified 12288 KiB (x1)
Load Average: 2.18, 1.50, 0.69
--------------------------------------------------------------------
Benchmark                          Time             CPU   Iterations
--------------------------------------------------------------------
BM_full_sort/10                  879 ms          914 ms            1
BM_full_sort/1000                840 ms          874 ms            1
BM_partial_sort/10              21.9 ms         22.7 ms           17
BM_partial_sort/1000            23.5 ms         24.4 ms           19
BM_nth_element/10                104 ms          105 ms            5
BM_nth_element/1000             87.1 ms         87.1 ms            5
BM_local_elimination/10         4.40 ms         4.40 ms           87
BM_local_elimination/1000       7.38 ms         7.38 ms           62
BM_min_heap/10                  7.72 ms         8.22 ms           56
BM_min_heap/1000                7.60 ms         8.29 ms           49
BM_freq_sort/1000000            13.7 ms         14.9 ms           31
BM_freq_sort/10000000            202 ms          221 ms            2
BM_freq_heap/1000000            1.16 ms         1.27 ms          341
BM_freq_heap/10000000           48.8 ms         50.1 ms            8
```

---

*报告基于 `benchmark/10_topk_test/` 实际 benchmark 运行数据生成（WSL2 Ubuntu 22.04 + g++ 11.4，12 逻辑核 i7-1255U）。*
