#pragma once
// 位图算法：2-bit/1-bit 位图与 unordered_set 方案。内存版实现，隔离磁盘 I/O。
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace bitmap {

// ---------- 1-bit 位图（存在性） ----------
class Bitmap1 {
  public:
    explicit Bitmap1(size_t max_value) : bits_((max_value + 64) / 64, 0) {}
    void set(size_t x) { bits_[x / 64] |= (1ULL << (x % 64)); }
    [[nodiscard]] bool test(size_t x) const {
        return ((bits_[x / 64] >> (x % 64)) & 1ULL) != 0;
    }

  private:
    std::vector<uint64_t> bits_;
};

// ---------- 2-bit 位图（状态：00 未出现 / 01 出现一次 / 10 多次） ----------
class Bitmap2 {
  public:
    explicit Bitmap2(size_t max_value) : bits_(((max_value + 3) / 4), 0) {}
    // 记录一次出现；返回 true 表示"目前恰好出现一次"
    bool add_once(size_t x) {
        uint8_t st = state(x);
        if (st == 0) {
            set_state(x, 1);
            return true;
        }
        if (st == 1) {
            set_state(x, 2);
        }
        return false;
    }
    [[nodiscard]] uint8_t state(size_t x) const {
        return static_cast<uint8_t>((bits_[x / 4] >> (2 * (x % 4))) & 0x3);
    }

  private:
    void set_state(size_t x, uint8_t s) {
        size_t idx = x / 4;
        size_t shift = 2 * (x % 4);
        uint8_t mask = static_cast<uint8_t>(0x3U << shift);
        bits_[idx] = static_cast<uint8_t>((bits_[idx] & static_cast<uint8_t>(~mask)) |
                                          static_cast<uint8_t>(s << shift));
    }
    std::vector<uint8_t> bits_;  // 每字节存 4 个数的 2-bit 状态
};

// ---------- unordered_set 去重（基线） ----------
inline size_t unique_count_set(const std::vector<int>& data) {
    std::unordered_set<int> seen;
    seen.reserve(data.size());
    for (int x : data) seen.insert(x);
    return seen.size();
}

// 出现一次的数量（unordered_set 两遍法：出现过多次的进 dup 集合）
inline size_t unique_once_count_set(const std::vector<int>& data) {
    std::unordered_set<int> seen;
    std::unordered_set<int> dup;
    seen.reserve(data.size());
    for (int x : data) {
        if (seen.count(x)) {
            dup.insert(x);
        } else {
            seen.insert(x);
        }
    }
    return seen.size() - dup.size();
}

// 分桶统计"出现一次"的数量（内存模拟：按 hash % b 分桶，逐桶计数汇总，
// 对应落盘版的"hash 分桶写临时文件再逐桶统计"路线）
inline size_t unique_once_count_bucketed(const std::vector<int>& data,
                                         size_t b) {
    std::vector<std::unordered_map<int, int>> buckets(b);
    for (int x : data) {
        size_t idx = (std::hash<int>{}(x) & 0x7fffffffU) % b;
        ++buckets[idx][x];
    }
    size_t count = 0;
    for (const auto& bucket : buckets) {
        for (const auto& [v, c] : bucket) {
            if (c == 1) ++count;
        }
    }
    return count;
}

// 逐位分治查找（内存版：按二进制位分组递归收缩候选集，
// 组内元素 <=16 时线性查找，对应"按位切分文件并递归查找"路线）
inline bool bitwise_partition_contains(const std::vector<uint32_t>& data,
                                       uint32_t query) {
    if (data.empty()) return false;
    uint32_t mx = 0;
    for (uint32_t v : data) mx = std::max(mx, v);
    int bit = 0;
    while ((1u << bit) <= mx) ++bit;
    if (bit > 0) --bit;  // 从最高有效位开始
    // 递归实现放在局部 lambda 之外不便表达，用循环显式递归
    std::vector<uint32_t> group = data;
    for (int cur = bit; cur >= 0; --cur) {
        uint32_t mask = 1u << cur;
        std::vector<uint32_t> next;
        next.reserve(group.size());
        for (uint32_t v : group) {
            if ((v & mask) == (query & mask)) next.push_back(v);
        }
        if (next.empty()) return false;
        if (next.size() <= 16) {
            for (uint32_t v : next) {
                if (v == query) return true;
            }
            return false;
        }
        group = std::move(next);
    }
    return false;  // 不可达：<=16 时已提前返回
}

}  // namespace bitmap
