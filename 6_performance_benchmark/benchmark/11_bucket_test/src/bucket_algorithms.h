#pragma once
// 分桶统计。
// 内存版：hash(ip) % B 分到 vector 桶，逐桶 unordered_map 统计取最大。
#include <cstddef>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace bucket {

// 全量统计基线：单 unordered_map
inline std::pair<std::string, int> most_frequent_memory(
    const std::vector<std::string>& ips) {
    std::unordered_map<std::string, int> cnt;
    cnt.reserve(ips.size() / 4);
    for (const auto& ip : ips) ++cnt[ip];
    std::string best;
    int bestc = 0;
    for (const auto& kv : cnt) {
        if (kv.second > bestc) {
            best = kv.first;
            bestc = kv.second;
        }
    }
    return {best, bestc};
}

// 内存分桶版：hash % B 分桶后逐桶统计（模拟内存受限时的分治策略）
inline std::pair<std::string, int> most_frequent_bucketed(
    const std::vector<std::string>& ips, int b) {
    std::vector<std::vector<std::string>> buckets(static_cast<size_t>(b));
    for (const auto& ip : ips) {
        size_t h = std::hash<std::string>{}(ip) % static_cast<size_t>(b);
        buckets[h].push_back(ip);
    }
    std::string best;
    int bestc = 0;
    for (const auto& bucket : buckets) {
        std::unordered_map<std::string, int> cnt;
        cnt.reserve(bucket.size() / 4);
        for (const auto& ip : bucket) ++cnt[ip];
        for (const auto& kv : cnt) {
            if (kv.second > bestc) {
                best = kv.first;
                bestc = kv.second;
            }
        }
    }
    return {best, bestc};
}

}  // namespace bucket
