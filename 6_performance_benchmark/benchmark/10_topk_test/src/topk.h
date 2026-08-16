#pragma once
// Top-K 方案集：数值与词频两族实现。
// 数值 Top-K：全排序 / partial_sort / nth_element / 局部淘汰 / 快速选择 / 最小堆。
#include <algorithm>
#include <cstddef>
#include <functional>
#include <queue>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace topk {

// ---------- 数值 Top-K（降序返回前 K 大） ----------
inline std::vector<int> by_full_sort(const std::vector<int>& a, int k) {
    std::vector<int> v = a;
    std::sort(v.begin(), v.end(), std::greater<>());
    v.resize(static_cast<size_t>(k));
    return v;
}

inline std::vector<int> by_partial_sort(const std::vector<int>& a, int k) {
    std::vector<int> v = a;
    std::partial_sort(v.begin(), v.begin() + k, v.end(), std::greater<>());
    v.resize(static_cast<size_t>(k));
    return v;
}

inline std::vector<int> by_nth_element(const std::vector<int>& a, int k) {
    std::vector<int> v = a;
    std::nth_element(v.begin(), v.begin() + (k - 1), v.end(), std::greater<>());
    v.resize(static_cast<size_t>(k));
    return v;
}

// 局部淘汰法（自 top100_100w.cpp 方案 1）：维护 K 个有序候选
inline std::vector<int> by_local_elimination(const std::vector<int>& a, int k) {
    if (static_cast<int>(a.size()) <= k) {
        std::vector<int> v = a;
        std::sort(v.begin(), v.end(), std::greater<>());
        return v;
    }
    std::vector<int> l(a.begin(), a.begin() + k);
    std::sort(l.begin(), l.end());  // 升序，l[0] 为最小
    for (size_t i = static_cast<size_t>(k); i < a.size(); ++i) {
        int x = a[i];
        if (x > l[0]) {
            l[0] = x;
            int j = 0;
            while (j + 1 < k && l[j] > l[j + 1]) {
                std::swap(l[j], l[j + 1]);
                ++j;
            }
        }
    }
    std::sort(l.begin(), l.end(), std::greater<>());
    return l;
}

// 最小堆单遍扫描
inline std::vector<int> by_min_heap(const std::vector<int>& a, int k) {
    if (static_cast<int>(a.size()) <= k) {
        std::vector<int> v = a;
        std::sort(v.begin(), v.end(), std::greater<>());
        return v;
    }
    std::priority_queue<int, std::vector<int>, std::greater<>> pq;
    for (int x : a) {
        if (static_cast<int>(pq.size()) < k) {
            pq.push(x);
        } else if (x > pq.top()) {
            pq.pop();
            pq.push(x);
        }
    }
    std::vector<int> out;
    out.reserve(static_cast<size_t>(k));
    while (!pq.empty()) {
        out.push_back(pq.top());
        pq.pop();
    }
    std::sort(out.begin(), out.end(), std::greater<>());
    return out;
}

// ---------- 词频 Top-K（自 top100_words.cpp 提取） ----------
inline std::vector<std::pair<std::string, int>> topk_from_map(
    const std::unordered_map<std::string, int>& mp, size_t k) {
    auto cmp = [](const std::pair<int, std::string>& a,
                  const std::pair<int, std::string>& b) {
        return a.first > b.first;  // 小根堆：频次小的在堆顶
    };
    std::priority_queue<std::pair<int, std::string>,
                        std::vector<std::pair<int, std::string>>, decltype(cmp)>
        pq(cmp);
    for (const auto& kv : mp) {
        int cnt = kv.second;
        if (pq.size() < k) {
            pq.emplace(cnt, kv.first);
        } else if (cnt > pq.top().first) {
            pq.pop();
            pq.emplace(cnt, kv.first);
        }
    }
    std::vector<std::pair<std::string, int>> res;
    while (!pq.empty()) {
        res.emplace_back(pq.top().second, pq.top().first);
        pq.pop();
    }
    std::reverse(res.begin(), res.end());
    return res;
}

inline std::vector<std::pair<std::string, int>> freq_by_sort(
    const std::unordered_map<std::string, int>& mp, size_t k) {
    std::vector<std::pair<std::string, int>> v(mp.begin(), mp.end());
    std::sort(v.begin(), v.end(),
              [](const auto& a, const auto& b) { return a.second > b.second; });
    v.resize(k);
    return v;
}

// 分桶词频 Top-K（内存模拟：按 hash % b 分桶，桶内 topk_from_map 取
// Top-K 后全局小根堆合并，对应落盘版的"hash 分桶写临时文件"路线）
inline std::vector<std::pair<std::string, int>> topk_from_map_bucketed(
    const std::vector<std::string>& words, size_t b, size_t k) {
    std::vector<std::unordered_map<std::string, int>> buckets(b);
    for (const auto& w : words) {
        ++buckets[std::hash<std::string>{}(w) % b][w];
    }
    auto cmp = [](const std::pair<int, std::string>& a,
                  const std::pair<int, std::string>& b) {
        return a.first > b.first;  // 小根堆：频次小的在堆顶
    };
    std::priority_queue<std::pair<int, std::string>,
                        std::vector<std::pair<int, std::string>>, decltype(cmp)>
        global_pq(cmp);
    for (const auto& bucket : buckets) {
        auto cand = topk_from_map(bucket, k);
        for (const auto& [w, c] : cand) {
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

}  // namespace topk
