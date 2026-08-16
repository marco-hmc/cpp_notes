#pragma once
// CowString
// COW：复制时只做引用计数 +1（O(1)），修改时若共享则 detach（O(L) 深拷贝）。
#include <memory>
#include <string>

namespace cow {

class CowString {
  public:
    explicit CowString(const std::string& str) : data(new std::string(str)) {}

    // 只读接口：不触发 detach
    [[nodiscard]] char first_char() const { return (*data)[0]; }
    [[nodiscard]] const std::string& get() const { return *data; }

    // 修改接口：共享时先 detach
    void modify_first() {
        if (!data.unique()) {
            data = std::make_shared<std::string>(*data);
        }
        (*data)[0] = 'x';
    }

  private:
    std::shared_ptr<std::string> data;
};

}  // namespace cow
