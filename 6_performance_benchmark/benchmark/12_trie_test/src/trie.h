#pragma once
// Trie 去重。
// 与原版一致：子节点用 unordered_map<char, TrieNode*>。
#include <cstddef>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace trie {

struct TrieNode {
    bool end = false;
    std::unordered_map<char, TrieNode*> next;
};

class SimpleTrie {
  public:
    SimpleTrie() : root_(new TrieNode()) {}
    ~SimpleTrie() { clear(root_); }
    SimpleTrie(const SimpleTrie&) = delete;
    SimpleTrie& operator=(const SimpleTrie&) = delete;
    SimpleTrie(SimpleTrie&&) = delete;
    SimpleTrie& operator=(SimpleTrie&&) = delete;

    // 返回 true 表示这是第一次插入（第一次出现）
    bool insert_once(const std::string& s) {
        TrieNode* p = root_;
        for (char c : s) {
            auto it = p->next.find(c);
            if (it == p->next.end()) {
                it = p->next.emplace(c, new TrieNode()).first;
            }
            p = it->second;
        }
        if (p->end) return false;
        p->end = true;
        return true;
    }

  private:
    TrieNode* root_;
    static void clear(TrieNode* p) {
        if (p == nullptr) return;
        for (auto& kv : p->next) clear(kv.second);
        delete p;
    }
};

// unordered_set 去重（基线）：返回去重后的数量
inline size_t dedup_set_count(const std::vector<std::string>& strs) {
    std::unordered_set<std::string> seen;
    seen.reserve(strs.size());
    for (const auto& s : strs) seen.insert(s);
    return seen.size();
}

// Trie 去重：返回去重后的数量
inline size_t dedup_trie_count(const std::vector<std::string>& strs) {
    SimpleTrie trie;
    size_t unique = 0;
    for (const auto& s : strs) {
        if (trie.insert_once(s)) ++unique;
    }
    return unique;
}

}  // namespace trie
