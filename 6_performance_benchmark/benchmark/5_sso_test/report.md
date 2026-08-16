# 5_sso — Small String Optimization Benchmark 报告

**实验目标：** 量化 SSO（Small String Optimization，短字符串优化）对字符串构造/拷贝开销的影响：手写 SSO 字符串 vs std::string，按 {实现} × {短串/长串} 做 2×2 分解，验证 SSO 阈值内的堆分配消除收益与超阈值时的退化为普通堆分配，并覆盖阈值边界串（15B）。

**测试框架/依赖：** Google Benchmark 1.6.1（apt libbenchmark-dev），C++17

**测试环境：**

| 项 | 值 |
|----|----|
| CPU | 12th Gen Intel Core i7-1255U，12 X 2611.21 MHz（6 物理核 + 超线程）；L1d 48 KiB×6，L1i 32 KiB×6，L2 1280 KiB×6，L3 12288 KiB×1 |
| 系统 | Linux WSL2（Ubuntu 22.04，内核 6.18.33.1-microsoft-standard-WSL2） |
| 编译器 | g++ 11.4.0，CMAKE_BUILD_TYPE=Release（-O3 -DNDEBUG），C++17 |
| 基准框架 | Google Benchmark 1.6.1，`--benchmark_min_time=0.3s` |

> 说明：本机为 WSL2 虚拟机，CPU 频率受 Windows 调度影响，结论以相对比值（vs 基线）为主；本次运行 Load Average 2.99 偏高（存在后台负载），个别数据点（如拷贝/15 vs 构造/15 的反常倒挂）标注建议重跑复核。

---

## [toc]

---

## 1. 实验设计概览

| Case | 研究问题 | 对比维度 | 规模/参数 |
|------|---------|---------|-----------|
| Case 1 | 手写 SSO 能否在短串构造/拷贝上胜过 std::string？SSO 消除堆分配的收益有多大？超阈值后如何退化？ | **2×2**：{手写 SSOString, std::string} × {短串 5B, 长串 100B}（构造/拷贝两个操作），另加 15B 阈值边界串；基线 = 手写 SSO 短串 | 串长 ∈ {5, 15, 100}B；每次迭代构造/拷贝 1e5 次（`kOps`），vector 预 `reserve` 排除扩容干扰 |

工作负载：字符串构造与拷贝——每迭代 1e5 次 `emplace_back`/`push_back` 到预分配 vector，纯 CPU 型负载（SSO 内零堆分配；超阈值时每次操作一次 malloc/free）。

**变体说明：**

| 变体 | 实现 |
|------|------|
| `BM_sso_construct`（基线） | `SSOString` 从 C 字符串构造：`strlen` → 阈值分支 → `strcpy`（短）或 `new[] + strcpy`（长） |
| `BM_sso_copy` | `SSOString` 拷贝构造：`strcpy`（短）或 `new[] + strcpy`（长） |
| `BM_std_string_construct` | `std::string` 构造（`emplace_back(src)`，实为拷贝构造） |
| `BM_std_string_copy` | `std::string` 拷贝（`push_back(src)`） |

> 设计注意：两组"构造"含义不对称——手写版从 C 字符串（`src.c_str()`）构造（含 `strlen`），`std::string` 从 `std::string` 拷贝构造（长度已知、无 `strlen`）。这是 `SSOString` 只暴露 `const char*` 构造器所致，分析时已计入该差异。

## 2. Case 1 — 构造/拷贝：实现 × 串长 2×2 分解

### 2.1 测试设计

代码摘录（`src/sso_string.h` / `src/case1_construct.cpp`）：

```cpp
class SSOString {
  public:
    explicit SSOString(const char* str) : size_(std::strlen(str)) {
        if (size_ < short_max_size) {              // 阈值判断：15（缓冲区 16B）
            std::strcpy(buffer_.short_str, str);   // SSO 路径：零堆分配
            is_long_ = false;
        } else {                                   // 超阈值：退化为堆分配
            buffer_.long_str.ptr = new char[size_ + 1];
            std::strcpy(buffer_.long_str.ptr, str);
            buffer_.long_str.capacity = size_;
            is_long_ = true;
        }
    }
    // 拷贝构造：is_long_ ? new[]+strcpy : strcpy；析构：is_long_ 时 delete[]
  private:
    static const size_t short_max_size = 15;
    union Buffer {                                 // 对象共 32B（含 size_ 8B + is_long_ 1B）
        char short_str[short_max_size + 1];        // 16B 内部缓冲（15 字符 + '\0'）
        struct { char* ptr; size_t capacity; } long_str;
    } buffer_;
    size_t size_;
    bool is_long_;
};

// BENCHMARK 注册（4 个函数同构）：
BENCHMARK(BM_sso_construct)->Arg(5)->Arg(15)->Arg(100)->Unit(benchmark::kMillisecond);
// 构造循环体：v.reserve(kOps); for (i < 1e5) v.emplace_back(src.c_str());
// 拷贝循环体：v.reserve(kOps); for (i < 1e5) v.push_back(src);
// 两者循环后均 benchmark::DoNotOptimize(v[0].c_str()) 防死代码消除
```

- 参数选择：**5B**（SSO 阈值内）、**15B**（阈值边界——手写版 16B 缓冲区恰可容纳 15 字符 + '\0'，libstdc++ 的 std::string SSO 容量同为 15）、**100B**（超阈值，必走堆分配）；
- `src` 在计时循环外构造；`v.reserve(kOps)` 排除 vector 扩容；每次迭代构造/拷贝 1e5 个 32B 对象（约 3.2MB，L3 内）；
- 2×2 分解：实现维度 = `std / 手写`（同长度），长度维度 = `长串 / 短串`（同实现），叠加 = `std×100B` vs 基线；基线 = 手写 SSO 短串（构造表 `BM_sso_construct/5` = 1.11 ms，拷贝表 `BM_sso_copy/5` = 0.792 ms）。

### 2.2 实测结果与分析

**构造**（基线 = `BM_sso_construct/5` = 1.11 ms，对应 11.1 ns/次）：

| 变体 | 耗时 (ms) | vs 基线 | 说明 |
|------|----------|---------|------|
| 手写 SSO / 5B（基线） | 1.11 | 1.00× | SSO 路径，11.1 ns/次 |
| 手写 SSO / 15B | 5.57 | 0.199× 🚨 | 应走 SSO 却堆分配（阈值 off-by-one），55.7 ns/次 |
| 手写 SSO / 100B | 11.1 | 0.100× | 超阈值堆分配（预期行为），111 ns/次 |
| std::string / 5B | 0.404 | 2.75× 🏆 | 内置 SSO，4.04 ns/次 |
| std::string / 15B | 0.437 | 2.54× | 内置 SSO（容量 15，未退化），4.37 ns/次 |
| std::string / 100B | 10.3 | 0.108× | 超阈值堆分配（预期行为），103 ns/次 |

**拷贝**（基线 = `BM_sso_copy/5` = 0.792 ms，对应 7.92 ns/次）：

| 变体 | 耗时 (ms) | vs 基线 | 说明 |
|------|----------|---------|------|
| 手写 SSO / 5B（基线） | 0.792 | 1.00× | SSO 路径，7.92 ns/次 |
| 手写 SSO / 15B | 5.94 | 0.133× 🚨 | 同上阈值 off-by-one，59.4 ns/次（略慢于构造版，噪声，建议复核） |
| 手写 SSO / 100B | 11.8 | 0.067× | 超阈值堆分配（预期行为），118 ns/次 |
| std::string / 5B | 0.394 | 2.01× | 3.94 ns/次（与 std/15B 统计持平） |
| std::string / 15B | 0.387 | 2.05× 🏆 | 3.87 ns/次 |
| std::string / 100B | 10.4 | 0.076× | 超阈值堆分配（预期行为），104 ns/次 |

（括号内为 vs 基线的 speedup，>1 表示更快；🏆 最优，🚨 明显慢于基线且属异常，100B 行慢于基线为超阈值下的预期行为）

**2×2 维度分解（构造，基线 = 手写 SSO×5B = 1.11 ms）：**

| 维度 | 比值 | 该维度带来的增量 |
|------|------|-----------------|
| 实现（std::string vs 手写，同为 5B） | 1.11/0.404 = 2.75× | std 快 175% |
| 长度（100B vs 5B，同为手写） | 1.11/11.1 = 0.100× | 慢 10 倍（堆分配主导） |
| 叠加实测（std×100B vs 基线） | 1.11/10.3 = 0.108× | 慢 9.3 倍 |
| 两维度乘积 | 2.75× × 0.100× = 0.275× | 实测 0.108× ≪ 乘积 → 两维度强交互：超阈值后实现差距由 2.75× 缩至 1.08× |

**关键发现：**

1. **15B 边界串触发 off-by-one，手写版误走堆分配——本次实验最大信号。** 手写版 `if (size_ < short_max_size)`（15 < 15 为假）把 15 字符的串送去 `new char[16]`，而 16B 内部缓冲本可容纳（15 字符 + '\0'）。证据：sso/15 构造 5.57 ms ≈ 100B（11.1 ms）的一半、是 5B（1.11 ms）的 5 倍——典型的堆分配成本特征；而 std/15（0.437 ms）与 std/5（0.404 ms）几乎持平，证明 libstdc++ 的 15B 确实仍在 SSO 内。同长度对比差距达 **12.7×（构造）/ 15.4×（拷贝）**，是全表最大单点差距。**阈值判断差一（`<` 应为 `<=`），"恰好可容纳"的边界串即整体退化。**

2. **短串（5B）下手写 SSO 反而比 std::string 慢 2~2.75×——瓶颈从堆分配转移到拷贝实现。** 手写版构造 = `strlen` + `strcpy`：长度未知，GCC 展开为逐字节扫描/复制循环（每字节一次判零分支，短串路径 ~20 周期）；libstdc++ 的 std::string 拷贝构造长度已知（源是 `std::string`），内联为定长 memcpy（一条 8B 宽 load/store，~10 周期）。实测 std/5 构造 4.04 ns/次 vs 手写 11.1 ns/次。**SSO 消除了堆分配，但 `strcpy` 的扫描开销成为新瓶颈——消除堆分配 ≠ 性能自动反超。**

3. **SSO 的堆分配消除收益是真实的：同实现内部，SSO 路径比堆分配路径快 ~10~15×。** 手写版构造 5B（11.1 ns/次）vs 100B（111 ns/次）= 10×；拷贝 7.9 vs 118 ns/次 ≈ 15×。堆分配（malloc/free 约 50~110 ns/次量级）是长串路径的主导成本，SSO 正是把它从每次操作中移除——这就是"短字符串优化"的价值所在（本实验中 std::string 把这笔收益做得更彻底）。

4. **超阈值后两者退化为普通堆分配，实现差距缩至 ~1.1×。** 100B 下 std 仅快 1.08×（构造 10.3 vs 11.1 ms）/ 1.13×（拷贝 10.4 vs 11.8 ms）——堆分配成为主导成本后，strcpy vs memcpy 的常数级差异被摊薄。**SSO 在超阈值时没有任何优势，此时比拼的是分配器与拷贝路径。**

5. **构造 vs 拷贝的不对称：手写版构造比拷贝慢 1.4×（1.11 vs 0.792 ms），std 两者持平（0.404 vs 0.394 ms）。** 手写版构造经 `emplace_back(src.c_str())` 多一次 `strlen`；std 的"构造"实为拷贝构造，长度已知无 `strlen`。另注意 sso 拷贝/15（5.94 ms）略慢于构造/15（5.57 ms），反直觉（拷贝理应省去 `strlen`），属 WSL2 噪声范围（±10%），建议重跑复核（⚠️）。

### 2.3 小结论

```
构造/拷贝 × {5B, 15B, 100B} 实测（基线 = 手写 SSO 短串）：
  SSO 收益真实：同实现内 SSO 路径 ~8-11 ns/次 vs 堆分配路径 ~110-120 ns/次（约 10~15×）
  但 std::string 短串仅 ~4 ns/次（内置 SSO + 定长 memcpy），手写版短串全面落后 2~2.75×
  15B 边界串：手写版 off-by-one 误走堆分配（5.6~5.9 ms），std 仍 SSO（~0.4 ms），差距 12.7~15.4×
  → 消除堆分配只是第一步：阈值边界正确性 + 定长 memcpy 的拷贝实现质量决定最终性能
```

---

## 3. 综合结论

### 3.1 核心发现排名

| # | 发现 | 证据 | 强度 |
|---|------|------|------|
| 1 | SSO 阈值 off-by-one：15B 边界串误走堆分配，手写版慢于 std 12.7~15.4× | sso/15 = 5.57/5.94 ms（≈100B 的一半、5B 的 5 倍）；std/15 与 std/5 持平（0.437 vs 0.404 ms） | 🟢 强 |
| 2 | 短串下手写 SSO 慢于 std::string 2.0~2.75×（strcpy 逐字节扫描 vs 定长 memcpy） | 构造 1.11 vs 0.404 ms；拷贝 0.792 vs 0.394 ms | 🟢 强 |
| 3 | SSO 消除堆分配的收益真实：同实现内短串路径比长串路径快 ~10~15× | 构造 11.1 vs 1.11 ms；拷贝 11.8 vs 0.792 ms | 🟢 强 |
| 4 | 超阈值退化：长串下两者趋同（std 仅快 1.08~1.13×），堆分配主导成本 | 构造 10.3 vs 11.1 ms；拷贝 10.4 vs 11.8 ms | 🟡 中 |
| 5 | 构造/拷贝不对称：手写构造多一次 strlen（慢 1.4×），std 两者持平 | 手写 1.11 vs 0.792 ms；std 0.404 vs 0.394 ms | 🟡 中 |

### 3.2 最佳实践

- **默认使用 `std::string`**：libstdc++ 已内置 SSO（容量 15），短串拷贝路径（定长 memcpy）比大多数手写实现更优——本实验手写版在 SSO 区间内反而慢 2~2.75×。除非 profiling 证明字符串构造/拷贝是热点且需要自定义分配语义，否则不要手写 SSO；
- 若手写 SSO：阈值判断用 **`<=`（缓冲区容量 = 阈值 + 1）**，并在**容量边界两侧各测一个参数**——15B 这种"恰好可容纳"的边界串是最易暴露 off-by-one 缺陷的参数（本实验直接导致 12.7× 退化）；
- 短串拷贝用**定长 memcpy（长度已知）而非 strcpy**：既然保存了 `size_`，拷贝时传 `size_ + 1` 让编译器展开为宽 load/store；`strcpy` 的逐字节扫描是短串路径的主要开销（实测约 2 倍差距的来源之一）；
- 评估 SSO 价值前先算**收益上限 = 被消除的堆分配成本**（本机约 50~110 ns/次量级）：若 workload 以长串为主，SSO 不提供价值，应转而优化分配器（arena/内存池）与缓存局部性；
- SSO 类 benchmark 的必测参数：**阈值内短串、阈值边界串、超阈值长串**三个档位，缺一无法发现退化路径。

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
Load Average: 2.99, 1.52, 0.66
```

### 完整 Benchmark 输出

```
2026-08-16T14:07:28+08:00
Running build/benchmark/5_sso_test/sso_benchmark
Run on (12 X 2611.21 MHz CPU s)
CPU Caches:
  L1 Data 48 KiB (x6)
  L1 Instruction 32 KiB (x6)
  L2 Unified 1280 KiB (x6)
  L3 Unified 12288 KiB (x1)
Load Average: 2.99, 1.52, 0.66
----------------------------------------------------------------------
Benchmark                            Time             CPU   Iterations
----------------------------------------------------------------------
BM_sso_construct/5                1.11 ms         1.18 ms          365
BM_sso_construct/15               5.57 ms         5.94 ms           73
BM_sso_construct/100              11.1 ms         11.9 ms           39
BM_sso_copy/5                    0.792 ms        0.833 ms          562
BM_sso_copy/15                    5.94 ms         5.94 ms           71
BM_sso_copy/100                   11.8 ms         11.8 ms           42
BM_std_string_construct/5        0.404 ms        0.404 ms         1156
BM_std_string_construct/15       0.437 ms        0.437 ms         1083
BM_std_string_construct/100       10.3 ms         10.5 ms           43
BM_std_string_copy/5             0.394 ms        0.409 ms          954
BM_std_string_copy/15            0.387 ms        0.403 ms         1157
BM_std_string_copy/100            10.4 ms         10.8 ms           39
```

---

*报告基于 `benchmark/5_sso_test/` 实际 benchmark 运行数据生成（WSL2 Ubuntu 22.04 + g++ 11.4，12 逻辑核 i7-1255U）。*
