# 9_external_sort — 外部排序（分块内排 + k 路归并）Benchmark 报告

**实验目标：** 在"数据量超出内存"的假设场景下（内存受限，无法一次性全排），量化外部排序的内存模拟版——分 chunk 内排 + k 路归并——相比一次性 `std::sort` 全排多出的归并开销有多大，以及归并路数 k 对效率的影响（基线 = 一次性 std::sort，对照 4 个变体：chunked k ∈ {4, 16} × N ∈ {1e6, 1e7}）。

**测试框架/依赖：** Google Benchmark 1.6.1，C++17

**测试环境：**

| 项 | 值 |
|----|----|
| CPU | 12th Gen Intel Core i7-1255U，12 X 2611.21 MHz（6 物理核 + 超线程）；L1d 48 KiB×6，L1i 32 KiB×6，L2 1280 KiB×6，L3 12288 KiB×1 |
| 系统 | Linux WSL2（Ubuntu 22.04，内核 6.18.33.1-microsoft-standard-WSL2） |
| 编译器 | g++ 11.4.0，CMAKE_BUILD_TYPE=Release（-O3 -DNDEBUG），C++17 |
| 基准框架 | Google Benchmark 1.6.1，`--benchmark_min_time=0.3s` |

> 说明：本机为 WSL2 虚拟机，CPU 频率受 Windows 调度影响，结论以相对比值（vs 基线）为主；本次运行期间系统负载偏高（Load Average 2.29），N=1e7 各变体仅执行 1 次迭代，反常数据已标注 ⚠️ 并建议重跑复核。

---

## [toc]

---

## 1. 实验设计概览

| Case | 研究问题 | 对比维度 | 规模/参数 |
|------|---------|---------|-----------|
| Case 1 | 外部排序（分块内排 + k 路归并）相比一次性全排多出多少开销？归并路数 k 如何影响归并效率？ | 基线 `BM_sort_full` vs `BM_chunked`（k=4 / k=16），线性对照 | N ∈ {1e6, 1e7}（4 / 40 MB）；k ∈ {4, 16}；数据 = mt19937(42) 固定种子随机 int |

工作负载：完整排序一个 int 数组（N=1e7 时 40 MB，超出 L3=12 MB 进入 DRAM 流式区），单线程比较型排序——compute/branch 主导、N=1e7 时叠加 DRAM 访存。

**变体说明：**

| 变体 | 实现 |
|------|------|
| `BM_sort_full`（基线） | 一次性 `std::sort`（introsort）全排 |
| `BM_chunked/…/4` | chunk = ⌈n/4⌉ 分块内排 + 最小堆 4 路归并 |
| `BM_chunked/…/16` | chunk = ⌈n/16⌉ 分块内排 + 最小堆 16 路归并 |

背景：源自"8G 数据、2G 内存如何排序"的经典问题。本实验是该流程的内存模拟版——同样的"分块 → 内排 → 多路归并"三阶段，但去掉文件 I/O，只量化分块+归并本身的计算与访存开销。

## 2. Case 1 — 分块内排 + k 路归并 vs 一次性全排

### 2.1 测试设计

研究问题：外部排序相比一次性全排，在纯内存计算层面要多付出多少代价？归并路数 k（4 vs 16）的影响方向与大小？——该代价是"外部排序方案"的固有开销，真实落盘版中它会被磁盘 I/O 掩盖，但决定了两阶段各自的优化空间。

代码摘录（`src/external_sort.h` / `src/case1_merge.cpp`）：

```cpp
// external_sort.h：分 chunk 内排 + 最小堆 k 路归并（内存版，隔离磁盘 I/O）
inline std::vector<int> chunked_merge_sort(const std::vector<int>& data, size_t k) {
    size_t n = data.size();
    size_t chunk = (n + k - 1) / k;
    std::vector<std::vector<int>> runs;                 // ① 分块
    for (size_t lo = 0; lo < n; lo += chunk) {
        std::vector<int> run(data.begin() + lo, data.begin() + hi);
        std::sort(run.begin(), run.end());              // ② 每块内排（内部排序）
        runs.push_back(std::move(run));
    }
    std::priority_queue<Node, std::vector<Node>, std::greater<>> pq;  // ③ 最小堆 k 路归并
    ...
    while (!pq.empty()) {                               // 每输出 1 元素：pop + push
        auto [val, idx] = pq.top(); pq.pop();
        out.push_back(val); ...
        if (pos[idx] < runs[idx].size()) pq.emplace(runs[idx][pos[idx]], idx);
    }
    return out;
}
```

```cpp
// case1_merge.cpp：基线 + BENCHMARK 注册
static void BM_sort_full(benchmark::State& state) {
    std::vector<int> data = make_data(n);               // 数据在计时循环外生成
    for (auto _ : state) {
        std::vector<int> work = data;                   // 每迭代拷贝，防原地排序被折叠
        std::sort(work.begin(), work.end());
        benchmark::DoNotOptimize(work[0]);
    }
}
BENCHMARK(BM_sort_full)->Arg(N1)->Arg(N2)->Unit(benchmark::kMillisecond);
BENCHMARK(BM_chunked)->Args({N1, 4})->Args({N1, 16})->Args({N2, 4})->Args({N2, 16})
    ->Unit(benchmark::kMillisecond);                    // N1=1e6, N2=1e7
```

- 与落盘版流程（按 CHUNK_SIZE 分块 → 每块 sort → `priority_queue` 多路归并）三阶段同构，仅去掉文件读写，隔离磁盘因素；
- chunk = ⌈n/k⌉：N=1e6 时 k=4 → 1 MB（恰好 ≤ L2 1.25 MB）、k=16 → 250 KB；N=1e7 时 k=4 → 10 MB、k=16 → 2.5 MB（均 < L3 12 MB）——参数档恰好覆盖"块落 L2 / 块落 L3"两种缓存情形；
- 总比较次数理论值：块内 n·log₂(n/k) + 归并 n·log₂k = n·log₂n，与一次性全排**同阶**——差异只能来自额外拷贝、堆操作与缓存行为；
- 归并堆预分配 `out.reserve(n)`、`runs.reserve(k)`，排除重分配噪声；单线程。

### 2.2 实测结果与分析

| 变体 | N=1e6（4 MB，全落 L3） | N=1e7（40 MB，超 L3） |
|------|------------------------|----------------------|
| **std::sort 全排（基线）** | 77.3 ms（🏆 最优） | 849 ms（🏆 最优） |
| chunked k=4 | 90.4 ms（0.86×） | 1129 ms（0.75× 🚨） |
| chunked k=16 | 108 ms（0.72× 🚨） | 1041 ms（0.82× ⚠️） |

（括号内为 vs 基线的 speedup = 基线耗时 / 变体耗时，>1 表示更快；🏆 该档最优，🚨 明显慢于基线，⚠️ 异常/待复核）

**开销分解（vs 基线）：**

| 变体 | N=1e6 | N=1e7 |
|------|-------|-------|
| k=4 额外开销 | +13.1 ms（+17%） | +280 ms（+33%） |
| k=16 额外开销 | +30.7 ms（+40%） | +192 ms（+23%） |
| k=16 vs k=4 | 108/90.4 = 1.19×（k=16 更慢） | 1041/1129 = 0.92×（k=16 反超，⚠️ 与 O(n·log k) 预期相悖） |

**关键发现：**

1. **一次性 std::sort 恒为最优（chunked 仅 0.72~0.86×），外部排序在纯内存层面永远打不过全排。** 虽然总比较次数同阶（n·log₂n），但 chunked 多做了两件"无用功"：① 两次整组拷贝（data→runs、runs→out，额外读+写共 4n 元素）；② 每输出一个元素一次堆 pop+push（各 O(log₂k) 次比较，且 `pair<int,size_t>` 比较比 int 比较更重）。实测开销 14%~40%，且 N=1e7 时额外 DRAM 流量约 160 MB（40 读入 + 40 写入 runs + 40 读回 + 40 写出）按 ~10 GB/s 仅约 16 ms，远小于实测多出的 192~280 ms——**开销主体是比较/分支与堆操作，不是内存带宽**。这解释了外部排序的本质定位：它是"内存装不下"时的可行性方案，代价换来的是内存占用与磁盘 I/O 的可控，而非速度。

2. **缓存局部性：分块版其实更好，但被"多做的活"抵消。** 一次性 `std::sort` 的 introsort 每层递归都在整个数组上伪随机访问（N=1e7 时每层流式扫过 40 MB，跨 L3 边界反复进出 DRAM）；分块版内排的工作集只有 chunk（N=1e7 时 2.5~10 MB 全落 L3；N=1e6 时 1 MB 落 L2），归并阶段则是 k 路**顺序**扫描 + 常数大小的堆（完全驻留 L1）——理论上局部性显著更优。但实测仍慢 14%~40%，说明 chunk 带来的缓存收益（几 ms~几十 ms 级）不敌堆比较 + 额外拷贝的开销。真实外部排序中该局部性优势最终体现在磁盘顺序 I/O 上，内存版里无从兑现。

3. **k 值效应分档：缓存内（N=1e6，比较主导）k=16 明显更慢（1.19×），与理论一致。** 归并比较数 = n·log₂k：k=16 是 k=4 的 2 倍（4e6 vs 2e6 次堆比较）。N=1e6 时 4 MB 数据全在 L3，比较/分支成本主导，堆深度翻倍的代价直接兑现（+40% vs +17%）。**k 并非越大越好——每多一路，归并堆就深一层。**

4. **N=1e7 时 k=16 反超 k=4（0.92×），与理论相悖，判定为待复核异常（⚠️）。** 两行各仅 1 次迭代（min_time=0.3s 下 849~1129 ms/次迭代），且本行 CPU 时间列出现 > Time 列的倒挂（898 vs 849 ms；1080 vs 1041 ms），Load Average 2.29 说明系统有其他负载——单次迭代的计时噪声足以翻转 8% 的差距。若真实存在，唯一合理机制是 2.5 MB 块的排序缓存命中率高于 10 MB 块，但两者均落 L3、差距不足以解释反超；**建议以 `--benchmark_min_time=1s` 或固定多次迭代重跑复核后再下结论。**

### 2.3 小结论

```
内存版外部排序（分块内排 + k 路归并）vs 一次性 std::sort：
  全排恒优（0.72~0.86×），分块+归并固有开销 14%~40%，主体是堆比较与额外拷贝，非带宽
  分块版局部性更好（chunk 落缓存 + 顺序归并），但被多做的活抵消
  k 效应：缓存内 k=16 明显更慢（1.19×，堆深翻倍）；大 N 反超为 1 次迭代下的待复核异常（⚠️）
  外部排序的意义在"内存装不下"时的可行性，其计算代价 ~+14%~40% 是固有成本
```

---

## 3. 综合结论

### 3.1 核心发现排名

| # | 发现 | 证据 | 强度 |
|---|------|------|------|
| 1 | 一次性 std::sort 恒为最优，分块+归并固有开销 14%~40% | 4 组对照全部慢于基线（0.72~0.86×），k=4@1e7 最慢 0.75× | 🟢 强 |
| 2 | 开销主体是比较/堆操作而非带宽 | 额外流量 ~160 MB ≈ 16 ms ≪ 实测 +192~280 ms | 🟡 中（推算） |
| 3 | k 越大归并堆越深：缓存内（N=1e6）k=16 比 k=4 慢 1.19× | 108 vs 90.4 ms，归并比较数翻倍（n·log₂k） | 🟢 强（但仅 4~5 次迭代） |
| 4 | N=1e7 时 k=16 反超 k=4（0.92×），与 O(n·log k) 预期相悖 | 1041 vs 1129 ms，各仅 1 次迭代，Load 2.29，CPU>Time 倒挂 | 🟠 异常，待重跑复核 |
| 5 | 分块版缓存局部性更优却仍更慢：多做的活 > 局部性收益 | 对比全排每层 40 MB 流式扫描 vs chunk 全落 L3 + 顺序归并 | 🟡 中（机制推断） |

### 3.2 最佳实践

- **内存装得下，永远直接 `std::sort`；外部排序只为"数据 > 内存"而存在**，其纯计算代价约 +14%~40%（本实验量化），真实场景中此代价多被磁盘 I/O 主导、可忽略，但内存版实验揭示的比较/堆开销正是落盘版里两阶段优化（减少归并比较、合并写回）的着力点；
- **归并路数 k 的选择要与缓存层次对齐**：k 过大 → 堆深 log₂k 增长；真实外部排序中 k 还受文件句柄数与随机 I/O 成本限制，通常取 8~64 并用"败者树/替换选择"降低比较开销；
- **多路归并的实现细节**：输出缓冲 `reserve(n)` 防重分配；堆中存 `(值, run 索引)` 以支持懒惰式每元素一次 pop+push（本例已实现）；
- **迭代次数 < 5 的 benchmark 结论先质疑**：min_time 至少 1 s 或固定多次迭代取中位数；WSL2 下频率波动大，只信同批次相对比值，反常数据标注并重跑复核。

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
Load Average: 2.29, 1.50, 0.69
```

### 完整 Benchmark 输出

```
2026-08-16T14:08:02+08:00
Running build/benchmark/9_external_sort_test/external_sort_benchmark
Run on (12 X 2611.21 MHz CPU s)
CPU Caches:
  L1 Data 48 KiB (x6)
  L1 Instruction 32 KiB (x6)
  L2 Unified 1280 KiB (x6)
  L3 Unified 12288 KiB (x1)
Load Average: 2.29, 1.50, 0.69
-----------------------------------------------------------------
Benchmark                       Time             CPU   Iterations
-----------------------------------------------------------------
BM_sort_full/1000000         77.3 ms         81.8 ms            5
BM_sort_full/10000000         849 ms          898 ms            1
BM_chunked/1000000/4         90.4 ms         90.4 ms            5
BM_chunked/1000000/16         108 ms          108 ms            4
BM_chunked/10000000/4        1129 ms         1129 ms            1
BM_chunked/10000000/16       1041 ms         1080 ms            1
```

---

*报告基于 `benchmark/9_external_sort_test/` 实际 benchmark 运行数据生成（WSL2 Ubuntu 22.04 + g++ 11.4，12 逻辑核 i7-1255U）。*
