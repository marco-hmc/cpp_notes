# 12_trie — 前缀树（Trie）去重 Benchmark 报告

**实验目标：** 量化"前缀树按字符路径存储（免整串哈希计算）" vs "哈希表整串哈希"在字符串去重 workload 上的性能差异，覆盖字符串数 × 串长两个维度（2 变体 × 4 参数档线性对照，基线 = unordered_set）。

**测试框架/依赖：** Google Benchmark 1.6.1（apt libbenchmark-dev），C++17

**测试环境：**

| 项 | 值 |
|----|----|
| CPU | 12th Gen Intel Core i7-1255U，12 X 2611.21 MHz（6 物理核 + 超线程）；L1d 48 KiB×6，L1i 32 KiB×6，L2 1280 KiB×6，L3 12288 KiB×1 |
| 系统 | Linux WSL2（Ubuntu 22.04，内核 6.18.33.1-microsoft-standard-WSL2） |
| 编译器 | g++ 11.4.0，CMAKE_BUILD_TYPE=Release（-O3 -DNDEBUG），C++17 |
| 基准框架 | Google Benchmark 1.6.1，`--benchmark_min_time=0.3s` |

> 说明：本机为 WSL2 虚拟机，CPU 频率受 Windows 调度影响，结论以相对比值（vs 基线）为主；trie 大参数档仅 1~2 次迭代（单次耗时数秒），方差大，反常数据标注 ⚠️ 建议重跑复核。

---

## [toc]

---

## 1. 实验设计概览

| Case | 研究问题 | 对比维度 | 规模/参数 |
|------|---------|---------|-----------|
| Case 1 | 字符串去重：前缀树比 unordered_set 更快还是更慢？串长如何放大差距？ | 2 变体线性对照：{unordered_set, Trie}，基线 = unordered_set | 字符串数 N ∈ {1e5, 1e6}，串长 L ∈ {8, 32}；词表 N/2（50% 重复率） |

工作负载：对 N 条字符串去重（逐条插入并统计"首次出现"数量），每次迭代从零完整重建 Set/Trie 一遍。

**变体说明：**

| 变体 | 实现 |
|------|------|
| `BM_set_dedup`（基线） | `std::unordered_set<std::string>`：整串哈希（FNV-1a 顺序扫描连续内存）一次，桶定位 O(1)，`reserve(N)` 后逐个 `insert` |
| `BM_trie_dedup` | `SimpleTrie`：每节点一张 `unordered_map<char, TrieNode*>`，`insert_once` 逐字符 `find`/`emplace`（每字符一次小哈希表查找 + 指针跳转），新路径 `new TrieNode()` |

数据生成：`mt19937(42)` 固定种子，`id = gen() % (N/2)` 保证 50% 重复率；字符串 = `"str_" + to_string(id)` 后补 `'a'` 至长度 L。数据初始化在计时循环外，结果经 `benchmark::DoNotOptimize` 防死代码消除。

## 2. Case 1 — unordered_set vs 前缀树 字符串去重（N × 串长）

### 2.1 测试设计

代码摘录（`src/trie.h` / `src/case1_dedup.cpp`）：

```cpp
// trie.h：前缀树——按字符路径存储，无整串哈希
struct TrieNode {
    bool end = false;
    std::unordered_map<char, TrieNode*> next;   // 每节点一张小哈希表
};

bool insert_once(const std::string& s) {
    TrieNode* p = root_;
    for (char c : s) {                          // 串长 L → L 次哈希查找 + 指针跳转
        auto it = p->next.find(c);
        if (it == p->next.end()) it = p->next.emplace(c, new TrieNode()).first;
        p = it->second;
    }
    if (p->end) return false;
    p->end = true;                              // 标记首次出现
    return true;
}

// case1_dedup.cpp：基线——整串哈希一次
inline size_t dedup_set_count(const std::vector<std::string>& strs) {
    std::unordered_set<std::string> seen;
    seen.reserve(strs.size());
    for (const auto& s : strs) seen.insert(s);
    return seen.size();
}

BENCHMARK(BM_set_dedup)->Args({100000, 8})->Args({100000, 32})
    ->Args({1000000, 8})->Args({1000000, 32})->Unit(benchmark::kMillisecond);
BENCHMARK(BM_trie_dedup)->Args({100000, 8})->Args({100000, 32})
    ->Args({1000000, 8})->Args({1000000, 32})->Unit(benchmark::kMillisecond);
```

- 研究问题：Trie 声称的"免整串哈希"（按字符路径存储）能否让去重更快？串长 L 放大哪些成本？
- 参数设计：N 跨 10×（1e5→1e6，L3=12MB 边界两侧），L 跨 4×（8→32，SSO 边界 15B 两侧）；词表 N/2 保证 50% 重复、前缀共享充分——对 Trie 最有利的构造。
- 对比口径：speedup = 基线耗时 / 变体耗时（>1 表示更快）。

### 2.2 实测结果与分析

| 变体 | N=1e5, L=8 | N=1e5, L=32 | N=1e6, L=8 | N=1e6, L=32 |
|------|-----------|-------------|------------|-------------|
| **unordered_set（基线 🏆）** | 5.92 ms（1.00×） | 13.6 ms（1.00×） | 178 ms（1.00×） | 201 ms（1.00×） |
| 前缀树 Trie（🚨 全档明显慢于基线） | 22.6 ms（**0.26×**） | 320 ms（**0.04×**） | 429 ms（**0.41×**） | 7524 ms（**0.03×**）⚠️ |

（括号内为 vs unordered_set 基线的 speedup，>1 表示更快；🚨 = 明显慢于基线，⚠️ = 异常/待复核）

**长度与规模放大效应（time 比值）：**

| 放大维度 | unordered_set | 前缀树 Trie |
|----------|---------------|-------------|
| L: 8→32（@N=1e5） | 2.3× | **14.2×** |
| L: 8→32（@N=1e6） | 1.13× | **17.5×** |
| N: 1e5→1e6（@L=8） | 30.1× | 19.0× |
| N: 1e5→1e6（@L=32） | 14.8× | 23.5× |

**关键发现：**

1. **去重场景下前缀树全面劣于 unordered_set（0.03×~0.41×），"免整串哈希"是假象。** 每个字符都要在节点的 `unordered_map<char,TrieNode*>` 里做一次单字符哈希 + 桶探测（`find`），串长 L 就是 **L 次小哈希表查找 + L 次指针跳转**；而 unordered_set 对整串只哈希一次（FNV-1a 顺序扫描连续内存，带宽友好），桶定位后即结束。Trie 只是把"一次整串哈希"换成了"L 次更便宜的单字符哈希"，总成本反而放大。

2. **串长是 Trie 的放大器（14~18×），对 set 几乎无感（1.1~2.3×）。** 串长 8→32：trie 慢 14.2×（1e5）/17.5×（1e6）——深度每 +1 层就是一次新堆节点指针跳转（cache miss 链）与一次单字符哈希；而 set 的哈希是顺序字节扫描，1e6 档 4 倍串长只多 13%——瓶颈在桶与节点分配，不在哈希字节数。**Trie 的代价与串长线性放大，这正是"逐字符寻址"结构的固有劣势。**

3. **堆分配风暴：节点数 ≈ 词表 × (L−4)。** 本数据构造下，不同 id 的数字路径结束后的 `'a'` 填充链互不共享，1e6/32 档节点数约 5e5 × 28 ≈ **1400 万**（量级估算），每次迭代全部 `new TrieNode()` 又全部析构——约 2800 万次 malloc/free 是 7.5s 耗时的重要成分；且 1400 万节点 × ~50B ≈ 700MB 工作集远超 L3（12MB），配合深度 L 的指针跳转，缓存完全失效。

4. **Trie 的相对劣势随 N 增大略有收窄（0.26×→0.41×），但绝对值更糟。** N 1e5→1e6：set 耗时 ×30.1（超 L3 后哈希表桶数组与节点散布，局部性崩坏，10× 数据量 → 30× 耗时，超线性退化）；trie 仅 ×19（逐串成本几乎恒定，增长更线性）。提示：set 在大 N 下的退化来自缓存容量而非算法复杂度。

5. **⚠️ 反常数据待复核：** `BM_trie_dedup/1000000/32` = 7524 ms 仅 1 次迭代，且 CPU 时间 7798 ms > 实测 7524 ms；`Load Average 1.73` 显示存在背景负载。该档数值与趋势方向一致（确实最慢），但绝对量建议重跑复核。

6. **与预期一致。** 源码注释即预期"unordered_set 更快（O(L) 哈希 vs O(L) 逐字符寻址 + 节点指针跳转）"，实测四档参数全部验证。去重只关心整串是否首次出现，用不上 Trie 的共享前缀能力——前缀共享只对前缀查询类负载（自动补全、字典序遍历、最长公共前缀）有价值。

### 2.3 小结论

```
字符串去重：unordered_set 全面胜出（trie 0.03×~0.41×，最慢档慢 37.4×）
  根因：Trie 的"免整串哈希"被 L 次单字符哈希 + L 次指针跳转 + 节点堆分配风暴完全抵消，
       且节点数 ≈ 词表 × 串长，串长越长劣势越悬殊（L 8→32 放大 14~18×）
  结论：去重用哈希表；Trie 的适用场景是前缀查询/自动补全，本实验从反面验证了边界
```

---

## 3. 综合结论

### 3.1 核心发现排名

| # | 发现 | 证据 | 强度 |
|---|------|------|------|
| 1 | 前缀树去重全面慢于 unordered_set，最慢档仅 0.03×（慢 37×） | 四档参数全为 🚨：0.26× / 0.04× / 0.41× / 0.03× | 🟢 强 |
| 2 | 串长是 Trie 的放大器：L 8→32 慢 14~18×；set 仅 1.1~2.3× | 320/22.6=14.2×、7524/429=17.5× vs 13.6/5.92=2.3×、201/178=1.13× | 🟢 强 |
| 3 | set 大 N 超线性退化（10× 数据 → 30× 耗时）：超 L3 后哈希表局部性崩坏 | N 1e5→1e6 @L=8：178/5.92 = 30.1× | 🟡 中 |
| 4 | 1e6/32 档 trie 数据待复核（仅 1 次迭代，CPU 7798 > Time 7524） | raw 数据 Iterations=1，Load Average 1.73 | 🟡 中（待复核） |

### 3.2 最佳实践

- 字符串去重首选 `unordered_set`（整串哈希一次 + 桶定位），不要用 Trie——"省整串哈希"会被 L 次节点哈希 + 指针跳转完全抵消，串长越长越吃亏；
- 用 Trie 前先确认负载真的需要前缀语义（前缀查询 / 自动补全 / 最长公共前缀 / 字典序遍历）；单纯去重用不上共享前缀能力；
- 若确需 Trie：避免每节点 `unordered_map`（每字符一次小表哈希是最大性能坑），改固定字母表数组子表或压缩前缀树（Patricia / radix tree / double-array）以砍掉指针跳转与节点数；
- 大数据量先做容量规划：Trie 节点数 ≈ 词表 × 串长量级，1e6×32 就是千万级 malloc/free，内存与耗时同时爆炸；
- WSL2 下长耗时档（秒级、1 次迭代）测量方差大，结论以相对比值为准，反常数值标注并重跑复核。

---

## 4. 原始数据

### 测试系统信息

```
Run on (12 X 2611.21 MHz CPU s)
CPU Caches:
  L1 Data 48 KiB (x6)
  L1 Instruction 32 KiB (x6)
  L2 Unified 1280 KiB (x6)
  L3 Unified 12288 KiB (x1)
Load Average: 1.73, 1.46, 0.71
```

### 完整 Benchmark 输出

```
2026-08-16T14:08:42+08:00
Running build/benchmark/12_trie_test/trie_benchmark
Run on (12 X 2611.21 MHz CPU s)
CPU Caches:
  L1 Data 48 KiB (x6)
  L1 Instruction 32 KiB (x6)
  L2 Unified 1280 KiB (x6)
  L3 Unified 12288 KiB (x1)
Load Average: 1.73, 1.46, 0.71
-------------------------------------------------------------------
Benchmark                         Time             CPU   Iterations
-------------------------------------------------------------------
BM_set_dedup/100000/8          5.92 ms         6.18 ms           59
BM_set_dedup/100000/32         13.6 ms         14.2 ms           25
BM_set_dedup/1000000/8          178 ms          186 ms            2
BM_set_dedup/1000000/32         201 ms          210 ms            2
BM_trie_dedup/100000/8         22.6 ms         23.1 ms           20
BM_trie_dedup/100000/32         320 ms          320 ms            1
BM_trie_dedup/1000000/8         429 ms          429 ms            1
BM_trie_dedup/1000000/32       7524 ms         7798 ms            1
```

---

*报告基于 `benchmark/12_trie_test/` 实际 benchmark 运行数据生成（WSL2 Ubuntu 22.04 + g++ 11.4，12 逻辑核 i7-1255U）。*
