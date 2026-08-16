#pragma once
// AoS / SoA 粒子更新实现
// 改动：①去掉 main/计时逻辑；②MT 用 std::thread 手工均分（原 par_unseq 需链接 TBB）；
//       ③速度取随索引变化的确定性值（vx = 1 + i%3 等），防止编译器把循环折叠为常量乘。
#include <algorithm>
#include <thread>
#include <vector>

namespace aos_soa {

struct Particle {  // AoS
    float x, y, z;
    float vx, vy, vz;
};

struct Particles {  // SoA
    std::vector<float> x, y, z, vx, vy, vz;
};

inline void init_aos(std::vector<Particle>& p, size_t n) {
    p.resize(n);
    for (size_t i = 0; i < n; ++i) {
        p[i] = Particle{0.0F, 0.0F, 0.0F, 1.0F + static_cast<float>(i % 3),
                         2.0F + static_cast<float>(i % 5),
                         3.0F + static_cast<float>(i % 7)};
    }
}

inline void init_soa(Particles& p, size_t n) {
    p.x.resize(n);
    p.y.resize(n);
    p.z.resize(n);
    p.vx.resize(n);
    p.vy.resize(n);
    p.vz.resize(n);
    for (size_t i = 0; i < n; ++i) {
        p.x[i] = 0.0F;
        p.y[i] = 0.0F;
        p.z[i] = 0.0F;
        p.vx[i] = 1.0F + static_cast<float>(i % 3);
        p.vy[i] = 2.0F + static_cast<float>(i % 5);
        p.vz[i] = 3.0F + static_cast<float>(i % 7);
    }
}

inline void update_aos_st(std::vector<Particle>& p) {
    for (auto& pt : p) {
        pt.x += pt.vx;
        pt.y += pt.vy;
        pt.z += pt.vz;
    }
}

inline void update_soa_st(Particles& p, size_t n) {
    for (size_t i = 0; i < n; ++i) {
        p.x[i] += p.vx[i];
        p.y[i] += p.vy[i];
        p.z[i] += p.vz[i];
    }
}

// 手工均分 [0, n) 到 nthreads 个线程（Fn 按值传递：每个线程共用同一可调用对象）
template <typename Fn>
inline void run_mt(size_t n, int nthreads, Fn body) {
    std::vector<std::thread> ts;
    ts.reserve(static_cast<size_t>(nthreads));
    size_t chunk = (n + static_cast<size_t>(nthreads) - 1) / static_cast<size_t>(nthreads);
    for (int t = 0; t < nthreads; ++t) {
        size_t lo = static_cast<size_t>(t) * chunk;
        size_t hi = std::min(lo + chunk, n);
        if (lo >= hi) break;
        ts.emplace_back([&, lo, hi] { body(lo, hi); });
    }
    for (auto& th : ts) th.join();
}

inline void update_aos_mt(std::vector<Particle>& p, int nthreads) {
    size_t n = p.size();
    run_mt(n, nthreads, [&](size_t lo, size_t hi) {
        for (size_t i = lo; i < hi; ++i) {
            p[i].x += p[i].vx;
            p[i].y += p[i].vy;
            p[i].z += p[i].vz;
        }
    });
}

inline void update_soa_mt(Particles& p, size_t n, int nthreads) {
    run_mt(n, nthreads, [&](size_t lo, size_t hi) {
        for (size_t i = lo; i < hi; ++i) {
            p.x[i] += p.vx[i];
            p.y[i] += p.vy[i];
            p.z[i] += p.vz[i];
        }
    });
}

}  // namespace aos_soa
