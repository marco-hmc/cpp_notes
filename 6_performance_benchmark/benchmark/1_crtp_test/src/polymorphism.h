#pragma once
// 多态实现
// 核心接口：形状面积 area()，纯计算。
// 注意：make_shapes/make_variants 标记 noinline，阻止编译器内联工厂后做
//       devirtualization；对象半径随索引变化，防止 sum 被折叠为常量乘。
#include <cmath>
#include <cstddef>
#include <memory>
#include <variant>
#include <vector>

#if defined(__GNUC__) || defined(__clang__)
#define POLY_NOINLINE inline __attribute__((noinline))
#else
#define POLY_NOINLINE
#endif

namespace poly {

constexpr double kPi = 3.141592653589793;

// ---------- 运行时多态（虚函数） ----------
struct Shape {
    virtual ~Shape() = default;
    virtual double area() const = 0;
};
struct Circle : Shape {
    explicit Circle(double r) : r(r) {}
    double area() const override { return kPi * r * r; }
    double r;
};
struct Square : Shape {
    explicit Square(double s) : s(s) {}
    double area() const override { return s * s; }
    double s;
};

POLY_NOINLINE std::vector<std::unique_ptr<Shape>> make_shapes(size_t n) {
    std::vector<std::unique_ptr<Shape>> v;
    v.reserve(n);
    for (size_t i = 0; i < n; ++i) {
        if ((i * 2654435761U) % 3 == 0) {
            v.emplace_back(new Circle(1.0 + static_cast<double>(i % 7)));   // 半径随索引变化
        } else {
            v.emplace_back(new Square(1.0 + static_cast<double>(i % 7)));
        }
    }
    return v;
}

inline double sum_virtual(const std::vector<std::unique_ptr<Shape>>& v) {
    double s = 0;
    for (const auto& p : v) s += p->area();
    return s;
}

// ---------- CRTP 静态多态 ----------
template <typename Derived>
struct ShapeBase {
    double area() const { return static_cast<const Derived*>(this)->area_impl(); }
};
struct CircleCRTP : ShapeBase<CircleCRTP> {
    explicit CircleCRTP(double r) : r(r) {}
    double area_impl() const { return kPi * r * r; }
    double r;
};
struct SquareCRTP : ShapeBase<SquareCRTP> {
    explicit SquareCRTP(double s) : s(s) {}
    double area_impl() const { return s * s; }
    double s;
};

using ShapeVariant = std::variant<CircleCRTP, SquareCRTP>;

POLY_NOINLINE std::vector<ShapeVariant> make_variants(size_t n) {
    std::vector<ShapeVariant> v;
    v.reserve(n);
    for (size_t i = 0; i < n; ++i) {
        if ((i * 2654435761U) % 3 == 0) {
            v.emplace_back(CircleCRTP(1.0 + static_cast<double>(i % 7)));
        } else {
            v.emplace_back(SquareCRTP(1.0 + static_cast<double>(i % 7)));
        }
    }
    return v;
}

inline double sum_variant(const std::vector<ShapeVariant>& v) {
    double s = 0;
    for (const auto& x : v) {
        s += std::visit([](const auto& sh) { return sh.area(); }, x);
    }
    return s;
}

// ---------- 无多态基线 / 单类型 CRTP 上界参考 ----------
inline double sum_concrete(const std::vector<Circle>& v) {
    double s = 0;
    for (const auto& c : v) s += c.area();
    return s;
}
inline double sum_crtp_single(const std::vector<CircleCRTP>& v) {
    double s = 0;
    for (const auto& c : v) s += c.area();
    return s;
}

// ---------- operator== 的两种实现（case2 用） ----------
namespace RegularOperatorOverloading {
// 运行时多态：virtual isEqual + dynamic_cast
struct Base {
    virtual ~Base() = default;
    virtual bool isEqual(const Base& other) const = 0;
    friend bool operator==(const Base& lhs, const Base& rhs) {
        return lhs.isEqual(rhs);
    }
    friend bool operator!=(const Base& lhs, const Base& rhs) {
        return !(lhs == rhs);
    }
};
struct Derived : Base {
    explicit Derived(int i) : i_(i) {}
    bool isEqual(const Base& other) const override {
        const auto* other_derived = dynamic_cast<const Derived*>(&other);
        return other_derived != nullptr && i_ == other_derived->i_;
    }
    int i_;
};
}  // namespace RegularOperatorOverloading

namespace OperatorOverloadingByCRTP {
// CRTP：编译期分派，无虚表无 dynamic_cast
template <typename T>
struct Base {
    friend bool operator!=(const T& lhs, const T& rhs) { return !(lhs == rhs); }
};
struct Derived : Base<Derived> {
    explicit Derived(int i) : i_(i) {}
    friend bool operator==(const Derived& lhs, const Derived& rhs) {
        return lhs.i_ == rhs.i_;
    }
    int i_;
};
}  // namespace OperatorOverloadingByCRTP

}  // namespace poly
