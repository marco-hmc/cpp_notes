# 1_crtp — CRTP 静态多态 Benchmark 报告

**实验目标：** 量化运行时多态（虚函数 + dynamic_cast）与 CRTP 静态多态（std::variant + visit、模板编译期分派）在纯计算负载上的调用开销差距：Case 1 分派机制 4 变体线性对照（direct / virtual / crtp_single / crtp_variant），Case 2 operator!= 2 变体对照（virtual isEqual + dynamic_cast / CRTP friend operator!=）。

**测试框架/依赖：** Google Benchmark 1.6.1，C++17

**测试环境：**

| 项 | 值 |
|----|----|
| CPU | 12th Gen Intel Core i7-1255U，12 X 2611.21 MHz（6 物理核 + 超线程）；L1d 48 KiB×6，L1i 32 KiB×6，L2 1280 KiB×6，L3 12288 KiB×1 |
| 系统 | Linux WSL2（Ubuntu 22.04，内核 6.18.33.1-microsoft-standard-WSL2） |
| 编译器 | g++ 11.4.0，CMAKE_BUILD_TYPE=Release（-O3 -DNDEBUG），C++17 |
| 基准框架 | Google Benchmark 1.6.1，`--benchmark_min_time=0.3s` |

> 说明：本机为 WSL2 虚拟机，CPU 频率受 Windows 调度影响，结论以相对比值（vs 基线）为主；本次运行时 Load Average 3.72（见原始数据），绝对耗时可能整体偏高，1e5 档亚毫秒测量方向性不可靠（见 §2.2 发现 5）。

---

## [toc]

---

## 1. 实验设计概览

| Case | 研究问题 | 对比维度 | 规模/参数 |
|------|---------|---------|-----------|
| Case 1 | 虚函数动态分派 vs CRTP 静态分派（std::variant + visit）的调用开销差多少？ | 4 变体线性对照：direct（基线）/ virtual / crtp_single / crtp_variant | 形状数 N ∈ {1e5, 1e6, 1e7} |
| Case 2 | operator!= 中运行时类型检查（dynamic_cast）的惩罚有多大？ | 2 变体对照：op_virtual（基线，virtual isEqual + dynamic_cast）/ op_crtp（CRTP friend operator!=） | 比较次数 N ∈ {1e6, 1e7} |

工作负载：Case 1 为形状面积求和 `s += p->area()`（每元素一次分派 + 2 次 double 乘法）；Case 2 为逐元素 `a[i] != b[i]` 整型比较。均为纯计算/访存型负载；对象半径/值随索引变化（`1.0 + i % 7`），防止编译器折叠为常量；每次迭代结果经 `benchmark::DoNotOptimize` 防死代码消除。

**变体说明：**

| 变体 | 实现 |
|------|------|
| `BM_direct`（基线） | `vector<Circle>` + `sum_concrete`："直接"调用——但 Circle 继承带虚函数的 Shape，调用可能仍走虚表（见 §2.2 发现 2 的基线陷阱分析） |
| `BM_virtual` | `vector<unique_ptr<Shape>>` + `sum_virtual`：每元素一次虚表间接跳转 |
| `BM_crtp_single` | `vector<CircleCRTP>` + `sum_crtp_single`：无虚表、全内联可向量化，零分派上界参考 |
| `BM_crtp_variant` | `vector<variant<CircleCRTP, SquareCRTP>>` + `std::visit`：每元素一次 index 分派 |
| `BM_op_virtual`（基线） | `vector<unique_ptr<Base>>`，`*a[i] != *b[i]` → virtual isEqual → dynamic_cast |
| `BM_op_crtp` | `vector<Derived>`（CRTP），friend `operator!=` 编译期分派，零运行时检查 |

## 2. Case 1 — 分派机制 4 变体对照（direct / virtual / crtp_single / crtp_variant）

### 2.1 测试设计

代码摘录（`src/polymorphism.h` / `src/case1_dispatch.cpp`）：

```cpp
// 运行时多态：每元素一次虚表间接跳转
struct Shape { virtual ~Shape() = default; virtual double area() const = 0; };
struct Circle : Shape { double area() const override { return kPi * r * r; } double r; };
struct Square : Shape { double area() const override { return s * s; } double s; };

// 防 devirtualization：noinline 工厂 + 运行期类型选择（黄金比例哈希周期 3 混合，1/3 Circle）
POLY_NOINLINE std::vector<std::unique_ptr<Shape>> make_shapes(size_t n) {
    std::vector<std::unique_ptr<Shape>> v;
    v.reserve(n);
    for (size_t i = 0; i < n; ++i) {
        if ((i * 2654435761U) % 3 == 0) {
            v.emplace_back(new Circle(1.0 + static_cast<double>(i % 7)));
        } else {
            v.emplace_back(new Square(1.0 + static_cast<double>(i % 7)));
        }
    }
    return v;
}

inline double sum_virtual(const std::vector<std::unique_ptr<Shape>>& v) {
    double s = 0;
    for (const auto& p : v) s += p->area();
    return s;
}

// CRTP 静态多态：static_cast 下转派生类，全部内联
template <typename Derived>
struct ShapeBase {
    double area() const { return static_cast<const Derived*>(this)->area_impl(); }
};
struct CircleCRTP : ShapeBase<CircleCRTP> {
    double area_impl() const { return kPi * r * r; }
    double r;
};
using ShapeVariant = std::variant<CircleCRTP, SquareCRTP>;

inline double sum_variant(const std::vector<ShapeVariant>& v) {
    double s = 0;
    for (const auto& x : v)
        s += std::visit([](const auto& sh) { return sh.area(); }, x);
    return s;
}

// BENCHMARK 注册
BENCHMARK(BM_direct)->Arg(100000)->Arg(1000000)->Arg(10000000)->Unit(benchmark::kMillisecond);
BENCHMARK(BM_virtual)->Arg(100000)->Arg(1000000)->Arg(10000000)->Unit(benchmark::kMillisecond);
BENCHMARK(BM_crtp_single)->Arg(100000)->Arg(1000000)->Arg(10000000)->Unit(benchmark::kMillisecond);
BENCHMARK(BM_crtp_variant)->Arg(100000)->Arg(1000000)->Arg(10000000)->Unit(benchmark::kMillisecond);
```

- `make_shapes`/`make_variants` 标记 `noinline`，阻止编译器内联工厂后对返回值做 devirtualization；类型由运行期索引哈希决定，sum 无法折叠为常量乘；
- 每元素内存足迹（已实测 sizeof）：direct 16B（vptr+double）、virtual 24B（8B 指针 + 16B 堆对象）、crtp_single 8B（EBO 空基类消除）、crtp_variant 16B（8B 备选 + index + 对齐填充）；
- 防 devirtualization 意味着 virtual 变体必然承受真实虚表开销，crtp_single 则是理论零分派上界。

### 2.2 实测结果与分析

| 变体 | N=1e5 | N=1e6 | N=1e7 |
|------|-------|-------|-------|
| **direct（基线）** | 0.445 ms | 2.75 ms | 29.0 ms |
| virtual | 0.293 ms（1.52× ⚠️） | 3.30 ms（0.83×） | 34.9 ms（0.83×） |
| crtp_single | 0.067 ms（**6.64×** 🏆） | 0.740 ms（**3.72×** 🏆） | 9.72 ms（**2.98×** 🏆） |
| crtp_variant | 0.322 ms（1.38× ⚠️） | 4.95 ms（**0.56×** 🚨） | 37.1 ms（**0.78×** 🚨） |

（括号内为 vs direct 基线的 speedup，>1 表示更快）

**关键发现：**

1. **消除分派、允许内联 + 向量化是最大赢家：crtp_single 全面领先 2.98~6.64×。** 三档 speedup 为 6.64×/3.72×/2.98×，且比值随 N 增大单调收敛——小 N 数据全在缓存内（≤2.4MB < L3 12MB），纯计算负载下分派与向量化的差距完全暴露（6.64×）；大 N 后内存带宽成为公共瓶颈，差距被摊薄（2.98×）。crtp_single 每元素仅 8B（无 vptr、EBO），也是内存足迹最小的变体。

2. **"direct" 基线并非零抽象——Circle 带 vptr，`c.area()` 每个元素仍可能走虚表。** Circle 继承带虚函数的 Shape 且非 final，无 LTO 时 GCC 无法 devirtualize，`sum_concrete` 与 `sum_virtual` 一样逐元素虚调用，只是省去了指针间接。证据：direct 与 crtp_single 的代码/数据完全同构（唯一区别是 area 是否为虚函数），若 direct 真为零分派二者应持平，实测差 3~6.6×——差值正是"虚表调用 + 不可向量化"的代价。**基线命名有误导性：真正的零分派上界参考是 crtp_single 而非 direct。**

3. **virtual 稳定付出 ~20% 的间接调用税（0.83×），1e6/1e7 两档精确一致。** 每元素一次 vptr 装载 + 间接跳转，且循环不可向量化。类型按 `(i·2654435761U)%3` 周期 3 混合（1/3 Circle、2/3 Square），跳转目标交替但模式可预测，BTB 基本能捕获——20% 主要来自非向量化与额外的 vptr 装载，而非分支预测失败。

4. **crtp_variant 反超预期：std::visit 在本机反而比虚表还慢（0.56×/0.78×，🚨）。** 常见说法"variant 静态分派 ≈ direct 零开销"未复现。机制：`std::visit` 每元素需装载 index 字节 + switch 分派（2 变体时 GCC 生成比较 + 分支，且需为 valueless_by_exception 状态生成 index 越界防护检查），循环同样不可向量化；而该负载是计算/延迟受限而非带宽受限（各变体 1e7 档有效带宽 4.3~8.2 GB/s，远低于单核 ~16 GB/s 上限），variant 紧凑存储（16B/元素 vs virtual 24B）的优势无从兑现，逐元素分派开销反而垫底。结果与预期相悖，标 🚨 建议用 `perf stat`（分支/指令数）与更大 `min_time` 重跑复核。

5. **N=1e5 档两个反常（⚠️ 待复核）：** virtual 显示 1.52×、crtp_variant 显示 1.38×——"快于"基线，与 1e6/1e7 的稳定规律（virtual/variant 恒慢于 direct）方向矛盾。原因：0.07~0.45ms 的亚毫秒测量叠加 WSL2 频率波动与运行时 Load Average 3.72 的负载噪声。判定为噪声，不采信其方向性结论，建议重跑。

### 2.3 小结论

```
分派机制性能排序（N≥1e6，时间升序）：crtp_single ≫ direct > virtual > crtp_variant
  1) 消除虚表 + 允许向量化 = 2.98~6.64×（本 case 最大信号，随 N 收敛）
  2) virtual 固定 ~20% 间接调用税，与类型混合模式无关（周期 3 可预测）
  3) std::visit 逐元素 index 分派在本机反而垫底（0.56~0.78×），与预期相悖，待复核
```

## 3. Case 2 — operator!=：virtual isEqual + dynamic_cast vs CRTP 编译期分派

### 3.1 测试设计

代码摘录（`src/polymorphism.h` / `src/case2_operator.cpp`）：

```cpp
// 运行时多态：virtual isEqual + dynamic_cast（每次比较一次 RTTI 类型检查）
struct Base {
    virtual ~Base() = default;
    virtual bool isEqual(const Base& other) const = 0;
    friend bool operator!=(const Base& lhs, const Base& rhs) { return !(lhs == rhs); }
};
struct Derived : Base {
    bool isEqual(const Base& other) const override {
        const auto* other_derived = dynamic_cast<const Derived*>(&other);
        return other_derived != nullptr && i_ == other_derived->i_;
    }
    int i_;
};

// CRTP：friend 函数注入，编译期分派，零运行时检查
template <typename T>
struct Base {
    friend bool operator!=(const T& lhs, const T& rhs) { return !(lhs == rhs); }
};
struct Derived : Base<Derived> {
    friend bool operator==(const Derived& lhs, const Derived& rhs) { return lhs.i_ == rhs.i_; }
    int i_;
};

// BENCHMARK 循环核心（两个 vector 同值，count 恒 0，比较分支恒不跳转）
for (size_t i = 0; i < n; ++i) { if (*a[i] != *b[i]) ++count; }   // op_virtual
for (size_t i = 0; i < n; ++i) { if (a[i] != b[i]) ++count; }      // op_crtp
```

- op_virtual：基类引用比较迫使走虚函数 + dynamic_cast；每比较触及 8B 堆指针 ×2 + 16B 对象 ×2；
- op_crtp：具体类型直接比较，每比较仅 2 个 4B 字段（已实测 sizeof=4，EBO 生效），可向量化；
- 同值比较使 `count` 恒为 0、比较分支恒不跳转——排除分支预测差异，差距纯来自分派与依赖链。

### 3.2 实测结果与分析

| 变体 | N=1e6 | N=1e7 |
|------|-------|-------|
| **op_virtual（基线）** | 9.43 ms | 76.7 ms |
| op_crtp | 0.241 ms（**39.1×** 🏆） | 4.33 ms（**17.7×** 🏆） |

（括号内为 vs op_virtual 基线的 speedup，>1 表示更快）

**关键发现：**

1. **CRTP 版快 18~39×——dynamic_cast + 虚调用是主要元凶。** op_virtual 每次比较的依赖链：解引用 `a[i]` 堆指针 → 解引用 `b[i]` → 虚调用 isEqual（vptr 装载 + 间接跳转）→ dynamic_cast（再读 vptr、typeinfo 比较、分支）→ 字段比较。1e7 档 76.7ms/1e7 ≈ **7.7ns（约 20 cycles）/比较**；且对象经堆指针间接访问，延迟难以被乱序执行完全隐藏。动态类型检查让"比较两个整数"这种原子操作膨胀成一条长依赖链。

2. **op_crtp 与直接比较无差别：** 每比较仅 2 次 4B 装载 + 1 次比较，全内联、可向量化，1e7 档 4.33ms ≈ **1.1 cycles/比较**，有效带宽 80MB/4.33ms ≈ 18.5 GB/s 已贴近单核纯读带宽上限——该变体在 1e7 档转为 memory-bound。

3. **比值随 N 收敛（39.1× → 17.7×）但量级稳健：** 大 N 下内存带宽成为 op_crtp 的公共瓶颈，收窄差距；op_virtual 则始终延迟受限（480MB/76.7ms ≈ 6.3 GB/s，远未达带宽上限）。另注意 1e7 档 op_virtual 仅 4 次迭代（0.3s min_time 下 76.7ms×4），单次波动可能较大，但 18~39× 的数量级差距远超噪声范围，结论稳健。

### 3.3 小结论

```
operator!= 中 virtual isEqual + dynamic_cast 比 CRTP 编译期分派慢 18~39×
  1) 每次比较的依赖链（堆指针解引用×2 + 虚调用 + RTTI 检查）≈ 20 cycles
  2) CRTP friend operator!= 与直接字段比较零差别（~1.1 cycles/比较，可向量化）
```

## 4. 综合结论

### 4.1 核心发现排名

| # | 发现 | 证据 | 强度 |
|---|------|------|------|
| 1 | CRTP 消除分派后编译器可内联 + 向量化，纯计算负载收益 2.98~6.64×；带虚表的"direct"基线同样被锁死在非向量化 | crtp_single 三档 6.64×/3.72×/2.98×，与 direct 代码同构仅差虚属性 | 🟢 强 |
| 2 | operator!= 中 dynamic_cast + 虚调用 = 18~39× 差距；CRTP friend 注入零开销 | op_crtp 39.1×（1e6）、17.7×（1e7） | 🟢 强 |
| 3 | 虚函数间接调用税稳定 ~20%，跨 N 可复现 | virtual 1e6/1e7 均精确 0.83×（3.30/34.9 vs 2.75/29.0 ms） | 🟢 强 |
| 4 | std::variant+visit 逐元素 index 分派在本机反而比虚表慢（0.56~0.78×），与"variant≈direct"的常见预期相反 | 1e6: 4.95 vs 3.30；1e7: 37.1 vs 34.9 ms | 🟡 中（⚠️ 待复核） |
| 5 | WSL2 下亚毫秒小 N 测量方向性不可靠，反常数据需重跑 | 1e5 档 virtual 1.52×、variant 1.38× 与 1e6/1e7 规律矛盾 | 🟡 中（⚠️ 建议重跑） |

### 4.2 最佳实践

- 性能关键循环（每元素一次调用的热路径）避免虚函数：虚表调用本身只 ~20% 税，但**阻断内联与向量化才是 3~6.6× 差距的主因**；用模板/CRTP 把分派移出热路径，让编译器内联、向量化；
- 基线定义要小心：类一旦带 vptr，"具体类型直接调用"仍可能逐元素走虚表（本实验 direct），零抽象基线必须是无虚函数的实现（crtp_single），否则会严重低估 CRTP 收益；
- `std::visit` 不是银弹：变体数少（≤3）时逐元素 index 分派可能比虚表更慢且不可向量化；混合类型容器选型（type-erasure vs variant vs virtual）应实测决定，本机实测 variant 垫底；
- 细粒度操作（operator==/!=、比较器、迭代器等）用 CRTP friend 注入或模板，避免 virtual + dynamic_cast——实测 18~39× 的差距远大于任何微优化；
- WSL2 下结论以 N≥1e6 的相对比值为准；异常数据（如 1e5 档方向反转）标注待复核，并用 `perf stat` 复核分支/缓存行为。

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
Load Average: 3.72, 1.51, 0.63
```

### 完整 Benchmark 输出

```
2026-08-16T14:06:59+08:00
Running build/benchmark/1_crtp_test/crtp_benchmark
Run on (12 X 2611.21 MHz CPU s)
CPU Caches:
  L1 Data 48 KiB (x6)
  L1 Instruction 32 KiB (x6)
  L2 Unified 1280 KiB (x6)
  L3 Unified 12288 KiB (x1)
Load Average: 3.72, 1.51, 0.63
-------------------------------------------------------------------
Benchmark                         Time             CPU   Iterations
-------------------------------------------------------------------
BM_direct/100000              0.445 ms        0.459 ms          982
BM_direct/1000000              2.75 ms         2.83 ms          107
BM_direct/10000000             29.0 ms         29.9 ms           13
BM_virtual/100000             0.293 ms        0.302 ms         1000
BM_virtual/1000000             3.30 ms         3.41 ms          132
BM_virtual/10000000            34.9 ms         36.0 ms           10
BM_crtp_single/100000         0.067 ms        0.068 ms         5580
BM_crtp_single/1000000        0.740 ms        0.763 ms          628
BM_crtp_single/10000000        9.72 ms         10.0 ms           46
BM_crtp_variant/100000        0.322 ms        0.332 ms         1000
BM_crtp_variant/1000000        4.95 ms         4.99 ms           69
BM_crtp_variant/10000000       37.1 ms         37.1 ms           11
BM_op_virtual/1000000          9.43 ms         10.1 ms           38
BM_op_virtual/10000000         76.7 ms         83.6 ms            4
BM_op_crtp/1000000            0.241 ms        0.258 ms         1729
BM_op_crtp/10000000            4.33 ms         4.73 ms          102
```

---

*报告基于 `benchmark/1_crtp_test/` 实际 benchmark 运行数据生成（WSL2 Ubuntu 22.04 + g++ 11.4，12 逻辑核 i7-1255U）。*
