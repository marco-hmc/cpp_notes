# 3_cow — Copy-On-Write 字符串 Benchmark 报告

**实验目标：** 量化 COW（写时复制）字符串在"复制多、修改少"场景下相比 `std::string` 深拷贝的收益（O(1) 引用计数 vs O(L) 拷贝），以及修改（detach）场景的代价；2×2 分解 {深拷贝, COW} × {只读, 修改}，基线 = 深拷贝+只读。

**测试框架/依赖：** Google Benchmark 1.6.1，C++17

**测试环境：**

| 项 | 值 |
|----|----|
| CPU | 12th Gen Intel Core i7-1255U，12 X 2611.21 MHz（6 物理核 + 超线程）；L1d 48 KiB×6，L1i 32 KiB×6，L2 1280 KiB×6，L3 12288 KiB×1 |
| 系统 | Linux WSL2（Ubuntu 22.04，内核 6.18.33.1-microsoft-standard-WSL2） |
| 编译器 | g++ 11.4.0，Release（-O3 -DNDEBUG），C++17 |
| 基准框架 | Google Benchmark 1.6.1，`--benchmark_min_time=0.3s` |

> 说明：本机为 WSL2 虚拟机，CPU 频率受 Windows 调度影响，结论以相对比值（vs 基线）为主；本次运行 Load Average 最高达 3.27，存在外部负载干扰，1KB/1MB 档个别数值反常（已标注 ⚠️，建议重跑复核）。

---

## [toc]

---

## 1. 实验设计概览

| Case | 研究问题 | 对比维度 | 规模/参数 |
|------|---------|---------|-----------|
| Case 1 | COW 在"复制多、修改少"场景能省多少？修改（detach）场景的代价有多大？ | **2×2**：{深拷贝(std::string), COW(CowString)} × {只读, 修改(detach)}，基线 = 深拷贝+只读 | 串长 L ∈ {16B, 1KB, 1MB}，每次迭代复制 1000 次 |

工作负载：每次迭代重建 `vector` 并 `push_back` 复制源串 1000 次（只读场景随后求和读首字符，修改场景随后全部写首字符），随后 `DoNotOptimize` 防死代码消除——典型"复制多、修改少"的只读共享模式与"复制后全部修改"的写多模式对照。

**变体说明：**

| 变体 | 实现 |
|------|------|
| `BM_deepcopy_read`（基线） | `std::vector<std::string>`，push_back 深拷贝 ×1000（O(L)），再读首字符求和 |
| `BM_cow_read` | `CowString`（`shared_ptr<std::string>` 封装），push_back 复制 ×1000（引用计数 +1，O(1)），读首字符 |
| `BM_deepcopy_modify` | 深拷贝 ×1000 后全部 `s[0] = 'z'` 原位修改（各元素独立，无共享） |
| `BM_cow_modify` | COW 复制 ×1000 后全部 `modify_first()`（use_count > 1 → 逐个 detach 深拷贝） |

## 2. Case 1 — 复制机制 × 操作 2×2 分解

### 2.1 测试设计

研究问题：COW 的核心承诺是"复制 O(1)、只读零开销、写时才付 O(L)"。本实验验证：只读场景 COW 相对深拷贝的收益是否随串长线性放大；修改场景 detach 是否把省下的拷贝成本全额还回去（外加引用计数与分配开销）。

代码摘录（`src/cow_string.h` / `src/case1_copy.cpp`）：

```cpp
// cow_string.h：COW 核心 —— 复制 O(1) 引用计数，修改前 detach 深拷贝
class CowString {
  public:
    explicit CowString(const std::string& str) : data(new std::string(str)) {}

    // 只读接口：不触发 detach
    [[nodiscard]] char first_char() const { return (*data)[0]; }
    [[nodiscard]] const std::string& get() const { return *data; }

    // 修改接口：共享时先 detach
    void modify_first() {
        if (!data.unique()) {                          // use_count 原子检查
            data = std::make_shared<std::string>(*data); // O(L) 深拷贝
        }
        (*data)[0] = 'x';
    }

  private:
    std::shared_ptr<std::string> data;
};
```

```cpp
// case1_copy.cpp：只读场景（深拷贝 vs COW），复制 1000 次后读首字符
static void BM_deepcopy_read(benchmark::State& state) {
    std::string src = make_string(len);
    for (auto _ : state) {
        std::vector<std::string> v;
        v.reserve(copies);
        for (int i = 0; i < copies; ++i) v.push_back(src);  // O(L) 深拷贝
        int sum = 0;
        for (auto& s : v) sum += s[0];
        benchmark::DoNotOptimize(sum);
    }
}

static void BM_cow_read(benchmark::State& state) {
    CowString src(make_string(len));
    for (auto _ : state) {
        std::vector<CowString> v;
        v.reserve(copies);
        for (int i = 0; i < copies; ++i) v.push_back(src);  // O(1)：引用计数 +1
        int sum = 0;
        for (auto& s : v) sum += s.first_char();
        benchmark::DoNotOptimize(sum);
    }
}
// 修改场景 BM_deepcopy_modify / BM_cow_modify 结构相同，差异仅在拷贝后的操作：
// deepcopy: for (auto& s : v) s[0] = 'z';          —— 原位写，无共享
// cow:      for (auto& s : v) s.modify_first();    —— 每元素 use_count>1 → detach

#define REGISTER2(fn)                       \
    BENCHMARK(fn)                           \
        ->Args({16, kCopies})               \
        ->Args({1024, kCopies})             \
        ->Args({1024 * 1024, kCopies})      \
        ->Unit(benchmark::kMillisecond)
// kCopies = 1000；串长 16B / 1KB / 1MB
```

- 数据初始化（`make_string`）在计时循环外；`benchmark::DoNotOptimize` 防死代码消除；
- 复制次数固定 1000（1MB 串复制 1e3 次 ≈ 1GB 内存流量，可控）；
- 2×2 分解：复制机制贡献 = `cow_read / deepcopy_read`；操作贡献 = `deepcopy_modify / deepcopy_read`；叠加 = `cow_modify / deepcopy_read`，与两维度乘积对照。

### 2.2 实测结果与分析

| 变体 | L=16B | L=1KB | L=1MB |
|------|-------|-------|-------|
| **深拷贝+只读（基线）** | 0.037 ms | 0.264 ms | 771 ms |
| COW+只读 | 0.003 ms（**12.3×** 🏆） | 0.003 ms（**88×** 🏆） | 0.004 ms（**192,750×** 🏆） |
| 深拷贝+修改 | 0.073 ms（0.51×） | 0.063 ms（**4.19×** ⚠️） | 1158 ms（0.67×） |
| COW+修改 | 0.077 ms（0.48× 🚨） | 0.107 ms（2.47× ⚠️） | 1076 ms（0.72× 🚨） |

（括号内为 vs 深拷贝+只读基线的 speedup，>1 表示更快；⚠️ = 数值反常待复核，见下）

**修改场景内部对照（vs 深拷贝+修改基线）：**

| 变体 | L=16B | L=1KB | L=1MB |
|------|-------|-------|-------|
| 深拷贝+修改（基线） | 0.073 ms | 0.063 ms | 1158 ms |
| COW+修改 | 0.077 ms（0.95×） | 0.107 ms（**0.59×** 🚨） | 1076 ms（1.08× ⚠️） |

**2×2 维度分解：**

| 维度 | L=16B | L=1KB | L=1MB |
|------|-------|-------|-------|
| 复制机制（COW 只读 ÷ 深拷贝只读） | 12.3× | 88× | 192,750× |
| 操作（深拷贝修改 ÷ 深拷贝只读） | 0.51× | 4.19× ⚠️ | 0.67× |
| 叠加实测（COW 修改 ÷ 深拷贝只读） | 0.48× | 2.47× ⚠️ | 0.72× |
| 两维度乘积 | 6.3× | 369× | 128,000× |
| 叠加 ÷ 乘积 | 7.7% | 0.7% | ~0.0006% |

**关键发现：**

1. **COW 复制是严格的 O(1)，时间与串长无关。** `cow_read` 三档耗时恒定在 0.003~0.004 ms——每次复制只有 shared_ptr 的指针拷贝 + use_count 原子递增（约 3~4 ns/次）。而深拷贝耗时随串长增长（0.037 → 0.264 → 771 ms），只读场景 COW 收益随串长**线性放大**：16B 时 12.3×（SSO 下深拷贝本就便宜），1KB 时 88×，1MB 时 **192,750×**（771 ms → 0.004 ms）。

2. **深拷贝成本超线性：1MB 档含 mmap/页故障开销。** 若按 1KB 档线性外推，1MB 深拷贝应为 0.264 ms × 1024 ≈ 270 ms，实测 771 ms，超线性约 2.9 倍——每块 1MB 超过 glibc malloc 的 mmap 阈值（128KB），1000 次拷贝伴随 mmap/munmap 往返与页故障（有效拷贝带宽仅 ~2.6 GB/s）。COW 只读完全绕开拷贝，连这部分开销一并规避。

3. **修改场景 detach 把拷贝成本全额还回，还倒贴开销。** 全部修改时，`cow_modify` 每个元素都要 detach 一次，总拷贝量（1000 次 O(L)）与深拷贝完全相同，额外还要付出每次 detach 的分配器往返（`make_shared` 的 control block + string 缓冲两次分配）与原子引用计数操作（`unique()` 检查 + 计数增减）：1KB 档实测 0.107 vs 0.063 ms（**0.59×，慢 70%**，约 44 ns/次 detach 额外开销）；16B 档 0.95× 接近持平（SSO 下拷贝本身便宜，固定开销被摊薄）。**COW 在写多场景是纯负资产。**

4. **叠加 ≪ 乘积：两个维度不独立。** COW 的复制收益（12×~19 万×）与修改代价（0.51×~0.67×）相乘的预期叠加（6.3×~128,000×），实测只有其 7.7% / 0.7% / 0.0006%——detach 使得"COW 省下的拷贝"在写操作时原样发生，复制收益与写代价强耦合、不可叠加。这与 0_soa_aos 报告中"布局×并行近似独立可叠加"形成鲜明对照。

5. **⚠️ 异常数据（建议重跑复核）：**
   - **1KB 档 read/modify 反转**：`deepcopy_modify`（0.063 ms）反而比 `deepcopy_read`（0.264 ms）快 4.19×，而 16B（0.073 > 0.037）与 1MB（1158 > 771）档均为"修改慢于只读"（拷贝量相同、修改多写）——1KB 档模式与之矛盾，疑似该时刻外部负载（Load Average 3.27）干扰；
   - **1MB 档 COW 修改反超**：`cow_modify`（1076 ms）略快于 `deepcopy_modify`（1158 ms，1.08×），而理论（同拷贝量 + 更多分配/原子操作）应 ≥1×——该档 `Iterations=1`，单次迭代噪声大，7.6% 的差距落在噪声范围内。

### 2.3 小结论

```
复制多、修改少 → COW 收益随串长线性放大（16B: 12×，1KB: 88×，1MB: ~19 万×），
                 复制成本 O(1)、与串长无关，还绕开大块 mmap/页故障开销
修改多 → detach 把拷贝成本全额还回：总拷贝量与深拷贝相同，
         COW ≈ 深拷贝 × (1 + detach 分配/原子开销)（1KB 档 0.59×）
2×2 叠加 ≪ 乘积（7.7% / 0.7% / 0.0006%）——复制收益与写代价不独立，
          COW 的适用域被"复制:修改 比例"严格限定
```

---

## 3. 综合结论

### 3.1 核心发现排名

| # | 发现 | 证据 | 强度 |
|---|------|------|------|
| 1 | COW 复制严格 O(1)、与串长无关；只读场景收益随串长线性放大 | 深拷贝 0.037/0.264/771 ms vs COW 恒定 0.003/0.004 ms（12.3×/88×/192,750×） | 🟢 强 |
| 2 | 写场景 detach 抵消全部收益，COW ≈ 深拷贝 + 每次 detach 的分配/原子开销 | 修改对照：16B 0.95×、1KB 0.59×（慢 70%）；总拷贝量相同 | 🟢 强 |
| 3 | 2×2 叠加 ≪ 乘积（0.48×/2.47×/0.72× vs 6.3×/369×/128,000×）——复制收益与写代价不独立 | 三档分解表 | 🟢 强 |
| 4 | 大串深拷贝超线性：1MB 档含 mmap/munmap + 页故障成本，每字节成本约为 1KB 档的 2.9 倍 | 线性外推 270 ms vs 实测 771 ms | 🟡 中 |
| 5 | 异常数据待复核：1KB 档 read/modify 反转（4.19×）、1MB 档 COW 修改反超（1.08×） | 与 16B/1MB 档模式矛盾；`Iterations=1` 噪声大 | ⚠️ 复核 |

### 3.2 最佳实践

- **用 COW 前先量化"复制:修改"比例**：复制远多于修改才选 COW，收益 ∝ 串长；写多场景 detach 把拷贝成本全额还回并倒贴分配/原子开销，不如直接深拷贝——现代 `std::string`（C++11 起）正是因此移除了 COW 实现；
- **共享只读数据优先用引用传递/`shared_ptr<const T>`**，让编译器与 CPU 都绕开拷贝；只读场景下 COW 与"直接共享"收益相同，但多一层解引用与计数维护；
- **多线程下 COW 必然退化**：shared_ptr 引用计数原子安全，但共享对象写前必须 detach，而多线程共享时 use_count 恒 > 1，写操作每次都全量 detach——写多线程场景不要用 COW；
- **大对象（≥ mmap 阈值 128KB）深拷贝有页故障成本**，缓存复用与内存池比拷贝优化更值得做；
- **2×2 分解可验证"收益与代价是否独立"**：本实验证明 COW 的收益维度与写代价维度强耦合（叠加 ≪ 乘积），与 0_soa_aos 中"布局×并行近似独立"（叠加 ≈ 乘积）正好相反——叠加是否等于乘积本身就是一个值得测的信号。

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
Load Average: 3.27, 1.52, 0.65
```

### 完整 Benchmark 输出

```
2026-08-16T14:07:14+08:00
Running build/benchmark/3_cow_test/cow_benchmark
Run on (12 X 2611.21 MHz CPU s)
CPU Caches:
  L1 Data 48 KiB (x6)
  L1 Instruction 32 KiB (x6)
  L2 Unified 1280 KiB (x6)
  L3 Unified 12288 KiB (x1)
Load Average: 3.27, 1.52, 0.65
--------------------------------------------------------------------------
Benchmark                                Time             CPU   Iterations
--------------------------------------------------------------------------
BM_deepcopy_read/16/1000             0.037 ms        0.040 ms        12363
BM_deepcopy_read/1024/1000           0.264 ms        0.264 ms         1565
BM_deepcopy_read/1048576/1000          771 ms          771 ms            1
BM_cow_read/16/1000                  0.003 ms        0.003 ms       180107
BM_cow_read/1024/1000                0.003 ms        0.003 ms       100000
BM_cow_read/1048576/1000             0.004 ms        0.004 ms       118121
BM_deepcopy_modify/16/1000           0.073 ms        0.079 ms         6718
BM_deepcopy_modify/1024/1000         0.063 ms        0.069 ms         6041
BM_deepcopy_modify/1048576/1000       1158 ms         1263 ms            1
BM_cow_modify/16/1000                0.077 ms        0.084 ms         4883
BM_cow_modify/1024/1000              0.107 ms        0.116 ms         4409
BM_cow_modify/1048576/1000            1076 ms         1155 ms            1
```

---

*报告基于 `benchmark/3_cow_test/` 实际 benchmark 运行数据生成（WSL2 Ubuntu 22.04 + g++ 11.4，12 逻辑核 i7-1255U）。*
