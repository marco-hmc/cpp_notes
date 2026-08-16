#pragma once
// VecWrapper
// 用 optional + reference_wrapper 提供"可能失败"的安全访问接口。
#include <cstddef>
#include <functional>
#include <optional>
#include <vector>

namespace vec_wrapper {

class VecWrapper {
  public:
    explicit VecWrapper(const std::vector<int>& vec) : vec_(vec) {}

    std::optional<std::reference_wrapper<int>> get(size_t index) {
        if (index < vec_.size()) {
            return vec_[index];  // 隐式构造 optional<reference_wrapper<int>>
        }
        return std::nullopt;
    }

  private:
    std::vector<int> vec_;
};

}  // namespace vec_wrapper
