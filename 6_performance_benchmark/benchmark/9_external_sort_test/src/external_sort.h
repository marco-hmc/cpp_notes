#pragma once
// 外部排序内存模拟版。分 chunk 内排 + k 路归并，全部在内存中完成，隔离磁盘 I/O。
#include <algorithm>
#include <cstddef>
#include <functional>
#include <queue>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace external_sort {

// 分 chunk 内排 + 最小堆 k 路归并
inline std::vector<int> chunked_merge_sort(const std::vector<int>& data, size_t k) {
    size_t n = data.size();
    size_t chunk = (n + k - 1) / k;
    std::vector<std::vector<int>> runs;
    runs.reserve(k);
    for (size_t lo = 0; lo < n; lo += chunk) {
        size_t hi = std::min(lo + chunk, n);
        std::vector<int> run(data.begin() + static_cast<std::ptrdiff_t>(lo),
                             data.begin() + static_cast<std::ptrdiff_t>(hi));
        std::sort(run.begin(), run.end());
        runs.push_back(std::move(run));
    }

    // 最小堆归并
    using Node = std::pair<int, size_t>;  // (值, 所属 run 索引)
    std::priority_queue<Node, std::vector<Node>, std::greater<>> pq;
    std::vector<size_t> pos(runs.size(), 0);
    for (size_t i = 0; i < runs.size(); ++i) {
        if (!runs[i].empty()) pq.emplace(runs[i][0], i);
    }

    std::vector<int> out;
    out.reserve(n);
    while (!pq.empty()) {
        auto [val, idx] = pq.top();
        pq.pop();
        out.push_back(val);
        ++pos[idx];
        if (pos[idx] < runs[idx].size()) {
            pq.emplace(runs[idx][pos[idx]], idx);
        }
    }
    return out;
}

// 分桶查询 Top-K（内存模拟：按 hash % b 分桶，逐桶统计 + 全局小根堆合并，
// 对应落盘版的"hash 分桶写临时文件再逐桶统计"路线）
inline std::vector<std::pair<std::string, int>> query_topk_freq_bucketed(
    const std::vector<std::string>& queries, size_t b, size_t k) {
    std::vector<std::unordered_map<std::string, int>> buckets(b);
    for (const auto& q : queries) {
        ++buckets[std::hash<std::string>{}(q) % b][q];
    }
    auto cmp = [](const std::pair<int, std::string>& a,
                  const std::pair<int, std::string>& b) {
        return a.first > b.first;  // 小根堆：频次小的在堆顶
    };
    std::priority_queue<std::pair<int, std::string>,
                        std::vector<std::pair<int, std::string>>, decltype(cmp)>
        global_pq(cmp);
    for (const auto& bucket : buckets) {
        for (const auto& [w, c] : bucket) {
            if (global_pq.size() < k) {
                global_pq.emplace(c, w);
            } else if (c > global_pq.top().first) {
                global_pq.pop();
                global_pq.emplace(c, w);
            }
        }
    }
    std::vector<std::pair<std::string, int>> res;
    while (!global_pq.empty()) {
        res.emplace_back(global_pq.top().second, global_pq.top().first);
        global_pq.pop();
    }
    std::reverse(res.begin(), res.end());
    return res;
}

}  // namespace external_sort
