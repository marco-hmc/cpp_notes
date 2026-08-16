#pragma once
// 延迟计算
// 惰性队列：表达式以 std::function 存储，求值推迟到真正需要时。
#include <cstddef>
#include <functional>
#include <vector>

namespace late_eval {

class LateEvaluation {
  public:
    void add_task(const std::function<int()>& task) { tasks.push_back(task); }

    // 全量求值
    int evaluate_all() {
        int sum = 0;
        for (const auto& task : tasks) sum += task();
        return sum;
    }

    // 只求值前 k 个（模拟"只需要部分结果"的场景）
    int evaluate_first(size_t k) {
        int sum = 0;
        size_t n = k < tasks.size() ? k : tasks.size();
        for (size_t i = 0; i < n; ++i) sum += tasks[i]();
        return sum;
    }

  private:
    std::vector<std::function<int()>> tasks;
};

}  // namespace late_eval
