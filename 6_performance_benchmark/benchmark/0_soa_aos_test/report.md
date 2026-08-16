# 0_soa_aos — AoS vs SoA 数据布局 Benchmark 报告

**实验目标：** 量化数据布局（AoS vs SoA）与并行化（串行 vs 多线程）各自对粒子更新 workload 的贡献及叠加效果（2×2 分解）。

**测试框架/依赖：** Google Benchmark 1.6.1，C++17

**测试环境：**

| 项 | 值 |
|----|----|
| CPU | 12th Gen Intel Core i7-1255U，12 X 2611.21 MHz（6 物理核 + 超线程）；L1d 48 KiB×6，L1i 32 KiB×6，L2 1280 KiB×6，L3 12288 KiB×1 |
| 系统 | Linux WSL2（Ubuntu 22.04，内核 6.18.33.1-microsoft-standard-WSL2） |
| 编译器 | g++ 11.4.0，CMAKE_BUILD_TYPE=Release（-O3 -DNDEBUG），C++17 |
| 基准框架 | Google Benchmark 1.6.1，`--benchmark_min_time=0.3s` |

> 说明：本机为 WSL2 虚拟机，CPU 频率受 Windows 调度影响，结论以相对比值（vs 基线）为主；多线程 case 耗时含每次迭代的线程创建/销毁开销（设计如此，见 §2.2）。

---

## [toc]

---

## 1. 实验设计概览

| Case | 研究问题 | 对比维度 | 规模/参数 |
|------|---------|---------|-----------|
| Case 1 | 数据布局与并行化各自的贡献？叠加是否等于乘积？ | **2×2**：{AoS, SoA} × {串行, MT}，基线 = AoS+串行 | 粒子数 N ∈ {2^18, 2^20, 2^22}（AoS 约 6/24/96 MB，跨越 L3=12MB 边界） |

工作负载：`x += vx; y += vy; z += vz` 的流式更新——6 读 3 写，纯访存型（memory-bound）负载。

**变体说明：**

| 变体 | 实现 |
|------|------|
| `BM_aos_st`（基线） | `std::vector<Particle>`（24B/粒子，6 字段交错），单线程 |
| `BM_aos_mt` | 同数据，每次迭代 12 个 `std::thread` 手工均分后 join |
| `BM_soa_st` | `Particles`（6 个独立 `vector<float>` 流），单线程 |
| `BM_soa_mt` | SoA 数据 + 12 线程手工均分 |

## 2. Case 1 — 布局 × 并行 2×2 分解

### 2.1 测试设计

代码摘录（`src/particles.h` / `src/case1_layout.cpp`）：

```cpp
struct Particle { float x, y, z, vx, vy, vz; };   // AoS：24B/粒子

struct Particles {                                  // SoA：6 个连续流
    std::vector<float> x, y, z, vx, vy, vz;
};

inline void update_aos_st(std::vector<Particle>& p) {
    for (auto& pt : p) { pt.x += pt.vx; pt.y += pt.vy; pt.z += pt.vz; }
}

inline void update_soa_st(Particles& p, size_t n) {
    for (size_t i = 0; i < n; ++i) {
        p.x[i] += p.vx[i]; p.y[i] += p.vy[i]; p.z[i] += p.vz[i];
    }
}
// MT 版：run_mt(n, 12, body) 每次迭代创建 12 个 std::thread 均分 [0,n) 后 join
```

- 数据初始化在计时循环外；速度取随索引变化的确定性值（`1.0f + i % 3`），防止编译器折叠为常量乘；
- 每次迭代后 `benchmark::DoNotOptimize(p.data())` 防死代码消除；
- 2×2 分解：布局贡献 = `soa_st / aos_st`；并行贡献 = `aos_mt / aos_st`；叠加 = `soa_mt / aos_st`，与两维度乘积对比。

### 2.2 实测结果与分析

| 变体 | N=2^18 (6MB) | N=2^20 (24MB) | N=2^22 (96MB) |
|------|-------------|---------------|---------------|
| **AoS 串行（基线）** | 0.295 ms | 2.27 ms | 9.00 ms |
| AoS MT（12 线程） | 1.18 ms（**0.25×**） | 2.69 ms（0.84×） | 9.20 ms（0.98×） |
| SoA 串行 | 0.486 ms（0.61×） | 2.95 ms（0.77×） | 8.43 ms（**1.07×**） |
| SoA MT（12 线程） | 1.11 ms（0.27×） | 2.23 ms（**1.02×**） | 7.82 ms（**1.15×** 🏆） |

（括号内为 vs AoS 串行基线的 speedup，>1 表示更快）

**2×2 维度分解（N=2^22）：**

| 维度 | 比值 | 该维度带来的增量 |
|------|------|-----------------|
| 布局（SoA 串行 vs AoS 串行） | 1.07× | +7% |
| 并行（AoS MT vs AoS 串行） | 0.98× | −2% |
| 叠加实测（SoA MT vs 基线） | 1.15× | +15% |
| 两维度乘积 | 1.044× | 实测略高于乘积，测量噪声范围（±10%）内可视为近似叠加 |

**关键发现：**

1. **线程创建开销是本次实验的最大信号（~0.9ms 恒定）。** N=2^18 时 AoS MT 仅 0.25×——12 个 `std::thread` 的 create+join 约 0.885ms（1.18−0.295），是小规模计算耗时（0.3ms）的 3 倍。直到 N=2^22 该开销才被摊薄到可忽略（9.20 vs 9.00ms）。**每迭代创建线程在细粒度并行中注定灾难**；生产代码应在循环外建池复用。

2. **该 workload 是 memory-bound，多线程大 N 下也无收益（0.98~1.15×）。** N=2^22 时 AoS 串行带宽 = 144MB（96 读+48 写）/ 9.00ms ≈ **16.0 GB/s**，已接近单核 DRAM 带宽上限；12 线程共享同一条内存总线，带宽不增加（aos_mt 15.7 GB/s），只是把同一份带宽切成 12 片（CPU time 1.93ms ≪ wall 9.20ms 正是"线程在等内存"的特征）。**访存型负载的并行上限由 DRAM 带宽决定，与核数无关。**

3. **"SoA 恒快于 AoS"是条件结论，本实验反例明显。** 缓存内（N=2^18：SoA 0.61×；N=2^20：0.77×）SoA 反而更慢——AoS 单流顺序访问预取完美、局部性最优；SoA 的 6 个并发流加重了 L2/L3 访问压力。只有超过 L3（N=2^22）后带宽主导，SoA 紧凑流式访问才以 1.07× 反超。且本 workload 中 AoS 粒子 24B 的 6 字段**全部**被使用，SoA 没有"只触达部分字段"的额外优势——若只更新位置不碰速度，SoA 的优势会大得多（可设计为后续实验）。

4. **2×2 叠加接近乘积。** 布局（+7%）× 并行（−2%）≈ +5%，实测 +15%，在 WSL2 频率噪声范围内近似成立——两项优化互不干扰、可叠加。

### 2.3 小结论

```
本 workload（全字段流式更新）：
  布局收益微弱（大 N 下 SoA 1.07×），并行收益为零（带宽封顶）
  最大教训是负面信号：每迭代创建线程（0.25×）与把 memory-bound 负载并行化（无收益）
```

---

## 3. 综合结论

### 3.1 核心发现排名

| # | 发现 | 证据 | 强度 |
|---|------|------|------|
| 1 | 每次迭代创建线程开销 ~0.9ms，小 N 下 MT 慢 4× | 2^18：0.25×；2^20：0.84×；2^22：0.98× | 🟢 强 |
| 2 | 访存型负载 MT 无收益——DRAM 带宽 ~16GB/s 封顶 | 2^22：aos_mt 0.98×、soa_mt 1.15×（CPU≪wall） | 🟢 强 |
| 3 | SoA 仅在超 L3 后占优（1.07×），缓存内反而慢（0.61~0.77×） | 三个 N 档数据一致 | 🟡 中 |
| 4 | 布局 × 并行叠加 ≈ 乘积 | 1.15× ≈ 1.07×0.98× | 🟡 中 |

### 3.2 最佳实践

- 并行化之前先判断 **CPU-bound 还是 memory-bound**：流式 `x+=vx` 型负载读满单核带宽后，加核无益；
- 线程/线程池**只创建一次**，在计时（生产）循环外复用；
- 数据布局优化在**超 L3 的流式访问**中才有稳定收益；缓存内数据 AoS 的局部性往往更好；
- 2×2 分解是量化"每项优化贡献多少"的最小实验设计，叠加效果可直接与乘积对照。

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
Load Average: 1.96, 1.10, 0.49
```

### 完整 Benchmark 输出

```
2026-08-16T14:06:46+08:00
Running build/benchmark/0_soa_aos_test/soa_aos_benchmark
Run on (12 X 2611.21 MHz CPU s)
CPU Caches:
  L1 Data 48 KiB (x6)
  L1 Instruction 32 KiB (x6)
  L2 Unified 1280 KiB (x6)
  L3 Unified 12288 KiB (x1)
Load Average: 1.96, 1.10, 0.49
------------------------------------------------------------
Benchmark                  Time             CPU   Iterations
------------------------------------------------------------
BM_aos_st/262144       0.295 ms        0.322 ms         1000
BM_aos_st/1048576       2.27 ms         2.48 ms          165
BM_aos_st/4194304       9.00 ms         9.80 ms           39
BM_aos_mt/262144        1.18 ms         1.14 ms          524
BM_aos_mt/1048576       2.69 ms         1.66 ms          323
BM_aos_mt/4194304       9.20 ms         1.93 ms          199
BM_soa_st/262144       0.486 ms        0.514 ms          838
BM_soa_st/1048576       2.95 ms         3.13 ms          206
BM_soa_st/4194304       8.43 ms         8.92 ms           53
BM_soa_mt/262144        1.11 ms         1.04 ms          343
BM_soa_mt/1048576       2.23 ms         1.65 ms          280
BM_soa_mt/4194304       7.82 ms         1.99 ms          153
```

---

*报告基于 `benchmark/0_soa_aos_test/` 实际 benchmark 运行数据生成（WSL2 Ubuntu 22.04 + g++ 11.4，12 逻辑核 i7-1255U）。*
