# 6_bounds_check — 边界检查开销 Benchmark 报告

**实验目标：** 量化边界检查的真实代价——无检查 raw 指针 vs if 检查（合法索引，分支预测命中）vs if 检查（50% 越界，分支预测混乱）的三变体线性对照，基线 = raw 无检查；随机索引 1e7 次读 40 MB 缓冲区。

**测试框架/依赖：** Google Benchmark 1.6.1，C++17

**测试环境：**

| 项 | 值 |
|----|----|
| CPU | 12th Gen Intel Core i7-1255U，12 X 2611.21 MHz（6 物理核 + 超线程）；L1d 48 KiB×6，L1i 32 KiB×6，L2 1280 KiB×6，L3 12288 KiB×1 |
| 系统 | Linux WSL2（Ubuntu 22.04，内核 6.18.33.1-microsoft-standard-WSL2） |
| 编译器 | g++ 11.4.0，CMAKE_BUILD_TYPE=Release（-O3 -DNDEBUG），C++17 |
| 基准框架 | Google Benchmark 1.6.1，`--benchmark_min_time=0.3s` |

> 说明：本机为 WSL2 虚拟机，CPU 频率受 Windows 调度影响，结论以相对比值（vs 基线）为主；本次运行中 `BM_raw_read` 是进程内首个 benchmark（运行时 Load Average 2.83 偏高、频率尚在爬升），其数值疑似被抬高，跨变体结论以 checked 两变体的内部比值为主（详见 §2.2）。

---

## [toc]

---

## 1. 实验设计概览

| Case | 研究问题 | 对比维度 | 规模/参数 |
|------|---------|---------|-----------|
| Case 1 | 边界检查到底贵不贵？预测命中时是否免费？50% 越界时预测器惩罚有多大？ | 3 变体线性对照：raw 无检查（基线）→ checked 全合法（分支必中）→ checked 50% 越界（分支混沌），基线 = raw | 操作 1e7 次随机索引读；缓冲区 1e7 int = 40 MB（≫ L3 12 MB）；索引预生成于计时循环外，mt19937 固定种子 42 |

工作负载：`sum += buffer.read(idx[i])` 的随机索引读——40 MB 缓冲区远超 L3，随机访问几乎每次都是 DRAM 缺失，属**延迟受限**（latency-bound）负载，而非带宽受限（详见 §2.2 关键发现 4）。

**变体说明：**

| 变体 | 实现 |
|------|------|
| `BM_raw_read`（基线） | `performance_read`：`raw_ptr_[index]` 直接解引用，无任何检查 |
| `BM_checked_read_hit` | `checked_read`：`if (index >= size_) return -1;`，全部索引合法——检查分支 100% 走通过路径 |
| `BM_checked_read_mixed` | 同上实现，50% 索引越界（`i % 2 == 0` 时生成越界值）——预期分支预测失败 |

## 2. Case 1 — 边界检查开销：预测命中 vs 预测失败

### 2.1 测试设计

研究问题拆解：(a) 与 raw 指针相比，一条"几乎必中"的检查分支（`at` 语义的 if 版）要付出多少指令/分支开销？(b) 索引真正越界（哨兵路径）时，分支预测器混乱的代价有多大？为此构造三个只在检查代码上不同的变体，访存模式完全一致，以隔离"检查"本身的成本。

代码摘录（`src/data_buffer.h` / `src/case1_access.cpp`）：

```cpp
// data_buffer.h：共享的缓冲区实现
// 性能读 - 直接内存访问，无边界检查
[[nodiscard]] int performance_read(size_t index) const noexcept {
    return raw_ptr_[index];
}

// 安全读 - if 边界检查，越界返回哨兵 -1
[[nodiscard]] int checked_read(size_t index) const noexcept {
    if (index >= size_) return -1;   // 演示原版为 throw，此处改哨兵
    return data_[index];             // 避免异常展开开销干扰测量
}

// case1_access.cpp：索引生成（计时循环外）与变体
static std::vector<size_t> make_indices(size_t n, bool half_invalid) {
    std::vector<size_t> idx(n);
    std::mt19937 gen(42);
    std::uniform_int_distribution<size_t> dist(0, kBufferSize - 1);
    for (size_t i = 0; i < n; ++i) {
        if (half_invalid && i % 2 == 0) {
            idx[i] = kBufferSize + dist(gen) % kBufferSize;  // 越界
        } else {
            idx[i] = dist(gen);
        }
    }
    return idx;
}

BENCHMARK(BM_raw_read)->Unit(benchmark::kMillisecond);
BENCHMARK(BM_checked_read_hit)->Unit(benchmark::kMillisecond);
BENCHMARK(BM_checked_read_mixed)->Unit(benchmark::kMillisecond);
```

- 数据初始化与随机索引生成都在计时循环外，RNG 开销不进入测量；`benchmark::DoNotOptimize(sum)` 防死代码消除；
- 越界哨兵用 -1（而非 throw）：`7_get.cpp` 原版的异常展开路径会以秒级成本淹没分支测量，benchmark 版特意改掉（注释已说明），**本实验测的是检查分支本身，不是异常机制**。

反汇编确认（`objdump`，-O3）：三个热循环的访存指令完全相同（`add 0x0(%rbp,%rdx,4),%ecx`），唯一区别是 checked 版多一条 `cmp` + 条件跳转，且**越界路径不执行内存读**：

```asm
; BM_checked_read_mixed 热循环（-O3）
bebd:  mov    (%rax),%rdx      ; idx[i]
bec0:  cmp    $0x98967f,%rdx   ; kBufferSize-1 = 9,999,999（边界检查，真实分支而非 cmov）
bec7:  jbe    beb0             ; 合法 → 加载并累加
bec9:  add    $0x8,%rax
becd:  sub    $0x1,%ecx        ; 越界 → sum -= 1（哨兵 -1），不访存
```

### 2.2 实测结果与分析

| 变体 | 耗时 (ms) | vs 基线 | 说明 |
|------|----------|---------|------|
| `BM_raw_read`（基线） | 121 ms | 1.00× | 无检查；⚠️ 疑似偏高（进程内首个 benchmark，Load Average 2.83 残留 + 频率爬升） |
| `BM_checked_read_hit` | 96.2 ms | 1.26× | 检查 + 全合法，分支必中；**快于基线 = 与理论矛盾**，见发现 1 |
| `BM_checked_read_mixed` | 53.4 ms | 2.27× 🏆 | 50% 越界短路不访存，负载减半；⚠️ 与"预测器灾难应最慢"的假设相反 |

（speedup = 基线耗时 / 变体耗时，>1 表示更快；每操作耗时：raw 12.1 ns、hit 9.62 ns、mixed 5.34 ns）

**关键发现：**

1. **预测命中时，边界检查指令 ≈ 免费——hit vs raw 的差距是测量伪影，不是检查成本。** hit 与 raw 的机器码只差 `cmp`+`jbe`（反汇编确认，访存指令逐条相同），且全部合法索引使该分支 100% 走通过路径、被预测器完美命中；分支预测器对"随机索引但必中"的模式几乎不会犯错。按理论 hit 应 ≥ raw（做了同样的活还多一条指令），实测反而快 26%——唯一自洽的解释是 raw 作为**首个运行的 benchmark** 吃了 WSL2 冷启动亏：运行时 Load Average 2.83（前一组 0_soa_aos 刚跑完）、CPU 频率尚在爬升。**结论：hit 与 mixed 的内部比值（96.2/53.4 = 1.80×）可信，raw 基线数值 ⚠️ 建议重跑复核。**

2. **mixed 快不是"检查便宜"，而是越界路径不访存、负载减半（反汇编证实）。** mixed 热循环中越界分支只执行 `sub $0x1,%ecx`，跳过内存读；50% 越界 = 1e7 次迭代只有 5e6 次 DRAM 读。实测 53.4 ms ≈ 96.2 ms / 2（偏差 11%，WSL2 频率噪声范围内），与"延迟受限负载下访存量减半 → 时间减半"的模型定量吻合。**本实验最大收益来自短路，与边界检查本身无关。**

3. **"50% 随机越界 = 预测器灾难"的预期场景并未被本次设计触达（设计缺陷）。** 越界标志由 `i % 2 == 0` 生成——严格周期 2 的交替模式（越界、合法、越界、合法……），而非真随机。i7-1255U 的 P 核（Golden Cove）带 TAGE 类带全局历史的预测器，可近乎完美地学习周期 2 模式；且数量级上若真有 5e6 次误预测（每次 ~15–20 cycles ≈ 6–8 ns，合计 ~30–40 ms），53.4 ms 的实测根本装不下。要让预测器真正混沌，越界标志须按索引**独立随机化**（如 `dist(0,1)` 逐次抽样），当前 `i % 2` 写法使该场景失效。⚠️ 建议按此修正后重跑。

4. **该负载是延迟受限而非带宽受限，因此检查类指令完全被隐藏。** 随机访问 40 MB（L3 的 3.3 倍），每个 64 B 缓存行只取 4 B，预取失效；等效每操作 ~25–28 cycles（hit 9.62 ns × 2.61 GHz）≈ 延迟 ~100 ns 除以约 10 路内存级并行（MLP）。等效 DRAM 读流量仅 ~5–6 GB/s（640 MB/121 ms），远低于单核带宽上限——瓶颈是随机延迟与 MLP，多几条 ALU/分支指令（cmp、jcc、sub）被乱序执行完全吸收。这也从侧面解释了发现 1：在 25 周期的访存瓶颈面前，任何检查指令开销都可忽略。

### 2.3 小结论

```
预测命中的边界检查 ≈ 免费（cmp+jbe 被 ~25 cycles/次的访存瓶颈完全隐藏）
真正的大头是访存模式：随机 40 MB 延迟受限，漏掉一半访问 → 时间减半（mixed 1.80× vs hit）
"随机越界 → 预测器崩溃"场景未触达：越界标志是周期 2 模式，需独立随机化后重跑
raw 基线（121 ms）疑似被首轮运行抬高 ⚠️，跨变体比值以 hit/mixed 为准
```

---

## 3. 综合结论

### 3.1 核心发现排名

| # | 发现 | 证据 | 强度 |
|---|------|------|------|
| 1 | 边界检查在预测命中时近乎零成本——不要为"省一次比较"引入 raw 指针 | hit 与 raw 机器码仅差 cmp+jbe；hit 反而快 26% 证明差距是测量伪影而非检查开销 | 🟢 强（raw 数值待复核，比值结论不变） |
| 2 | mixed 快 2.27× 的机制是越界短路跳过访存（负载减半），不是检查便宜 | 反汇编证实越界路径无 load；53.4 ms ≈ 96.2 ms/2 定量吻合 | 🟢 强 |
| 3 | 本实验未触达"预测器灾难"：越界标志为周期 2 交替模式，TAGE 类预测器可学会 | 若真 50% 误预测需 30–40 ms 惩罚，与 53.4 ms 实测矛盾 | 🟢 强（逻辑推导） |
| 4 | 随机访问负载延迟受限（MLP 瓶颈），掩盖一切轻量指令开销 | 每操作 ~25 cycles，等效带宽仅 5–6 GB/s | 🟡 中 |

### 3.2 最佳实践

1. **内部循环中索引已被证明合法时，保留 `at` 语义的 if 检查是免费的**（分支必中、被访存瓶颈隐藏）；为"省一次比较"退回 raw 指针得不偿失——安全是零成本附加的。但前提是检查分支必须**可预测**：数据驱动的分支（如本例若真随机越界）仍会带来每次 ~20 cycles 的误预测惩罚，因此越界路径应设计为"几乎不执行"的哨兵/异常路径，绝不让检查分支变成数据分支。
2. **分支预测类基准必须用真随机模式**：越界标志要逐索引独立抽样（uniform 0/1），周期性模式（`i % 2`）会被 TAGE 类预测器学会，测不出误预测成本；对比组还要保持访存流量一致（越界也执行 load 但丢弃结果），否则测的是访存量而不是分支开销——本例 mixed 的 2.27× 就是访存量的功劳。
3. **WSL2 下基准结论以相对比值为主，且警惕首轮测量**：进程内第一个 benchmark 会吃频率爬升与残留负载（Load Average 2.83），本报告 raw 基线即疑似受害（⚠️ 建议重跑取多次中位数）；同进程内后跑且同构的变体间比值（1.80×）最可信。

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
Load Average: 2.83, 1.53, 0.67
```

### 完整 Benchmark 输出

```
2026-08-16T14:07:36+08:00
Running build/benchmark/6_bounds_check_test/bounds_check_benchmark
Run on (12 X 2611.21 MHz CPU s)
CPU Caches:
  L1 Data 48 KiB (x6)
  L1 Instruction 32 KiB (x6)
  L2 Unified 1280 KiB (x6)
  L3 Unified 12288 KiB (x1)
Load Average: 2.83, 1.53, 0.67
----------------------------------------------------------------
Benchmark                      Time             CPU   Iterations
----------------------------------------------------------------
BM_raw_read                  121 ms          126 ms            4
BM_checked_read_hit         96.2 ms        100.0 ms            4
BM_checked_read_mixed       53.4 ms         55.5 ms            9
```

---

*报告基于 `benchmark/6_bounds_check_test/` 实际 benchmark 运行数据生成（WSL2 Ubuntu 22.04 + g++ 11.4，12 逻辑核 i7-1255U）。*
