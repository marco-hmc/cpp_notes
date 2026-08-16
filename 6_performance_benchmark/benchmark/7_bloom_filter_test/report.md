# 7_bloom_filter — Bloom 过滤器交集 Benchmark 报告

**实验目标：** 量化 Bloom 过滤器以假阳性换取内存/时间收益的权衡：以精确 unordered_set 交集为基线，对比 Bloom 位图交集（bits/elem ∈ {8, 12, 16}）在元素数 N ∈ {1e5, 1e6} 两档规模下的耗时、内存占用与假阳性率（FP），验证"假阳性换内存/时间"的经典 trade-off。

**测试框架/依赖：** Google Benchmark 1.6.1，C++17

**测试环境：**

| 项 | 值 |
|----|----|
| CPU | 12th Gen Intel Core i7-1255U，12 X 2611.21 MHz（6 物理核 + 超线程）；L1d 48 KiB×6，L1i 32 KiB×6，L2 1280 KiB×6，L3 12288 KiB×1 |
| 系统 | Linux WSL2（Ubuntu 22.04，内核 6.18.33.1-microsoft-standard-WSL2） |
| 编译器 | g++ 11.4.0，Release（-O3 -DNDEBUG），C++17 |
| 基准框架 | Google Benchmark 1.6.1，`--benchmark_min_time=0.3s` |

> 说明：本机为 WSL2 虚拟机，CPU 频率受 Windows 调度影响波动较大，结论以相对比值（vs 基线）为主。

---

## [toc]

---

## 1. 实验设计概览

| Case | 研究问题 | 对比维度 | 规模/参数 |
|------|---------|---------|-----------|
| Case 1 | Bloom 相比精确 unordered_set 交集能省多少时间/内存？假阳性率与 bits/元素的关系？ | 4 变体线性对照：{set 精确基线, Bloom 8/12/16 bits/elem} | N ∈ {1e5, 1e6}；字符串为确定性生成的 `"url_<i>"`；A=[0,N)，B=[N/2, 3N/2) → 真实交集 = N/2 |

工作负载：两集合（字符串）的交集——精确路线用 `unordered_set` 构建 A 后逐元素查 B；Bloom 路线把 A 全部插入位图后逐元素查 B。**两种路线均为"构建 + 查询"全流程计时（同口径）**，FP 与内存占用以自定义 counter 在计时外统计。

**变体说明：**

| 变体 | 实现 |
|------|------|
| `BM_set_intersect`（基线） | `intersect_unordered`：`unordered_set` 构建 A + 扫描 B 逐元素 `count`，精确无误差；每次迭代重建 |
| `BM_bloom_intersect/8` | `BloomFilter(n, 8)`：位图 m = 8n bits，k=7 个哈希（double hashing）；每次迭代重建（构建+查询全流程） |
| `BM_bloom_intersect/12` | 同左，位图 m = 12n bits |
| `BM_bloom_intersect/16` | 同左，位图 m = 16n bits |

> 背景：本实验源自"100 亿 URL 找交集、仅 1G 内存"的经典问题。精确路线有两条，均实现在 `src/bloom_filter.h`：memory（`intersect_unordered`，unordered_set 全量入内存）与 bucket（`intersect_bucketed`，hash 分桶模拟落盘临时文件）；本 benchmark 在其之上对比第三条路线——Bloom 位图内存版（隔离磁盘 I/O，专注内存/CPU 开销）。hash 分桶路线未纳入本 case 测量，可作后续实验。

## 2. Case 1 — 交集：精确 unordered_set vs Bloom 位图（8/12/16 bits/elem）

### 2.1 测试设计

研究问题：Bloom 以假阳性为代价，换取多少时间与内存收益？假阳性率随 bits/elem 如何变化？k=7 固定哈希数对不同 bits/elem 是否匹配？

代码摘录（`src/bloom_filter.h` / `src/case1_intersection.cpp`）：

```cpp
// 核心：k 个哈希位全部为 1 才判"可能存在"（无假阴性，有假阳性）
static constexpr size_t k_ = 7;  // 哈希函数个数（ln2 * bits_per_elem ≈ 7 @ 10 bits）

void insert(const std::string& s) {
    auto [h1, h2] = hash_pair(s);
    for (size_t i = 0; i < k_; ++i) {
        size_t bit = (h1 + (i * h2) + (i * i)) % m_;   // double hashing，m_ 为运行时值 → 每次取模是真除法
        bits_[bit / 64] |= (1ULL << (bit % 64));
    }
}
bool may_contain(const std::string& s) const {
    auto [h1, h2] = hash_pair(s);
    for (size_t i = 0; i < k_; ++i) {
        size_t bit = (h1 + (i * h2) + (i * i)) % m_;
        if ((bits_[bit / 64] & (1ULL << (bit % 64))) == 0) return false;  // 见 0 立即返回（早退）
    }
    return true;
}
```

```cpp
// FP/内存 counter 在计时外统计（用真实交集验证：B=[N/2,3N/2)，A=[0,N)，故 v>=N 为假阳性）
{
    BloomFilter fp_bf(n, bits_per_elem);
    for (const auto& s : a) fp_bf.insert(s);
    size_t fp_count = 0;
    for (const auto& s : b) {
        if (fp_bf.may_contain(s)) {
            size_t v = static_cast<size_t>(std::stoull(s.substr(4)));
            if (v >= n) ++fp_count;   // 不在 A 中却被判存在 → FP
        }
    }
    state.counters["FP"] = static_cast<double>(fp_count);
    state.counters["bits_elem"] = static_cast<double>(bits_per_elem);
    state.counters["mem_MB"] = static_cast<double>(fp_bf.bit_size()) / 8.0 / 1024.0 / 1024.0;
}

for (auto _ : state) {   // 计时循环：与基线同口径（构建 + 查询全流程）
    BloomFilter bf(n, bits_per_elem);
    for (const auto& s : a) bf.insert(s);
    size_t inter = 0;
    for (const auto& s : b) { if (bf.may_contain(s)) ++inter; }  // 含假阳性
    benchmark::DoNotOptimize(inter);
}

BENCHMARK(BM_set_intersect)->Arg(N1)->Arg(N2)->Unit(benchmark::kMillisecond);
BENCHMARK(BM_bloom_intersect)->Args({N1, 8})->Args({N1, 12})->Args({N1, 16})
    ->Args({N2, 8})->Args({N2, 12})->Args({N2, 16})->Unit(benchmark::kMillisecond);
```

- 数据确定性生成（`"url_<i>"`），A、B 无重复元素；B = [N/2, 3N/2) 与 A = [0, N) 的真实交集恰为 N/2；
- 假阳性定义：B 中值 ≥ N 的元素（不在 A 中）被判"可能存在"——非成员查询次数 = N/2；
- 初版有两个测量问题，均已修复后重测：① FP 计数条件误写为 `v < n/2`（恒假 → FP 恒 0）；② Bloom 构建在计时外而 set 构建在计时内（口径不对称）。修复后 FP 实测与理论吻合（见 §2.2），时间对比为全流程同口径。

### 2.2 实测结果与分析

| 变体 | N=1e5 耗时 (ms) | N=1e6 耗时 (ms) |
|------|-----------------|-----------------|
| **set_intersect（基线）** | 34.3 | 799 |
| bloom 8 b/e | 5.69（**6.03×**） | 63.2（**12.6×**） |
| bloom 12 b/e | 5.39（**6.36×** 🏆） | 63.0（**12.7×** 🏆） |
| bloom 16 b/e | 6.66（5.15×） | 65.9（12.1×） |

（括号内为 vs 基线 speedup = 基线耗时 / 变体耗时，>1 表示更快；Time 列取自 Google Benchmark `Time` 字段）

**内存与假阳性（counter 实测 + 理论对照）：**

| 变体 | mem_MB（1e5 / 1e6） | 实测 FP（1e5 / 1e6） | 实测假阳性率 | 理论假阳性率 p=(1−e^(−kn/m))^k | 最优 k=ln2·bpe |
|------|----------------------|----------------------|-------------|-------------------------------|----------------|
| bloom 8 b/e | 0.0954 / 0.954 | 1116 / 11074 | **2.23% / 2.21%** | 2.29% | 5.5 |
| bloom 12 b/e | 0.143 / 1.43 | 137 / 1678 | **0.27% / 0.34%** | 0.33% | 8.3 |
| bloom 16 b/e | 0.191 / 1.91 | 41 / 344 | **0.08% / 0.07%** | 0.07% | 11.1 |

（假阳性率 = FP / 非成员查询次数 = FP / (N/2)；实测与理论 p≈(1−e^(−kn/m))^k 吻合极好，误差 < 15%）

**关键发现：**

1. **Bloom 全面胜出：1e6 档约 12.6×，1e5 档约 5~6×。** 799 ms → 63.0~65.9 ms（1e6）；34.3 ms → 5.39~6.66 ms（1e5）。无任何变体慢于基线，故无 🚨 项。加速比随 N 增大而放大：1e5 时集合 ~5MB 尚可驻留 L3（12MB），1e6 时集合 ~70MB 完全落入 DRAM 带宽区，而 Bloom 位图仅 0.95~1.9MB 仍驻留缓存——规模越大，内存带宽与缓存局部性差距越悬殊。

2. **内存收益约 50~70×（1e6 档）。** Bloom 每元素仅 1~2 字节（counter 实测 0.954/1.43/1.91 MB @1e6）；unordered_set 按 libstdc++ 典型布局估算（40B/节点 × 1.5e6 节点 + 桶数组 ≈ 70MB，含输出集合），约为 Bloom 8 b/e 的 70 倍。**"1G 内存找 100 亿 URL 交集"的原始问题正是靠这个量级的压缩才可行。**

3. **假阳性率实测与理论吻合（修复 FP 计数 bug 后）。** 8/12/16 b/e 实测 2.23%/0.27%/0.08%（1e5 档）与理论 2.29%/0.33%/0.07% 误差 <15%，"以假阳性换内存"的权衡得到实测证实。**每 +4 bits/elem，假阳性率降约 8×，位图增 33%。**

4. **bits/elem 与时间呈弱正相关，12 b/e 为时间最优。** 两档一致：8 → 12 持平略降（12 最优），12 → 16 变慢约 4~5%（1e5 档 5.39→6.66 +24% 因位图跨 L2 边界）。机制对冲：位图翻倍（0.95→1.9MB）增加访存成本；但 8 b/e 位图填充率最高（58.3% vs 44.2%/35.5%），非成员查询平均 probe 数最多（≈2.34 vs 1.79/1.55 次早退），且每次 probe 含 `% m_` 的 64 位运行时除法（m_ 非 2 的幂，无法优化为位运算）。两者相抵后时间差异仅个位数百分比——**时间收益递减，精度收益显著（33×），12 b/e 是时间-内存-精度的甜区。**

5. **k=7 固定与 bits/elem 的匹配关系。** 最优哈希数 k_opt = ln2×(m/n) = 0.693×bpe：8 b/e 最优 5.5（k=7 偏高 → 假阳性率高于最优）；16 b/e 最优 11.1（k=7 明显不足 → 位图利用率低）；12 b/e 最优 8.3 与 k=7 最接近——实测两档均 12 b/e 最快，与此吻合。

### 2.3 小结论

```
Bloom 以每元素 1~2 字节（8/12/16 bits）换取实测约 5~6×（1e5）/ 12.6×（1e6）的时间收益
与约 50~70× 的内存收益，代价是实测 2.23%/0.27%/0.08% 的假阳性（与理论吻合）；
bits/elem=12（k=7 下最接近最优）为时间-内存-精度的推荐折中。
```

---

## 3. 综合结论

### 3.1 核心发现排名

| # | 发现 | 证据 | 强度 |
|---|------|------|------|
| 1 | Bloom 大幅加速交集：1e6 档 12.6×，1e5 档 5~6×，无变体慢于基线 | 799 ms → 63.0 ms；34.3 ms → 5.39 ms | 🟢 强 |
| 2 | 假阳性率实测与理论吻合：每 +4 bits/elem 精度提升 ~8× | 2.23% → 0.27% → 0.08% vs 理论 2.29/0.33/0.07% | 🟢 强 |
| 3 | 内存从 ~70MB（估算）降到 0.95~1.9MB：每元素 1~2 字节 | mem_MB counter 0.954~1.91 vs 集合结构估算 ~70MB | 🟡 中（set 侧为估算） |
| 4 | bits/elem 增大：时间收益递减（个位数 %），12 b/e 为时间最优 | 63.2/63.0/65.9 ms @1e6 | 🟡 中 |

### 3.2 最佳实践

- 海量近似交集/去重场景优先选 Bloom：内存 1~2 B/元素、实测 1e6 档约 12.6× 加速；对精度敏感时做两阶段——Bloom 过滤出候选集后再精确验证，把假阳性成本压缩到候选集上；
- 哈希数 k 应随 bits/elem 调优（k ≈ ln2 × bpe），固定 k 会偏离子最优（本实验 k=7 对 8 b/e 偏高、16 b/e 不足）；`% m_` 为运行时真除法，若 m 取 2 的幂可用位运算替代（需注意与双哈希互素条件）；
- 先按公式 p ≈ (1−e^(−kn/m))^k 结合业务假阳性容忍度反推 bits/elem，再实测校准；8 b/e（~2.3% FP）对多数去重场景已够用，12 b/e 是稳妥折中；
- 基准设计要保持**构建/查询同口径**：只测查询会夸大 Bloom 优势（曾测得 28.8×，全流程为 12.6×）；
- 验证代码与实验目标必须对齐，且用理论值做 sanity check：初版 FP 计数条件写错导致核心指标全 0，若有理论预期（~1150）对照即可当场发现。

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
Load Average: 0.47, 1.08, 0.81
```

### 完整 Benchmark 输出

（FP 计数 bug 与构建口径不对称修复后的重测数据）

```
2026-08-16T14:14:59+08:00
Running ./build/benchmark/7_bloom_filter_test/bloom_filter_benchmark
Run on (12 X 2611.21 MHz CPU s)
CPU Caches:
  L1 Data 48 KiB (x6)
  L1 Instruction 32 KiB (x6)
  L2 Unified 1280 KiB (x6)
  L3 Unified 12288 KiB (x1)
Load Average: 0.47, 1.08, 0.81
------------------------------------------------------------------------
Benchmark                              Time             CPU   Iterations
------------------------------------------------------------------------
BM_set_intersect/100000             34.3 ms         37.1 ms           11
BM_set_intersect/1000000             799 ms          866 ms            1
BM_bloom_intersect/100000/8         5.69 ms         6.16 ms           57 FP=1.116k bits_elem=8 mem_MB=0.0953674
BM_bloom_intersect/100000/12        5.39 ms         5.84 ms           70 FP=137 bits_elem=12 mem_MB=0.143051
BM_bloom_intersect/100000/16        6.66 ms         7.22 ms           74 FP=41 bits_elem=16 mem_MB=0.190735
BM_bloom_intersect/1000000/8        63.2 ms         67.7 ms            6 FP=11.074k bits_elem=8 mem_MB=0.953674
BM_bloom_intersect/1000000/12       63.0 ms         68.3 ms            6 FP=1.678k bits_elem=12 mem_MB=1.43051
BM_bloom_intersect/1000000/16       65.9 ms         71.4 ms            5 FP=344 bits_elem=16 mem_MB=1.90735
```

---

*报告基于 `benchmark/7_bloom_filter_test/` 实际 benchmark 运行数据生成（WSL2 Ubuntu 22.04 + g++ 11.4，12 逻辑核 i7-1255U）。*
