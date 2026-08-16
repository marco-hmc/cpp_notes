# 8_bitmap — 位图算法 Benchmark 报告

**实验目标：** 量化位图（1-bit 存在性 / 2-bit 出现次数）相比 `unordered_set` 在整数去重（唯一计数）与存在性查询两类 workload 上的时间与内存收益，验证"以 O(1) 位级寻址换取内存与时间"的经典结论（源于经典 2-bit 位图问题：100 亿整数中找只出现一次的数）。

**测试框架/依赖：** Google Benchmark 1.6.1（apt libbenchmark-dev），C++17

**测试环境：**

| 项 | 值 |
|----|----|
| CPU | 12th Gen Intel Core i7-1255U，12 X 2611.21 MHz（6 物理核 + 超线程）；L1d 48 KiB×6，L1i 32 KiB×6，L2 1280 KiB×6，L3 12288 KiB×1 |
| 系统 | Linux WSL2（Ubuntu 22.04，内核 6.18.33.1-microsoft-standard-WSL2） |
| 编译器 | g++ 11.4.0，CMAKE_BUILD_TYPE=Release（-O3 -DNDEBUG），C++17 |
| 基准框架 | Google Benchmark 1.6.1，`--benchmark_min_time=0.3s` |

> 说明：本机为 WSL2 虚拟机，CPU 频率受 Windows 调度影响，本次运行 Load Average 2.69 偏高；set 基线耗时数秒、迭代次数仅 1~4 次，单点绝对值噪声大。结论一律以相对比值（vs 基线）为主，反常处标注 ⚠️ 建议重跑复核。位图内存版实现隔离了磁盘 I/O，只测算法本身。

---

## [toc]

---

## 1. 实验设计概览

| Case | 研究问题 | 对比维度 | 规模/参数 |
|------|---------|---------|-----------|
| Case 1 | 整数去重/唯一计数，位图相比 `unordered_set` 能省多少时间与内存？ | 2 基线 × 2 变体：set_unique / set_once（unordered_set）vs bitmap2_unique / bitmap2_once（2-bit 位图） | N ∈ {1e6, 1e7, 2.5e7}，值域 [0, N)，重复率约 30%+；N=2.5e7 时 set 基线跳过（内存 >1GB，源码注释） |
| Case 2 | 存在性查询：位图 O(1) 查询比 `unordered_set` 查询快多少？ | set_query（`count`）vs bitmap_query（1-bit 位图 `test`） | 数据 N=1e7，查询 1e7 次，值域 [0, 2N) 随机 → 命中率约 50% |

**变体说明：**

| Case | 变体 | 实现 |
|------|------|------|
| Case 1 | `BM_set_unique`（基线） | `unordered_set`，`reserve(N)` 后逐元素 insert，返回集合大小 |
| Case 1 | `BM_bitmap2_unique` | 2-bit 位图构建（⚠️ 在计时循环外）+ 扫描 `state != 0` 计数 |
| Case 1 | `BM_set_once`（基线） | 双 `unordered_set` 两遍法（`count` + insert），返回恰好出现一次的数量 |
| Case 1 | `BM_bitmap2_once` | 2-bit 位图构建 + 扫描 `state == 1`，构建与扫描全程计时 |
| Case 2 | `BM_set_query`（基线） | 1e7 次 `unordered_set::count` |
| Case 2 | `BM_bitmap_query` | 1e7 次 `Bitmap1::test` |

## 2. Case 1 — 去重与唯一计数：unordered_set vs 2-bit 位图

### 2.1 测试设计

研究问题（源码注释原文）：*整数去重/唯一计数，位图方案相比 unordered_set 能省多少时间与内存？*

背景：源自经典问题——100 亿整数（~40GB）无法直接入内存，用 2-bit 位图标记 00=未出现 / 01=出现一次 / 10=多次，一趟构建 + 一趟扫描即可求出只出现一次的整数。本 benchmark 为内存版，隔离磁盘 I/O。

代码摘录（`src/bitmap_algorithms.h` / `src/case1_unique.cpp`）：

```cpp
// bitmap_algorithms.h —— 2-bit 位图（状态：00 未出现 / 01 出现一次 / 10 多次）
class Bitmap2 {
  public:
    explicit Bitmap2(size_t max_value) : bits_(((max_value + 3) / 4), 0) {}
    // 记录一次出现；返回 true 表示"目前恰好出现一次"
    bool add_once(size_t x) {
        uint8_t st = state(x);
        if (st == 0) { set_state(x, 1); return true; }
        if (st == 1) { set_state(x, 2); }
        return false;
    }
    [[nodiscard]] uint8_t state(size_t x) const {
        return static_cast<uint8_t>((bits_[x / 4] >> (2 * (x % 4))) & 0x3);
    }
    ...
    std::vector<uint8_t> bits_;   // 每字节存 4 个数的 2-bit 状态
};

// 基线：unordered_set 去重 / 两遍法唯一计数
inline size_t unique_count_set(const std::vector<int>& data) {
    std::unordered_set<int> seen;
    seen.reserve(data.size());
    for (int x : data) seen.insert(x);
    return seen.size();
}

// case1_unique.cpp —— BENCHMARK 注册
BENCHMARK(BM_set_unique)->Arg(N1)->Arg(N2)->Unit(benchmark::kMillisecond);
BENCHMARK(BM_bitmap2_unique)->Arg(N1)->Arg(N2)->Arg(N3)->Unit(benchmark::kMillisecond);
BENCHMARK(BM_set_once)->Arg(N1)->Arg(N2)->Unit(benchmark::kMillisecond);
BENCHMARK(BM_bitmap2_once)->Arg(N1)->Arg(N2)->Arg(N3)->Unit(benchmark::kMillisecond);
// N1=1e6, N2=1e7, N3=2.5e7；unordered_set 在 N=2.5e7 时内存 >1GB，跳过该规模（源码注释）
```

- 数据由 `mt19937(42)` 确定性生成、值域 [0, N)；源码注释称重复率约 30%（均匀采样实际 distinct ≈ 0.63N，重复约 37%）；
- 参数跨越三个数量级：set 足迹 20MB → 200MB（1e6 → 1e7），位图足迹仅 0.25MB → 6.25MB，正好对比"缓存内 vs 超 L3"两种内存形态；
- ⚠️ **计时口径不对称**：`BM_bitmap2_unique` 的位图构建在计时循环外（只测"扫描计数"段），`BM_bitmap2_once` 构建+扫描全程计时（全流程口径）——两条数据线不能直接对比，分析中分别标注。

### 2.2 实测结果与分析

（Time 列数据；括号内为 vs 各自 unordered_set 基线的 speedup，>1 表示更快。⚠️ = 迭代 ≤2 次、WSL2 波动大待复核；"—" = 无基线，无法计算 speedup。）

| 变体 | N=1e6 | N=1e7 | N=2.5e7 |
|------|-------|-------|---------|
| **set_unique（基线）** | 155 ms | 2357 ms ⚠️ | —（内存 >1GB 未跑） |
| bitmap2_unique | 1.43 ms（**108×**） | 8.16 ms（**289×** 🏆） | 20.7 ms |
| **set_once（基线）** | 188 ms ⚠️ | 2627 ms ⚠️ | —（内存 >1GB 未跑） |
| bitmap2_once | 8.56 ms（**22.0×**） | 107 ms（**24.6×**） | 405 ms ⚠️ |

**关键发现：**

1. **去重（unique）：位图快两个数量级（108×~289×），且优势随 N 扩大。** 单次 insert 的差距来自三处：① 哈希计算 + 取桶索引（取模，~ns 级）；② **每个新节点一次堆分配**（libstdc++ 节点 ~16B，1e7 数据约 6.3e6 次 malloc）；③ 桶数组与节点散布在数百 MB 空间，每次访问都是 L3 外的随机 DRAM 访存（~100ns 级）。位图一侧则是 `x/4`、`x%4` 的移位/掩码寻址 + 一次字节读改写，2.5MB（1e7）足迹全程驻留 L3（12MB），且是连续内存。set 的足迹超 L3 后 miss 主导：N 增长 10 倍耗时涨 15.2×（155→2357ms，**超线性退化**）；位图近线性增长（1.43→8.16→20.7ms，0.8~1.4 ns/状态，顺序扫描可向量化）。

2. **全流程（once：构建 + 扫描）仍有 22×~25× 收益，但比扫描口径低一个数量级。** 构建段是随机访问 2.5~6.25MB 位图，每插入 ~10 ns（1e6：7.13ms/1e6≈7ns；1e7：98.8ms/1e7≈10ns），2.5e7 时位图 6.25MB 仍 < L3 但 miss 率上升，增至 ~15 ns/插入——⚠️ 该档仅 1 次迭代，建议重跑复核。这正是 1-bit（单次 `or`，无依赖）与 2-bit（读-改-写依赖链 + 状态分支）的语义代价：**存在性用 1 bit 就够，统计"恰好一次"才需要 2 bit 与两遍扫描**。

3. **⚠️ 计时口径不对称直接影响结论数量级。** `BM_bitmap2_unique` 的 289× 只是"扫描计数段"的收益（构建在外）；公平的全流程对比应以 `BM_bitmap2_once` 的 24.6× 为准。若想测"完整去重"，应把构建移入计时循环。

4. **内存收益约两个数量级。** 2-bit 位图占用 N/4 字节（1e6→0.25MB，2.5e7→6.25MB）；`unordered_set` 由桶数组（8B×桶数）+ 节点（16B×distinct）构成，1e7 时约 200MB（8 倍于 12MB L3），2.5e7 时源码注释明确 >1GB 无法运行。值域可寻址时，位图把"内存是否放得下"这个约束从瓶颈变成无关紧要。

### 2.3 小结论

```
去重/唯一计数（值域 [0,N) 整数，重复率约 30~37%）：
  unordered_set 基线：155 ms @1e6 → 2357 ms @1e7（足迹超 L3 后超线性退化）
  2-bit 位图：1.43 ms @1e6 → 20.7 ms @2.5e7（近线性，全程驻留 L3）
  speedup：扫描口径 108×~289×；全流程（构建+扫描）22×~25×
  内存：N/4 字节（2.5e7 仅 6.25 MB）vs 数百 MB~>1GB
  位图以"值域压缩"换取时间与内存双赢；2-bit 语义（出现次数）代价约为构建 +10 ns/插入
```

## 3. Case 2 — 存在性查询：unordered_set vs 1-bit 位图

### 3.1 测试设计

研究问题（源码注释原文）：*存在性查询，位图 O(1) 查询相比 unordered_set 查询差多少？* —— 预期快一个数量级（无哈希计算 + 顺序内存访问 + 无缓存缺失）。

代码摘录（`src/bitmap_algorithms.h` / `src/case2_presence.cpp`）：

```cpp
// bitmap_algorithms.h —— 1-bit 位图（存在性）
class Bitmap1 {
  public:
    explicit Bitmap1(size_t max_value) : bits_((max_value + 64) / 64, 0) {}
    void set(size_t x) { bits_[x / 64] |= (1ULL << (x % 64)); }
    [[nodiscard]] bool test(size_t x) const {
        return ((bits_[x / 64] >> (x % 64)) & 1ULL) != 0;
    }
};

// case2_presence.cpp —— 各 1e7 次查询，命中率约 50%
for (int q : queries) { if (s.count(q) > 0) ++found; }                        // 基线
for (int q : queries) { if (bm.test(static_cast<size_t>(q))) ++found; }       // 位图
```

- 同一份数据（mt19937(42) 生成）分别装入 `unordered_set`（distinct ≈ 6.3e6，足迹 ~200MB）与 `Bitmap1(2e7)`（2.5MB）；
- 查询 1e7 次，值域 [0, 2e7) 随机 → 命中率约 50%，防查询模式被缓存局部性扭曲；
- `x/64`、`x%64` 均为 2 的幂除法/取模，编译器直接生成移位与掩码，**无除法指令**。

### 3.2 实测结果与分析

| 变体 | 耗时 (ms) | vs 基线 | 说明 |
|------|----------|---------|------|
| **set_query（基线）** | 542 ms ⚠️ | 1× | 1e7 次 `unordered_set::count`，表 ~200MB ≫ L3，仅 1 次迭代 |
| bitmap_query | 15.9 ms | **34.1×** 🏆 | 1e7 次 `Bitmap1::test`，位图 2.5MB 驻留 L3，24 次迭代 |

折算到单次查询：**54.2 ns/查询（set）→ 1.59 ns/查询（位图）**。

**关键发现：**

1. **位图查询快 34×，超过源码注释"一个数量级"的预期。** set 的查询链路是：hash 取模 → 桶指针 → 节点比较，且 ~200MB 的表远超 12MB L3，每次查询平均 1~2 次 DRAM 随机访存（百 ns 级），即使命中率仅 50% 也无法依赖缓存；位图查询是单次 64 位 load + 位测试（2~3 条指令），2.5MB 足迹完全驻留 L3，随机查询的 miss 落在 L3/L2 层级而非 DRAM。

2. **与 Case 1 结论同源：速度差主要由"足迹是否驻留 L3"决定。** 哈希表的摊销 O(1) 在常数因子（hash 计算 + 指针追逐 + 内存层级 miss）上被放大；位图用"值本身做地址"消掉了 hash 计算，用紧凑连续数组消掉了指针追逐，把每次访问的 miss 从 DRAM 降到缓存内——34× 的差距几乎全部来自这两个常数因子，而非渐近复杂度。

3. **1-bit vs 2-bit 的语义与开销差异在此收敛。** 存在性查询只需要 1-bit（内存 N/8 字节，此处 2.5MB）；若要统计出现次数需 2-bit（内存 ×2，且 add_once 的读-改-写依赖链比 set 的单一 `or` 更贵，Case 1 实测构建 ~10 ns/插入）。**按语义选择位宽：只问"有没有"用 1-bit，需要"恰好一次/多次"才升级 2-bit。** ⚠️ 本次未直接测 1-bit 构建与 2-bit 查询，跨位宽的性能对比为定性结论。

### 3.3 小结论

```
存在性查询（N=1e7 数据，1e7 次查询，命中约 50%）：
  unordered_set 542 ms（54.2 ns/查询）——hash + 指针追逐 + 200MB 随机 DRAM 访存
  1-bit 位图 15.9 ms（1.59 ns/查询）——移位寻址 + 单次 64 位读，2.5MB 驻留 L3
  speedup 34.1×：位图把哈希表"摊销 O(1)"的常数因子压缩了两个数量级
```

## 4. 综合结论

### 4.1 核心发现排名

| # | 发现 | 证据 | 强度 |
|---|------|------|------|
| 1 | 位图把去重提速近两个数量级，且优势随 N 扩大（108×→289×） | 1e6：155 vs 1.43 ms；1e7：2357 vs 8.16 ms | 🟢 强 |
| 2 | 全流程（构建+扫描）位图仍快 22×~25×；扫描口径的 289× 含构建不计时的口径差异 ⚠️ | once 1e6：188 vs 8.56 ms；1e7：2627 vs 107 ms | 🟢 强 |
| 3 | 存在性查询快 34×（54.2 → 1.59 ns/查询） | 542 vs 15.9 ms，各 1e7 次 | 🟢 强 |
| 4 | 内存收益约两个数量级：2-bit 位图 N/4 字节（2.5e7 → 6.25 MB）；同规模 set >1GB 无法运行 | 位图容量公式 + 源码注释 + 实测无基线档 | 🟢 强 |
| 5 | set 基线超线性退化（N×10 → 耗时 ×15）：足迹 20MB→200MB，超 L3 后 DRAM miss 主导 | set_unique 155→2357 ms；set_once 188→2627 ms | 🟡 中 |
| 6 | 2-bit 语义（出现次数）的构建代价随位图增大而上升：~7 → 10 → 15 ns/插入 | once 构建段 7.1 / 98.8 / 384 ms（1e6/1e7/2.5e7） | 🟡 中 |
| 7 | WSL2 下 set 基线仅 1~4 次迭代（Load Average 2.69），单点噪声大；结论以比值为主 | Iterations 列、Wall≪CPU 现象 | 🟡 中 |

### 4.2 最佳实践

1. **值域（键空间）可寻址时，位图是时间+内存双赢的默认解**：O(1) 位级寻址 + 驻留 L3 的紧凑足迹，实测 22×~289×。先确认值域大小：全 2^32 空间 2-bit 位图需 1GiB，此时应退化到分段/分桶位图（分桶实现见 `src/bitmap_algorithms.h` 的 `unique_once_count_bucketed`）；
2. **按语义选位宽**：只要存在性用 1-bit（内存减半、无读-改-写依赖链）；需要"恰好一次/多次"统计才升级 2-bit（多付出构建 ~10 ns/插入 + 一遍扫描）；
3. **把 `unordered_set` 当基线时注意数据形态**：足迹超 L3 后其"摊销 O(1)"退化为随机 DRAM 访存（本实验 15× 超线性退化），命中率/重复率都会影响绝对值——基线结论需注明这些参数；
4. **基准设计统一计时口径**：构建是否计入计时可改变结论一个数量级（本实验扫描口径 289× vs 全流程 24.6×），跨方案对比必须标注口径，否则数字不可比；
5. **WSL2 下长时基准迭代次数少、频率波动大**：以相对比值下结论，单点异常（⚠️ 处）重跑复核后再采信。

---

## 5. 原始数据

### 测试系统信息

```
Run on (12 X 2611.21 MHz CPU s)
CPU Caches:
  L1 Data 48 KiB (x6)
  L1 Instruction 32 KiB (x6)
  L2 Unified 1280 KiB (x6)
  L3 Unified 12288 KiB (x1)
Load Average: 2.69, 1.52, 0.67
```

### 完整 Benchmark 输出

```
2026-08-16T14:07:45+08:00
Running build/benchmark/8_bitmap_test/bitmap_benchmark
Run on (12 X 2611.21 MHz CPU s)
CPU Caches:
  L1 Data 48 KiB (x6)
  L1 Instruction 32 KiB (x6)
  L2 Unified 1280 KiB (x6)
  L3 Unified 12288 KiB (x1)
Load Average: 2.69, 1.52, 0.67
---------------------------------------------------------------------
Benchmark                           Time             CPU   Iterations
---------------------------------------------------------------------
BM_set_unique/1000000             155 ms          169 ms            4
BM_set_unique/10000000           2357 ms         2572 ms            1
BM_bitmap2_unique/1000000        1.43 ms         1.56 ms          307
BM_bitmap2_unique/10000000       8.16 ms         8.90 ms           40
BM_bitmap2_unique/25000000       20.7 ms         22.6 ms           17
BM_set_once/1000000               188 ms          205 ms            2
BM_set_once/10000000             2627 ms         2866 ms            1
BM_bitmap2_once/1000000          8.56 ms         9.22 ms           47
BM_bitmap2_once/10000000          107 ms          107 ms            4
BM_bitmap2_once/25000000          405 ms          405 ms            1
BM_set_query                      542 ms          574 ms            1
BM_bitmap_query                  15.9 ms         16.8 ms           24
```

---

*报告基于 `benchmark/8_bitmap_test/` 实际 benchmark 运行数据生成（WSL2 Ubuntu 22.04 + g++ 11.4，12 逻辑核 i7-1255U）。*
