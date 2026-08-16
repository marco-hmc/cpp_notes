#pragma once
// Bloom Filter。内存版实现，隔离磁盘 I/O。
// 用 double hashing 派生 k 个哈希：h_i(x) = h1(x) + i * h2(x) + i*i (mod m)
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

namespace bloom {

class BloomFilter {
  public:
    // n: 预期元素数；bits_per_elem: 每元素位数（决定假阳性率与内存）
    BloomFilter(size_t n, size_t bits_per_elem)
        : m_(n * bits_per_elem), bits_((m_ + 63) / 64, 0) {}

    void insert(const std::string& s) {
        auto [h1, h2] = hash_pair(s);
        for (size_t i = 0; i < k_; ++i) {
            size_t bit = (h1 + (i * h2) + (i * i)) % m_;
            bits_[bit / 64] |= (1ULL << (bit % 64));
        }
    }

    [[nodiscard]] bool may_contain(const std::string& s) const {
        auto [h1, h2] = hash_pair(s);
        for (size_t i = 0; i < k_; ++i) {
            size_t bit = (h1 + (i * h2) + (i * i)) % m_;
            if ((bits_[bit / 64] & (1ULL << (bit % 64))) == 0) return false;
        }
        return true;
    }

    [[nodiscard]] size_t bit_size() const { return m_; }

  private:
    static constexpr size_t k_ = 7;  // 哈希函数个数（ln2 * bits_per_elem ≈ 7 @ 10 bits）

    static std::pair<uint64_t, uint64_t> hash_pair(const std::string& s) {
        uint64_t h1 = 1469598103934665603ULL;   // FNV offset basis
        uint64_t h2 = 1099511628211ULL;         // FNV prime
        for (unsigned char c : s) {
            h1 = (h1 ^ c) * 1099511628211ULL;
            h2 = (h2 ^ c) * 14695981039346656037ULL;
        }
        // 保证 h2 为奇数（与 m 互素）
        if (h2 % 2 == 0) h2 += 1;
        return {h1, h2};
    }

    size_t m_;
    std::vector<uint64_t> bits_;
};

// 交集大小（用集合验证基准）
inline size_t intersect_unordered(const std::vector<std::string>& a,
                                  const std::vector<std::string>& b) {
    std::unordered_set<std::string> set_a(a.begin(), a.end());
    std::unordered_set<std::string> out;
    for (const auto& s : b) {
        if (set_a.count(s)) out.insert(s);
    }
    return out.size();
}

// 分桶交集（内存模拟：按 hash % b 分桶，逐桶 unordered_set 求交集，
// 对应落盘版的"hash 分桶写临时文件再逐桶处理"路线）
inline size_t intersect_bucketed(const std::vector<std::string>& a,
                                 const std::vector<std::string>& b, size_t m) {
    std::vector<std::unordered_set<std::string>> buckets_a(m);
    std::vector<std::unordered_set<std::string>> buckets_b(m);
    for (const auto& s : a) {
        buckets_a[std::hash<std::string>{}(s) % m].insert(s);
    }
    for (const auto& s : b) {
        buckets_b[std::hash<std::string>{}(s) % m].insert(s);
    }
    std::unordered_set<std::string> out;
    for (size_t i = 0; i < m; ++i) {
        for (const auto& s : buckets_b[i]) {
            if (buckets_a[i].count(s)) out.insert(s);
        }
    }
    return out.size();
}

}  // namespace bloom
