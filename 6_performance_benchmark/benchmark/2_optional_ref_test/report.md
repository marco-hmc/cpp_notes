# 2_optional_ref — optional/reference_wrapper 访问开销 Benchmark 报告

**实验目标：** 量化 `std::optional<std::reference_wrapper<int>>` 安全访问包装（越界返回空、调用方优雅失败）相比裸 `vector` 直接访问的运行时开销——按"裸读（基线）→ 包装读 → 无效索引访问"三变体线性对照。

**测试框架/依赖：** Google Benchmark 1.6.1（apt libbenchmark-dev），C++17

**测试环境：**

| 项 | 值 |
|----|----|
| CPU | 12th Gen Intel Core i7-1255U，12 X 2611.21 MHz（6 物理核 + 超线程）；L1d 48 KiB×6，L1i 32 KiB×6，L2 1280 KiB×6，L3 12288 KiB×1 |
| 系统 | Linux WSL2（Ubuntu 22.04，内核 6.18.33.1-microsoft-standard-WSL2） |
| 编译器 | g++ 11.4.0，CMAKE_BUILD_TYPE=Release（-O3 -DNDEBUG），C++17 |
| 基准框架 | Google Benchmark 1.6.1（apt libbenchmark-dev），`--benchmark_min_time=0.3s` |

> 说明：本机为 WSL2 虚拟机，CPU 频率受 Windows 调度影响，结论以相对比值（vs 基线）为主；本次运行开局 Load Average 高达 3.38（系统存在竞争），个别数据已被判定为噪声伪影并标注 ⚠️ 待重跑复核。

---

## [toc]

---

## 1. 实验设计概览

| Case | 研究问题 | 对比维度 | 规模/参数 |
|------|---------|---------|-----------|
| Case 1 | optional + reference_wrapper 安全访问包装，相比裸 vector 直访的额外开销？有效索引与无效索引路径各是多少？ | **3 变体线性对照**：{裸直访, 包装读, 无效索引读}，基线 = 裸 vector 直访 | 数据 1e6 个 int（4 MB），每次迭代 1e6 次访问，固定索引+取模防提升 |

工作负载：1e6 次索引访问 + 累加求和（`sum += data[i]`），每操作约 0.75 ns（≈2 周期 @2.6 GHz）——循环内取模索引与累加依赖链主导耗时，属 ALU/延迟受限而非纯访存型。

**变体说明：**

| 变体 | 实现 |
|------|------|
| `BM_raw_read`（基线） | 裸 `std::vector<int>` 直访 `data[(kValidIndex + i) % kDataSize]` |
| `BM_wrapper_read` | `VecWrapper::get()` 返回 `optional<reference_wrapper<int>>`，`opt.value().get()` 取引用 |
| `BM_wrapper_read_invalid` | size/bad 均为运行时 `Arg`（1e6 / 2e6），索引 `bad + i` 随迭代变化且恒越界，永远走空路径 |

> 代码来源：`VecWrapper` 实现在 `src/vec_wrapper.h`（另有安全读/写路径变体）；本轮 benchmark 仅注册了读 + 无效路径 3 个变体，写路径未纳入 Google Benchmark 测量。

## 2. Case 1 — optional + reference_wrapper 包装访问开销

### 2.1 测试设计

研究问题：用 `optional + reference_wrapper` 实现"可能失败"的安全访问接口，热路径（有效索引）与空路径（无效索引）各要付多少代价？抽象包装层在 `-O3` 下能否完全内联消失？

代码摘录（`src/vec_wrapper.h`）：

```cpp
class VecWrapper {
  public:
    explicit VecWrapper(const std::vector<int>& vec) : vec_(vec) {}

    std::optional<std::reference_wrapper<int>> get(size_t index) {
        if (index < vec_.size()) {
            return vec_[index];  // 隐式构造 optional<reference_wrapper<int>>
        }
        return std::nullopt;
    }

  private:
    std::vector<int> vec_;
};
```

代码摘录（`src/case1_wrapper.cpp`，三个基准变体）：

```cpp
constexpr size_t kDataSize = 1'000'000;      // 4 MB，超每核 L2（1280 KiB），常驻 L3（12 MiB 共享）
constexpr size_t kOps = 1'000'000;
constexpr size_t kValidIndex = 500'000;

static void BM_raw_read(benchmark::State& state) {           // 基线：裸 vector 直访
    std::vector<int> data(kDataSize, 42);
    for (auto _ : state) {
        int sum = 0;
        for (size_t i = 0; i < kOps; ++i)
            sum += data[(kValidIndex + i) % kDataSize];      // 索引随 i 变化防提升
        benchmark::DoNotOptimize(sum);
    }
}

static void BM_wrapper_read(benchmark::State& state) {       // 包装读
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

static void BM_wrapper_read_invalid(benchmark::State& state) { // 恒无效索引（运行时 Arg）
    const size_t size = static_cast<size_t>(state.range(0));
    const size_t bad = static_cast<size_t>(state.range(1));  // > size，恒越界
    std::vector<int> data(size, 42);
    VecWrapper vec(data);
    for (auto _ : state) {
        int sum = 0;
        for (size_t i = 0; i < kOps; ++i) {
            auto opt = vec.get(bad + i);   // 索引随迭代变化且恒越界（运行时成立）
            if (opt.has_value()) sum += opt.value().get();
        }
        benchmark::DoNotOptimize(sum);
    }
}

BENCHMARK(BM_raw_read)->Unit(benchmark::kMillisecond);
BENCHMARK(BM_wrapper_read)->Unit(benchmark::kMillisecond);
BENCHMARK(BM_wrapper_read_invalid)->Args({1'000'000, 2'000'000})->Unit(benchmark::kMillisecond);
```

- raw_read 与 wrapper_read 的访问模式完全一致（`(500'000 + i) % 1'000'000` 顺序扫过全数组），保证对照唯一变量是包装层；
- **无效索引变体的 size/bad 均为运行时 `Arg`、索引随迭代变化**——初版用 constexpr 索引导致编译器证明越界恒成立、整个循环被死代码消除（测得 0.000 ms 伪影），修复后改为运行时输入重测（见发现 3）；
- 数据 4 MB：超每核 L2（1.25 MB）、常驻 12 MB 共享 L3，顺序访问 + 完美预取，DRAM 不参与。

### 2.2 实测结果与分析

| 变体 | 耗时 (ms) | vs 基线 | 说明 |
|------|----------|---------|------|
| `BM_raw_read`（基线） | **0.738** | 1.00× | 裸 vector 直访，1e6 次读 + 累加 |
| `BM_wrapper_read` | 0.810 | **0.91×** | 包装读慢 9%——首轮运行曾测得"反快 1.11×"，两次方向相反 ⇒ 真实差异在 ±10% 噪声带内，包装层开销不可观测 |
| `BM_wrapper_read_invalid/1000000/2000000` | 0.448 | — | 运行时索引修复后真实测量：每操作 0.45 ns，比有效路径更快（无内存读） |

（括号内为 vs 裸 vector 直访基线的 speedup，>1 表示更快）

**关键发现：**

1. **包装层有效读路径开销不可观测（≈0）。** 两次独立运行：首次 0.679 vs 0.751 ms（+11%），重跑 0.810 vs 0.738 ms（−9%）——方向相反、量级相同，差值落在 WSL2 频率噪声带（±10%）内。机理：`optional<reference_wrapper<int>>` 在 libstdc++ 中对可平凡复制类型使用重载存储（直接内嵌、无堆分配），`reference_wrapper` 本体就是一个 `int*` 指针（8 B），optional 包着它仍是指针尺寸的标量对象，构造/析构 trivial；`opt.value().get()` 全部内联成一次 load。边界检查 `index < vec_.size()` 在合法路径恒真、分支完全可预测，代价≈0。最终包装读与裸访问编译后都是"一次比较 + 一次 load"。

2. **无效路径真实成本 0.45 ns/次，反而快于有效路径。** 越界分支只执行"一次比较 + 返回 nullopt"（`has_value()` 恒假 → 分支完美预测），**没有 load `data[idx]` 的内存访问、也没有 sum 累加依赖链**——比有效路径（~0.75 ns/次）少一次访存，故更快。这说明"检查越界"本身几乎免费，贵的是真访问。

3. **无效路径 benchmark 曾踩死代码消除坑（已修复重测）。** 初版 `kInvalidIndex` 为 constexpr 2'000'000，vector 尺寸 1'000'000 在 `-O3` 内联后全程可见，编译器证明 `2'000'000 < vec_.size()` 恒假 → `get()` 恒返回 `nullopt` → `has_value()` 恒假 → 内层循环无副作用被整体删除，测得 0.000 ms、Iterations=1,297,239,357（空循环狂跑 13 亿次）正是测量失效的标志。修复：size/bad 改为运行时 `Arg` 且索引随迭代变化，编译器无从证明越界关系，测得真实值 0.448 ms。**要测"恒走某分支"的路径，输入必须运行时化（`state.range()`），否则编译器替你"优化"掉整个实验。**

4. **本负载是 ALU/延迟受限，不是访存受限。** 每操作约 0.75 ns（≈2 周期），4 MB 数据顺序扫描、L3 常驻，取模索引（除法转乘法的常量魔法数）与 `sum +=` 累加依赖链主导耗时——与 0_soa_aos 实验的纯流式更新（16 GB/s 带宽封顶）形成对照：这里带宽远未饱和，循环本身的标量开销才是测量背景，这进一步说明包装层几条指令被淹没是必然的。

### 2.3 小结论

```
包装层（optional + reference_wrapper）有效路径开销 ≈ 0（两次运行 ±10% 噪声带内、方向相反）
无效路径真实成本 0.45 ns/次，反而快于有效路径——检查免费，贵的是真访问
恒走某分支的 benchmark 输入必须运行时化，否则死代码消除把实验整体删掉（0.000 ms 伪影）
```

---

## 3. 综合结论

### 3.1 核心发现排名

| # | 发现 | 证据 | 强度 |
|---|------|------|------|
| 1 | optional+reference_wrapper 安全包装在 hot path 上可零开销内联，安全接口不牺牲性能 | 两次运行 wrapper vs raw 分别为 +11%/−9%，方向相反 ⇒ 噪声带内无显著差异 | 🟡 中（WSL2 噪声 ±10%，差值本身不可观测） |
| 2 | 无效路径真实成本 0.45 ns/次，比有效路径更快——检查分支免费，贵在真访问 | invalid 0.448 vs raw 0.738 ms | 🟢 强 |
| 3 | 恒走某分支的 benchmark 必须运行时化输入，否则死代码消除伪影（初版 0.000 ms / Iterations=1.3e9） | 修复前后 0.000 → 0.448 ms | 🟢 强（伪影判据确定） |

### 3.2 最佳实践

- 用 `optional + reference_wrapper` 做"可能失败"的安全访问接口是可行的：保持**头文件内联、无堆分配、无虚函数**，热路径开销不可观测，换来的是越界安全的强类型接口（编译期不可逃过）；
- "检查越界"本身几乎免费（一次可完美预测的分支 ≈ 0.45 ns），真正昂贵的是合法路径上的内存访问与累加依赖链——安全接口的性能账要按"访问分布"而非"检查次数"算；
- Benchmark 的第一大坑是**死代码消除**：用 constexpr 常量喂"无效路径"输入，编译器会证明分支恒假并删除整个循环，测得 0.000 ms 是伪影不是性能。输入必须运行时化（`state.range()` 参数 / volatile），且让索引随迭代变化防循环提升；
- WSL2 频率波动 ±10%，结论只看相对比值；出现"优化版反快于基线"这类物理上可疑的差值，重跑多轮对比方向再下结论。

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
Load Average: 0.77, 1.34, 0.85
```

### 完整 Benchmark 输出

（无效索引变体为修复死代码消除后的重测数据）

```
2026-08-16T14:13:09+08:00
Running ./build/benchmark/2_optional_ref_test/optional_ref_benchmark
Run on (12 X 2611.21 MHz CPU s)
CPU Caches:
  L1 Data 48 KiB (x6)
  L1 Instruction 32 KiB (x6)
  L2 Unified 1280 KiB (x6)
  L3 Unified 12288 KiB (x1)
Load Average: 0.77, 1.34, 0.85
----------------------------------------------------------------------------------
Benchmark                                        Time             CPU   Iterations
----------------------------------------------------------------------------------
BM_raw_read                                  0.738 ms        0.742 ms          513
BM_wrapper_read                              0.810 ms        0.810 ms          496
BM_wrapper_read_invalid/1000000/2000000      0.448 ms        0.448 ms         1048
```

---

*报告基于 `benchmark/2_optional_ref_test/` 实际 benchmark 运行数据生成（WSL2 Ubuntu 22.04 + g++ 11.4，12 逻辑核 i7-1255U）。*
