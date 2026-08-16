# 11_bucket — hash 分桶统计 Benchmark 报告

**实验目标：** 量化"hash 分桶"把大哈希表拆成小表后，对最频繁 IP 统计 workload 的缓存局部性（收益）与分发开销（代价）的净效果：基线全量 unordered_map vs 分桶版（B ∈ {4,16}）多变体线性对照，记录数 N ∈ {1e6, 1e7}。

**测试框架/依赖：** Google Benchmark 1.6.1，C++17

**测试环境：**

| 项 | 值 |
|----|----|
| CPU | 12th Gen Intel Core i7-1255U，12 X 2611.21 MHz（6 物理核 + 超线程）；L1d 48 KiB×6，L1i 32 KiB×6，L2 1280 KiB×6，L3 12288 KiB×1 |
| 系统 | Linux WSL2（Ubuntu 22.04，内核 6.18.33.1-microsoft-standard-WSL2） |
| 编译器 | g++ 11.4.0，CMAKE_BUILD_TYPE=Release（-O3 -DNDEBUG），C++17 |
| 基准框架 | Google Benchmark 1.6.1，`--benchmark_min_time=0.3s` |

> 说明：本机为 WSL2 虚拟机，CPU 频率受 Windows 调度影响，结论以相对比值（vs 基线）为主；N=1e7 档仅 1 次迭代且 CPU 时间反超 Time 列（调度/降频痕迹），绝对量级建议重跑复核（见 §2.2 发现 4）。

---

## [toc]

---

## 1. 实验设计概览

| Case | 研究问题 | 对比维度 | 规模/参数 |
|------|---------|---------|-----------|
| Case 1 | 内存分桶相比全量统计多出多少开销？桶数 B 如何影响缓存局部性与哈希冲突？ | 基线（全量 unordered_map）vs 分桶（B ∈ {4,16}），多变体线性对照 | 记录数 N ∈ {1e6, 1e7}；IP 池大小 N/10，前 10% 的 IP 承载 90% 记录（zipf 式热点分布） |

工作负载：N 条短字符串（`"ip_<id>"`，≤ 9 字符）计数 + 扫描取最大值。字符串走 SSO 内联（无堆分配），核心开销 = `unordered_map` 插入的哈希计算与随机访存。

**变体说明：**

| 变体 | 实现 |
|------|------|
| `BM_memory`（基线） | 单张 `unordered_map<string,int>` 全量统计，再扫描取最大 |
| `BM_bucketed` | `hash(ip) % B` 分发到 B 个 `vector<string>` 桶，逐桶 `unordered_map` 统计取全局最大（内存受限分治策略的内存版模拟） |

背景：分桶策略对照落盘版思路（`hash % B` 写入 B 个小文件再逐桶统计），内存版实现见 `src/bucket_algorithms.h` 的 `most_frequent_bucketed`；本实验为纯内存版，剔除磁盘 IO，隔离"分桶算法本身"的开销。

## 2. Case 1 — 全量统计 vs 内存分桶（N × B 对照）

### 2.1 测试设计

研究问题（摘自源码注释）：*海量日志找出现最多的 IP，内存分桶相比全量统计多出的开销有多少？桶数 B 的影响？（分桶是内存受限时的分治策略，内存版模拟）* 预期：分桶多出一次分发与逐桶建表的开销，但同量级；B 增大开销略增。

代码摘录（`src/bucket_algorithms.h` / `src/case1_most_ip.cpp`）：

```cpp
// 全量统计基线：单 unordered_map
inline std::pair<std::string, int> most_frequent_memory(
    const std::vector<std::string>& ips) {
    std::unordered_map<std::string, int> cnt;
    cnt.reserve(ips.size() / 4);
    for (const auto& ip : ips) ++cnt[ip];          // 单次遍历建表
    // ...扫描取最大
}

// 内存分桶版：hash % B 分桶后逐桶统计（模拟内存受限时的分治策略）
inline std::pair<std::string, int> most_frequent_bucketed(
    const std::vector<std::string>& ips, int b) {
    std::vector<std::vector<std::string>> buckets(static_cast<size_t>(b));
    for (const auto& ip : ips) {                   // pass 1：全量分发
        size_t h = std::hash<std::string>{}(ip) % static_cast<size_t>(b);
        buckets[h].push_back(ip);
    }
    std::string best; int bestc = 0;
    for (const auto& bucket : buckets) {           // pass 2：逐桶建表
        std::unordered_map<std::string, int> cnt;
        cnt.reserve(bucket.size() / 4);
        for (const auto& ip : bucket) ++cnt[ip];
        // ...每桶局部最大，汇总取全局最大
    }
    return {best, bestc};
}

// 数据生成：前 10% 的 IP 以 90% 概率出现（热点分布）
size_t r = gen();
size_t ip_id = (r % 10 == 0) ? (r % pool) : (gen() % (pool / 10));

BENCHMARK(BM_memory)->Arg(N1)->Arg(N2)->Unit(benchmark::kMillisecond);
BENCHMARK(BM_bucketed)->Args({N1, 4})->Args({N1, 16})->Args({N2, 4})->Args({N2, 16})
    ->Unit(benchmark::kMillisecond);
// N1 = 1e6, N2 = 1e7
```

参数说明：

- 记录数 N ∈ {1e6, 1e7}，IP 池 = N/10 个不同 IP，其中前 N/100 个热 IP 承载 90% 记录；
- 桶数 B ∈ {4, 16}：B=4 每桶 key 数 = (N/10)/4，B=16 每桶 = (N/10)/16；
- 数据初始化在计时循环外；`benchmark::DoNotOptimize(best.second)` 防死代码消除。

### 2.2 实测结果与分析

| 变体 | N=1e6 | N=1e7 |
|------|-------|-------|
| **全量 unordered_map（基线）** | 32.8 ms（🏆） | 921 ms |
| 分桶 B=4 | 46.5 ms（0.71× 🚨） | 1123 ms（0.82× 🚨） |
| 分桶 B=16 | 44.6 ms（0.74× 🚨） | 621 ms（1.48× 🏆 ⚠️） |

（括号内为 vs 基线的 speedup，>1 表示更快；🏆 该 N 档最优；🚨 明显慢于基线；⚠️ 异常/待复核。）

**单表尺寸 vs 缓存层级对照（机制依据）：**

| 场景 | 单表 key 数 | 单表估算尺寸 | 相对缓存（L2 1280 KiB / L3 12 MiB） |
|------|------------|--------------|--------------------------------------|
| 基线 N=1e6 | 1e5 | ~6 MB | L3 内 |
| 基线 N=1e7 | 1e6 | ~60 MB | 超 L3 → DRAM |
| 分桶 N=1e6 / B=4 | 2.5e4 | ~1.5 MB | 超 L2，L3 内 |
| 分桶 N=1e6 / B=16 | 6.25e3 | ~0.4 MB | L2 内 |
| 分桶 N=1e7 / B=4 | 2.5e5 | ~15 MB | 超 L3（边界附近） |
| 分桶 N=1e7 / B=16 | 6.25e4 | ~4 MB | L3 内 |

（估算：key `"ip_<id>"` ≤ 9 字符走 SSO 内联（32B）；unordered_map 节点含 string+int+指针，按 ~64B/条目估算，上下浮动 ±30%，仅用于判断缓存层级归属。）

**关键发现：**

1. **分桶的固定代价是额外一次全量分发——内存流量约翻倍，基线表已在 L3 内时纯亏损。** 分发 pass 把 N 个字符串复制进桶 vector（N×32B 读 + N×32B 写），建表 pass 再读一遍，流量约为基线的 2 倍。N=1e6 时基线表 ~6MB 本就在 L3（12MB）内，分桶拿不到局部性收益，纯多付分发 → 0.71~0.74×（慢 36~42%），与流量翻倍预期同量级。**结论：单表能装进 L3 时，分桶是净亏损。**

2. **分桶的收益来源是子表缩小——随机访问命中更高层缓存。** `unordered_map` 插入是随机访问，代价由表驻留的缓存层级决定（L3 命中 ~40 周期 vs DRAM ~200+ 周期）。N=1e7 时基线单表 ~60MB 驻留 DRAM；B=16 时子表 ~4MB 落 L3 内，且逐桶顺序处理使任意时刻的热点表只有 4MB → 621ms，反超基线 **1.48×（🏆）**。B=4 时子表 ~15MB 仍在 L3 边界之上 → 1123ms，落后基线（0.82×）。**分桶的本质：把大表的随机访问热点按桶拆小、逐桶聚到更高层缓存。**

3. **B 是权衡旋钮，收益非单调。** B 太小子表仍超 L3（1e7/B=4：~15MB），B 太大分发与管理成本上升。1e7 档 B=4→16 提速 1.81×（1123→621ms）；而 1e6 档 B=4→16 仅 46.5→44.6ms（+4%）——基线表已在 L3 内，B 的边际收益趋零。本实验在 B=16 处仍占优，未测到收益拐点。

4. **⚠️ 1e7 档数据可靠性存疑，建议重跑复核。** 三组 1e7 数据 Iterations=1（单次迭代）；且 `BM_bucketed/10000000/4` 的 CPU(1172 ms) > Time(1123 ms)、`/16` 的 CPU(648 ms) > Time(621 ms)——CPU 时间反超墙钟时间，说明测量窗口内进程被抢占或发生频率切换；1123→621ms 的跳变幅度也远超 B=4→16 的纯算法差异预期，运行时段 Load Average 1.78 显示系统有额外负载。机制方向（子表落 L3 → 反超）与 1e6 档数据自洽、可信，但 **1.48× 的绝对量级需重跑（加大 `--benchmark_min_time`、取多次迭代中位数）确认**。

5. **哈希冲突：分桶不改变冲突总数，但把冲突链摊薄到 1/B，链遍历的缓存命中随之改善。** 同一 key 集合、同一 hash 函数下，分桶前后期望冲突总数不变；但每张子表的平均链长降为原来的 1/B，且链节点散布的地址空间随表缩小、更可能驻留缓存——与发现 2 是同一机制的两面。本实验 key 为顺序数字串，`hash % B` 桶间分布均匀、无失衡；若真实数据 hash 偏斜（如 IP 段聚集），桶失衡会抵消局部性收益。

### 2.3 小结论

```
分桶 = 分发 pass（固定成本，流量≈翻倍） + 子表局部性（收益，逐桶热点缩小）
  基线表已在 L3 内（N=1e6）：纯亏损 → 0.71~0.74×
  基线表超 L3（N=1e7）：B=16 子表 4MB 落 L3 → 1.48× 反超；B=4 子表 15MB 仍超 L3 → 0.82×
  适用前提是"单表超 L3"；桶数按子表目标缓存容量倒推
  1e7 档单次迭代且 CPU>Time，绝对量级需重跑复核（机制方向可信）
```

---

## 3. 综合结论

### 3.1 核心发现排名

| # | 发现 | 证据 | 强度 |
|---|------|------|------|
| 1 | 分桶固定代价 = 一次全量分发（内存流量≈翻倍）；基线表已在 L3 内时净亏 | N=1e6：B=4 → 0.71×，B=16 → 0.74×（慢 36~42%） | 🟢 强 |
| 2 | 分桶收益 = 子表缩小使随机访问命中更高层缓存，超 L3 大表场景可反超基线 | N=1e7：B=16 → 1.48×（🏆，621 vs 921 ms）；B=4 → 0.82× | 🟡 中（单次迭代，待复核） |
| 3 | 桶数 B 按子表目标尺寸选取：B=4 子表 ~15MB 仍超 L3，B=16 子表 ~4MB 落 L3 | 1e7 档 B=4→16 提速 1.81×；1e6 档 B=4→16 仅 +4% | 🟡 中 |
| 4 | 分桶不改变冲突总数，链长摊薄至 1/B 且链遍历局部性改善；依赖 hash 均匀 | 同一 hash/key 集合；顺序数字 key 实测桶间均衡 | 🟢 强（原理性） |
| 5 | 1e7 档为单次迭代且 CPU>Time，绝对量级受 WSL2 频率/调度噪声污染 | CPU 1172 ms > Time 1123 ms（B=4）；Load Average 1.78 | ⚠️ 待复核 |

### 3.2 最佳实践

1. 分桶前先判断单表是否超 L3（本例 L3 = 12MB）：表已落 L3 内直接全量统计，分桶是纯开销；表超 L3 时分桶才能兑现局部性收益；
2. 桶数按目标缓存反推：估算条目字节（本例 ~64B），B ≥ 总 key 数 × 64B ÷ 目标容量（想落 L3 则 1e7 档需 B ≥ 6，实测 16 优于 4）；同时避免桶数过大致分发与管理开销失控；
3. 逐桶顺序处理（建完一桶的表再进下一桶）是局部性收益的前提——任意时刻热点表只有 1/B，不要并发交错处理所有桶；
4. 分桶依赖 hash 均匀性：真实数据（如 IP 段聚集）先采样验证桶间均衡，必要时对 key 再哈希；
5. 单次迭代 + CPU>Time 的输出不可直接采信：加大 `--benchmark_min_time` 或多次运行取中位数；WSL2 下结论一律以相对比值为准。

---

## 4. 原始数据 (Raw Data)

### 测试系统信息

```
Run on (12 X 2611.21 MHz CPU s)
CPU Caches:
  L1 Data 48 KiB (x6)
  L1 Instruction 32 KiB (x6)
  L2 Unified 1280 KiB (x6)
  L3 Unified 12288 KiB (x1)
Load Average: 1.78, 1.45, 0.70
```

### 完整 Benchmark 输出

```
2026-08-16T14:08:36+08:00
Running build/benchmark/11_bucket_test/bucket_benchmark
Run on (12 X 2611.21 MHz CPU s)
CPU Caches:
  L1 Data 48 KiB (x6)
  L1 Instruction 32 KiB (x6)
  L2 Unified 1280 KiB (x6)
  L3 Unified 12288 KiB (x1)
Load Average: 1.78, 1.45, 0.70
------------------------------------------------------------------
Benchmark                        Time             CPU   Iterations
------------------------------------------------------------------
BM_memory/1000000             32.8 ms         32.8 ms           11
BM_memory/10000000             921 ms          921 ms            1
BM_bucketed/1000000/4         46.5 ms         46.5 ms            7
BM_bucketed/1000000/16        44.6 ms         44.6 ms           10
BM_bucketed/10000000/4        1123 ms         1172 ms            1
BM_bucketed/10000000/16        621 ms          648 ms            1
```

---

*报告基于 `benchmark/11_bucket_test/` 实际 benchmark 运行数据生成（WSL2 Ubuntu 22.04 + g++ 11.4，12 逻辑核 i7-1255U）。*
