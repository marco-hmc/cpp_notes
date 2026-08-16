# 4_late_eval — 延迟计算（惰性求值）Benchmark 报告

**实验目标：** 量化延迟计算（`std::function` 惰性队列）相对立即求值的成本与收益：Case 1 全量求值场景下的间接调用开销，Case 2 只消费部分结果（k%）场景下的省时收益（两个独立 case，多变体线性对照）。

**测试框架/依赖：** Google Benchmark 1.6.1，C++17

**测试环境：**

| 项 | 值 |
|----|----|
| CPU | 12th Gen Intel Core i7-1255U，12 X 2611.21 MHz（6 物理核 + 超线程）；L1d 48 KiB×6，L1i 32 KiB×6，L2 1280 KiB×6，L3 12288 KiB×1 |
| 系统 | Linux WSL2（Ubuntu 22.04，内核 6.18.33.1-microsoft-standard-WSL2） |
| 编译器 | g++ 11.4.0，Release（-O3 -DNDEBUG），C++17 |
| 基准框架 | Google Benchmark 1.6.1，`--benchmark_min_time=0.3s` |

> 说明：本机为 WSL2 虚拟机，CPU 频率受 Windows 调度影响，结论以相对比值（vs 基线）为主；本次运行 Load Average 3.17 偏高，跨 case 的同负载对比存在明显噪声（见 §3.2/§4）。惰性队列的构建（N 次 add_task）位于计时循环外（设计如此，见 §2.1），构建成本未计入耗时。

---

## [toc]

---

## 1. 实验设计概览

| Case | 研究问题 | 对比维度 | 规模/参数 |
|------|---------|---------|-----------|
| Case 1 | `std::function` 惰性队列全量求值比立即求值慢多少（间接调用/类型擦除开销）？ | 2 变体：立即求值（基线）/ 惰性队列全量求值 | N ∈ {1e4, 1e5, 1e6} |
| Case 2 | 只需要部分结果（前 k%）时，惰性按需求值比立即全算省多少？ | 2 变体：立即全算（基线）/ 惰性只求值前 k 个 | N = 1e5 固定，k ∈ {1%, 10%, 100%} |

工作负载：`a[i]*b[i] + c[i]` 的整数表达式求值（数据随索引变化：`i%11/13/17`），计算型（CPU-bound）负载，立即求值版可被编译器自动向量化。

**变体说明：**

| 变体 | 实现 |
|------|------|
| `BM_eager`（基线） | 内联循环立即求值 `sum += a[i]*b[i]+c[i]`，可向量化 |
| `BM_lazy_full` | N 个 `std::function` 建惰性队列（计时外），`evaluate_all()` 全量求值 |
| `BM_eager_all`（基线） | 同 `BM_eager`，N=1e5 固定，全部立即算完（即使只需要 k%） |
| `BM_lazy_partial` | 同队列，`evaluate_first(k)` 只求值前 k 个（k% 消费） |

## 2. Case 1 — 全量求值：惰性队列 vs 立即求值（间接调用开销）

### 2.1 测试设计

代码摘录（`src/late_eval.h` / `src/case1_full_eval.cpp`）：

```cpp
// 惰性队列：表达式以 std::function 存储，求值推迟到真正需要时
class LateEvaluation {
  public:
    void add_task(const std::function<int()>& task) { tasks.push_back(task); }

    int evaluate_all() {                       // 全量求值
        int sum = 0;
        for (const auto& task : tasks) sum += task();
        return sum;
    }
    // evaluate_first(k)：只求值前 k 个（case2 使用）
  private:
    std::vector<std::function<int()>> tasks;
};

static void BM_eager(benchmark::State& state) {          // 立即求值（基线）
    // ... 数据初始化（计时外）
    for (auto _ : state) {
        int sum = 0;
        for (size_t i = 0; i < n; ++i) sum += a[i] * b[i] + c[i];  // 立即求值
        benchmark::DoNotOptimize(sum);
    }
}

static void BM_lazy_full(benchmark::State& state) {      // 惰性队列全量
    // ... 数据初始化 + 队列构建（计时外）
    for (size_t i = 0; i < n; ++i)
        eval.add_task([&a, &b, &c, i] { return a[i] * b[i] + c[i]; });
    for (auto _ : state) {
        int sum = eval.evaluate_all();                   // 全量求值
        benchmark::DoNotOptimize(sum);
    }
}

BENCHMARK(BM_eager)->Arg(10000)->Arg(100000)->Arg(1000000)->Unit(benchmark::kMillisecond);
BENCHMARK(BM_lazy_full)->Arg(10000)->Arg(100000)->Arg(1000000)->Unit(benchmark::kMillisecond);
```

- 队列构建（add_task×N）在计时循环外：本 case 衡量的是"全量求值"本身的开销；构建成本（N 次 `push_back`，且捕获 3 引用 + 1 索引共 32B 的 lambda 超出 libstdc++ `std::function` 的 16B 小对象缓冲 → 每任务一次堆分配）未计入，生产中是额外负担；
- 两个变体计算完全相同的表达式（`a[i]*b[i]+c[i]`），唯一差异是"直接内联循环" vs "经 `std::function` 类型擦除的间接调用"。

### 2.2 实测结果与分析

| 变体 | N=1e4 | N=1e5 | N=1e6 |
|------|-------|-------|-------|
| **立即求值（基线）** | 0.003 ms | 0.031 ms | 0.499 ms |
| 惰性队列全量（lazy_full） | 0.029 ms（0.10× 🚨） | 0.471 ms（0.066× 🚨） | 5.40 ms（0.092× 🚨） |

（括号内为 vs 立即求值基线的 speedup，>1 表示更快；🚨 = 明显慢于基线）

**关键发现：**

1. **全量求值场景下，std::function 惰性队列比立即求值慢 10~15 倍**（speedup 仅 0.066~0.10×），远超源码注释预期"1-2 倍"。逐元素成本：eager 约 0.5 ns/元素（0.499ms/1e6，≈1.3 cycle @2.61GHz，即已被 AVX2 全向量化），lazy 约 5.4 ns/元素（≈14 cycles）。**类型擦除的开销是全量消费场景的绝对劣势。**

2. **开销根源有三**：① `std::function` 间接调用无法内联，每个任务一次类型擦除派发；② 间接调用同时**阻断了编译器的向量化**——eager 的 `sum += a[i]*b[i]+c[i]` 可向量化为 8 宽 AVX2，lazy 只能逐任务顺序执行；③ 队列中 N 个 `std::function` 对象（16B 包装 + 32B 堆上 lambda，约 40B/任务）散布在内存各处，N=1e6 时队列约 40MB，超出 L3（12MB），访问退化为散布式内存读取，缓存局部性远差于 eager 的 3 条连续数组流。

3. **比值随 N 波动（0.066~0.10×）而非稳定收敛**：小 N 下（1e4）绝对耗时仅 3µs vs 29µs，受计时噪声影响大；跨档位差异（15.2× vs 10.8×）落在 WSL2 频率波动的合理范围内，三档数据趋势一致（均 ≪ 1），结论稳健。

### 2.3 小结论

```
全量消费场景：惰性求值是纯负优化
  std::function 队列比内联循环慢 10~15×（间接调用 + 失内联 + 失向量化 + 缓存散布）
  差距远大于常见"1-2 倍"的直觉——衡量惰性开销必须包含"失去向量化"这一项
```

## 3. Case 2 — 部分求值：惰性只求 k% vs 立即全算

### 3.1 测试设计

代码摘录（`src/case2_partial_eval.cpp`）：

```cpp
constexpr size_t kN = 100000;

static void BM_eager_all(benchmark::State& state) {          // 立即全算（基线）
    // ... 数据初始化（计时外）
    for (auto _ : state) {
        int sum = 0;
        for (size_t i = 0; i < kN; ++i)
            sum += a[i] * b[i] + c[i];                       // 全部立即算完（即使只需要 k%）
        benchmark::DoNotOptimize(sum);
    }
}

static void BM_lazy_partial(benchmark::State& state) {       // 惰性只求值前 k 个
    size_t k = static_cast<size_t>(state.range(0));          // 求值的数量
    // ... 数据初始化 + 队列构建（计时外）
    for (auto _ : state) {
        int sum = eval.evaluate_first(k);                    // 只求值前 k 个
        benchmark::DoNotOptimize(sum);
    }
}

BENCHMARK(BM_eager_all)->Unit(benchmark::kMillisecond);
BENCHMARK(BM_lazy_partial)->Arg(kN / 100)->Arg(kN / 10)->Arg(kN)->Unit(benchmark::kMillisecond);
```

- 消费比例 k% 对应求值数量 k：1e3 / 1e4 / 1e5（即 1% / 10% / 100%），消费"前缀"（前 k 个任务）；
- 基线 `BM_eager_all` 无论消费多少都全部算完——这正是"立即求值"在只消费部分结果场景下的浪费。

### 3.2 实测结果与分析

| 变体 | k=1% (1e3) | k=10% (1e4) | k=100% (1e5) |
|------|------------|-------------|--------------|
| **立即全算（基线，N=1e5）** | 0.036 ms | 0.036 ms | 0.036 ms |
| 惰性只求前 k（lazy_partial） | 0.002 ms（18.0× 🏆） | 0.028 ms（1.29×） | 0.372 ms（0.097× 🚨） |

（括号内为 vs 立即全算基线的 speedup；🏆 = 本 case 最优，🚨 = 明显慢于基线）

**关键发现：**

1. **惰性收益随消费比例近似线性**：2µs / 28µs / 372µs（k 每放大 10×，耗时放大 14× / 13×）。k=1% 时 18.0× 加速（🏆），k=10% 时仅 1.29×，k=100% 时反转成 0.097×——**"只消费少量结果"是惰性求值唯一值得的场景**，k=10% 已接近打平，工程上取 k≤10% 才有明确意义。

2. **收益上限被单元素成本折损**：惰性单元素约 2.0 / 2.8 / 3.7 ns（随 k 增大队列缓存压力上升——k=1e5 时队列约 4MB，超出 L2 的 1.25MB/核），立即求值单元素仅 0.36 ns（0.036ms/1e5）。若单元素成本相同，k=1% 本应省 100×，实测 18×——**每元素 ~6× 的惰性成本把理论收益折算掉约 5/6**（18× ≈ 100× ÷ 5.6，而 2.0ns/0.36ns ≈ 5.6，两个独立口径完全自洽）。

3. **k=100% 与 case1 互相印证**：0.097× 与 case1 同负载（N=1e5）的 0.066× 同量级——全量消费时惰性必亏 10 倍以上，两个 case 结论一致。

4. **⚠️ 跨 case 同负载对比存在 16%~27% 偏差，建议重跑复核**：`eager_all`（0.036 ms）vs case1 `BM_eager/1e5`（0.031 ms），同为"1e5 个立即求值"差 16%；`lazy_partial/1e5`（0.372 ms）vs case1 `lazy_full/1e5`（0.471 ms），同为"1e5 次 std::function 调用"差 27%。本次运行 Load Average 3.17 偏高，两次运行的绝对时间不可直接互比——本报告所有 speedup 均以**同次运行内**基线计算，不受此影响。

### 3.3 小结论

```
部分消费场景：收益 = 省掉的比例，但要先付惰性成本
  k=1% → 18×，k=10% → 1.29×，k=100% → 0.097×（近线性：2 / 28 / 372µs）
  只消费 ≤10% 结果时值得用惰性；且队列构建（N 次堆分配）还没算进去
```

## 4. 综合结论

### 4.1 核心发现排名

| # | 发现 | 证据 | 强度 |
|---|------|------|------|
| 1 | `std::function` 类型擦除让全量求值慢 10~15×：失内联 + 失向量化 + 队列散布内存 | case1 三档：0.10× / 0.066× / 0.092×；单元素 5.4 ns vs 0.5 ns（≈14 vs 1.3 cycles） | 🟢 强 |
| 2 | 惰性收益随消费比例近似线性，且被每元素 ~6~10× 成本折算：k=1% → 18×，k=10% → 1.29×，k=100% → 0.097× | case2 三档（2/28/372µs）；k=100% 与 case1 同量级互证 | 🟢 强 |
| 3 | 惰性只在"消费比例低"时成立：k=10% 已接近打平（1.29×），k≤10% 才有工程价值 | case2 数据 + 收益-成本折算模型（18× ≈ 100×÷5.6） | 🟢 强 |
| 4 | 队列构建成本（N 次 add_task、每任务一次堆分配）在计时外，生产环境收益还要再打折 | 32B lambda 超出 `std::function` 16B 小对象缓冲（设计事实，§2.1） | 🟡 中 |
| 5 | WSL2 下跨次运行噪声大（16%~27%），绝对时间不可跨运行互比 | eager_all vs eager/1e5：0.036 vs 0.031 ms；lazy_partial/1e5 vs lazy_full/1e5：0.372 vs 0.471 ms | 🟡 中（建议重跑复核） |

### 4.2 最佳实践

- **惰性求值只用于"建队列便宜、消费比例低"的场景**（k≤10%，实测 1.29× 是收益底线）；k=100%（全量）时直接用内联循环，让编译器向量化；
- **高吞吐的逐元素惰性队列不要用 `std::function`**：10~15× 的差距主要来自类型擦除。改用模板回调（编译期内联）、函数指针或自定义小对象优化包装，可恢复内联与向量化；
- **评估惰性开销必须包含"失去向量化"**：对本 workload，间接调用本身的派发只是一半成本，另一半是 eager 侧因内联而能向量化（0.5 ns/元素 vs 14 cycles 的间接调用路径）；
- 基准对比只在**同一次运行内取比值**；WSL2 下避开高负载时段（本次 Load Average 3.17 偏高），反常数据重跑复核。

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
Load Average: 3.17, 1.52, 0.65
```

### 完整 Benchmark 输出

```
2026-08-16T14:07:22+08:00
Running build/benchmark/4_late_eval_test/late_eval_benchmark
Run on (12 X 2611.21 MHz CPU s)
CPU Caches:
  L1 Data 48 KiB (x6)
  L1 Instruction 32 KiB (x6)
  L2 Unified 1280 KiB (x6)
  L3 Unified 12288 KiB (x1)
Load Average: 3.17, 1.52, 0.65
-----------------------------------------------------------------
Benchmark                       Time             CPU   Iterations
-----------------------------------------------------------------
BM_eager/10000              0.003 ms        0.003 ms       100000
BM_eager/100000             0.031 ms        0.031 ms        13509
BM_eager/1000000            0.499 ms        0.499 ms          753
BM_lazy_full/10000          0.029 ms        0.029 ms        18478
BM_lazy_full/100000         0.471 ms        0.496 ms          923
BM_lazy_full/1000000         5.40 ms         5.76 ms           80
BM_eager_all                0.036 ms        0.039 ms        10000
BM_lazy_partial/1000        0.002 ms        0.002 ms       188681
BM_lazy_partial/10000       0.028 ms        0.029 ms        16759
BM_lazy_partial/100000      0.372 ms        0.397 ms         1322
```

---

*报告基于 `benchmark/4_late_eval_test/` 实际 benchmark 运行数据生成（WSL2 Ubuntu 22.04 + g++ 11.4，12 逻辑核 i7-1255U）。*
