#pragma once
// SSOString
// 手写短字符串优化：长度 < 16 时存入对象内部缓冲，避免堆分配。
#include <cstddef>
#include <cstring>

namespace sso {

class SSOString {
  public:
    SSOString() : size_(0), is_long_(false) { buffer_.short_str[0] = '\0'; }

    explicit SSOString(const char* str) : size_(std::strlen(str)) {
        if (size_ < short_max_size) {
            std::strcpy(buffer_.short_str, str);
            is_long_ = false;
        } else {
            buffer_.long_str.ptr = new char[size_ + 1];
            std::strcpy(buffer_.long_str.ptr, str);
            buffer_.long_str.capacity = size_;
            is_long_ = true;
        }
    }

    SSOString(const SSOString& other) : size_(other.size_), is_long_(other.is_long_) {
        if (is_long_) {
            buffer_.long_str.ptr = new char[size_ + 1];
            std::strcpy(buffer_.long_str.ptr, other.buffer_.long_str.ptr);
            buffer_.long_str.capacity = size_;
        } else {
            std::strcpy(buffer_.short_str, other.buffer_.short_str);
        }
    }

    SSOString& operator=(const SSOString& other) {
        if (this != &other) {
            if (is_long_) {
                delete[] buffer_.long_str.ptr;
            }
            size_ = other.size_;
            is_long_ = other.is_long_;
            if (is_long_) {
                buffer_.long_str.ptr = new char[size_ + 1];
                std::strcpy(buffer_.long_str.ptr, other.buffer_.long_str.ptr);
                buffer_.long_str.capacity = size_;
            } else {
                std::strcpy(buffer_.short_str, other.buffer_.short_str);
            }
        }
        return *this;
    }

    ~SSOString() {
        if (is_long_) {
            delete[] buffer_.long_str.ptr;
        }
    }

    [[nodiscard]] const char* c_str() const {
        return is_long_ ? buffer_.long_str.ptr : buffer_.short_str;
    }

    [[nodiscard]] size_t size() const { return size_; }

  private:
    static const size_t short_max_size = 15;

    union Buffer {
        char short_str[short_max_size + 1];
        struct {
            char* ptr;
            size_t capacity;
        } long_str;
    } buffer_{};

    size_t size_;
    bool is_long_;
};

}  // namespace sso
