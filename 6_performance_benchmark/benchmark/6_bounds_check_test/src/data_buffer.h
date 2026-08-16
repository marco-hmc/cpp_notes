#pragma once
// DataBuffer
// 性能访问（无边界检查）vs 安全访问（if 检查，越界返回哨兵值——原版为 throw，
// benchmark 版改用哨兵以避免异常展开开销干扰测量）。
#include <cstddef>
#include <vector>

namespace bounds_check {

class DataBuffer {
  public:
    explicit DataBuffer(size_t sz)
        : data_(sz), raw_ptr_(data_.data()), size_(sz) {
        for (size_t i = 0; i < sz; ++i) {
            data_[i] = static_cast<int>(i);
        }
    }

    // 性能读 - 直接内存访问，无边界检查
    [[nodiscard]] int performance_read(size_t index) const noexcept {
        return raw_ptr_[index];
    }

    // 安全读 - if 边界检查，越界返回哨兵 -1
    [[nodiscard]] int checked_read(size_t index) const noexcept {
        if (index >= size_) return -1;
        return data_[index];
    }

    [[nodiscard]] size_t get_size() const { return size_; }

  private:
    std::vector<int> data_;
    int* raw_ptr_;
    size_t size_;
};

}  // namespace bounds_check
