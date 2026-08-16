#include <any>
#include <cstring>
#include <functional>
#include <iostream>
#include <memory>
#include <string>
#include <typeinfo>
#include <unordered_map>
#include <vector>

/*
====================================================================================================
                                Qt元对象系统简化实现教学演示
====================================================================================================

本demo展示了Qt元对象系统的核心工作原理：
1. 元信息的存储和组织（QMetaObject）
2. 属性系统的实现（QProperty）
3. 反射机制（通过字符串访问属性和方法）
4. 信号槽的元信息支持
5. 运行时类型信息（RTTI）

主要组件：
- MetaProperty: 属性元信息
- MetaMethod: 方法元信息
- MetaObject: 类的完整元信息
- QObject: 支持元对象系统的基类
- Property: 属性包装器，支持变更通知

核心机制：
- 静态元信息表存储
- 基于字符串的反射访问
- 属性变更通知系统
- 类型安全的属性访问

====================================================================================================
*/

// 前置声明
class QObject;
class MetaObject;

// ================================================================================================
// 1. 元信息基础类型定义
// ================================================================================================

// 属性访问标志
enum class PropertyFlag {
    Readable = 0x01,
    Writable = 0x02,
    Resettable = 0x04,
    Designable = 0x08,
    Scriptable = 0x10,
    Stored = 0x20,
    Editable = 0x40,
    User = 0x80
};

// 方法类型
enum class MethodType { Method = 0, Signal = 1, Slot = 2, Constructor = 3 };

// 参数信息
struct ParameterInfo {
    std::string name;
    std::string typeName;

    ParameterInfo(const std::string& n, const std::string& t)
        : name(n), typeName(t) {}
};

// ================================================================================================
// 2. 属性元信息类
// ================================================================================================

class MetaProperty {
  public:
    MetaProperty(
        const std::string& name, const std::string& typeName, QObject* obj,
        std::function<std::any()> getter,
        std::function<void(const std::any&)> setter,
        int flags = static_cast<int>(static_cast<int>(PropertyFlag::Readable) |
                                     static_cast<int>(PropertyFlag::Writable)))
        : m_name(name),
          m_typeName(typeName),
          m_object(obj),
          m_getter(getter),
          m_setter(setter),
          m_flags(flags) {}

    // 基本信息
    const std::string& name() const { return m_name; }
    const std::string& typeName() const { return m_typeName; }

    // 属性标志检查
    bool isReadable() const {
        return m_flags & static_cast<int>(PropertyFlag::Readable);
    }
    bool isWritable() const {
        return m_flags & static_cast<int>(PropertyFlag::Writable);
    }
    bool isResettable() const {
        return m_flags & static_cast<int>(PropertyFlag::Resettable);
    }
    bool isDesignable() const {
        return m_flags & static_cast<int>(PropertyFlag::Designable);
    }

    // 属性访问
    std::any read() const {
        if (!isReadable() || !m_getter) {
            throw std::runtime_error("Property '" + m_name +
                                     "' is not readable");
        }

        std::cout << "[MetaProperty] 读取属性 '" << m_name << "'" << std::endl;
        return m_getter();
    }

    bool write(const std::any& value) const {
        if (!isWritable() || !m_setter) {
            std::cout << "[MetaProperty] 属性 '" << m_name << "' 不可写"
                      << std::endl;
            return false;
        }

        std::cout << "[MetaProperty] 写入属性 '" << m_name << "'" << std::endl;
        try {
            m_setter(value);
            return true;
        } catch (const std::exception& e) {
            std::cout << "[MetaProperty] 写入失败: " << e.what() << std::endl;
            return false;
        }
    }

    // 调试信息
    void printInfo() const {
        std::cout << "  属性: " << m_typeName << " " << m_name;
        std::cout << " [";
        if (isReadable()) std::cout << "R";
        if (isWritable()) std::cout << "W";
        if (isResettable()) std::cout << "T";
        if (isDesignable()) std::cout << "D";
        std::cout << "]" << std::endl;
    }

  private:
    std::string m_name;
    std::string m_typeName;
    QObject* m_object;
    std::function<std::any()> m_getter;
    std::function<void(const std::any&)> m_setter;
    int m_flags;
};

// ================================================================================================
// 3. 方法元信息类
// ================================================================================================

class MetaMethod {
  public:
    MetaMethod(
        const std::string& name, const std::string& returnType,
        const std::vector<ParameterInfo>& parameters,
        MethodType type = MethodType::Method,
        std::function<std::any(const std::vector<std::any>&)> invoker = nullptr)
        : m_name(name),
          m_returnType(returnType),
          m_parameters(parameters),
          m_methodType(type),
          m_invoker(invoker) {}

    // 基本信息
    const std::string& name() const { return m_name; }
    const std::string& returnType() const { return m_returnType; }
    MethodType methodType() const { return m_methodType; }
    const std::vector<ParameterInfo>& parameters() const {
        return m_parameters;
    }

    // 方法签名
    std::string signature() const {
        std::string sig = m_returnType + " " + m_name + "(";
        for (size_t i = 0; i < m_parameters.size(); ++i) {
            if (i > 0) sig += ", ";
            sig += m_parameters[i].typeName + " " + m_parameters[i].name;
        }
        sig += ")";
        return sig;
    }

    // 方法调用
    std::any invoke(const std::vector<std::any>& args = {}) const {
        if (!m_invoker) {
            throw std::runtime_error("Method '" + m_name +
                                     "' is not invokable");
        }

        std::cout << "[MetaMethod] 调用方法: " << signature() << std::endl;

        if (args.size() != m_parameters.size()) {
            throw std::runtime_error("Parameter count mismatch");
        }

        return m_invoker(args);
    }

    // 调试信息
    void printInfo() const {
        std::string typeStr;
        switch (m_methodType) {
            case MethodType::Method:
                typeStr = "方法";
                break;
            case MethodType::Signal:
                typeStr = "信号";
                break;
            case MethodType::Slot:
                typeStr = "槽";
                break;
            case MethodType::Constructor:
                typeStr = "构造";
                break;
        }

        std::cout << "  " << typeStr << ": " << signature() << std::endl;
    }

  private:
    std::string m_name;
    std::string m_returnType;
    std::vector<ParameterInfo> m_parameters;
    MethodType m_methodType;
    std::function<std::any(const std::vector<std::any>&)> m_invoker;
};

// ================================================================================================
// 4. 元对象类 - 存储类的完整元信息
// ================================================================================================

class MetaObject {
  public:
    MetaObject(const std::string& className,
               const MetaObject* superClass = nullptr)
        : m_className(className), m_superClass(superClass) {
        std::cout << "[MetaObject] 创建元对象: " << className << std::endl;
    }

    // 基本信息
    const std::string& className() const { return m_className; }
    const MetaObject* superClass() const { return m_superClass; }

    // 属性管理
    void addProperty(std::unique_ptr<MetaProperty> property) {
        std::string name = property->name();
        m_properties[name] = std::move(property);
        std::cout << "[MetaObject] 添加属性: " << name << std::endl;
    }

    const MetaProperty* property(const std::string& name) const {
        auto it = m_properties.find(name);
        if (it != m_properties.end()) {
            return it->second.get();
        }

        // 检查父类
        if (m_superClass) {
            return m_superClass->property(name);
        }

        return nullptr;
    }

    std::vector<const MetaProperty*> properties() const {
        std::vector<const MetaProperty*> result;

        // 添加父类属性
        if (m_superClass) {
            auto parentProps = m_superClass->properties();
            result.insert(result.end(), parentProps.begin(), parentProps.end());
        }

        // 添加当前类属性
        for (const auto& pair : m_properties) {
            result.push_back(pair.second.get());
        }

        return result;
    }

    // 方法管理
    void addMethod(std::unique_ptr<MetaMethod> method) {
        std::string name = method->name();
        m_methods[name] = std::move(method);
        std::cout << "[MetaObject] 添加方法: " << name << std::endl;
    }

    const MetaMethod* method(const std::string& name) const {
        auto it = m_methods.find(name);
        if (it != m_methods.end()) {
            return it->second.get();
        }

        // 检查父类
        if (m_superClass) {
            return m_superClass->method(name);
        }

        return nullptr;
    }

    std::vector<const MetaMethod*> methods() const {
        std::vector<const MetaMethod*> result;

        // 添加父类方法
        if (m_superClass) {
            auto parentMethods = m_superClass->methods();
            result.insert(result.end(), parentMethods.begin(),
                          parentMethods.end());
        }

        // 添加当前类方法
        for (const auto& pair : m_methods) {
            result.push_back(pair.second.get());
        }

        return result;
    }

    // 调试信息
    void printInfo() const {
        std::cout << "\n=== 元对象信息: " << m_className << " ===" << std::endl;

        if (m_superClass) {
            std::cout << "父类: " << m_superClass->className() << std::endl;
        }

        std::cout << "属性:" << std::endl;
        auto props = properties();
        for (const auto* prop : props) {
            prop->printInfo();
        }

        std::cout << "方法:" << std::endl;
        auto meths = methods();
        for (const auto* method : meths) {
            method->printInfo();
        }
        std::cout << std::endl;
    }

  private:
    std::string m_className;
    const MetaObject* m_superClass;
    std::unordered_map<std::string, std::unique_ptr<MetaProperty>> m_properties;
    std::unordered_map<std::string, std::unique_ptr<MetaMethod>> m_methods;
};

// ================================================================================================
// 5. QObject基类 - 支持元对象系统
// ================================================================================================

class QObject {
  public:
    QObject(QObject* parent = nullptr) : m_parent(parent) {
        if (m_parent) {
            m_parent->m_children.push_back(this);
        }

        std::cout << "[QObject] 创建对象" << std::endl;
    }

    virtual ~QObject() {
        std::cout << "[QObject] 销毁对象" << std::endl;

        // 清理子对象
        for (auto child : m_children) {
            delete child;
        }
        m_children.clear();

        // 从父对象中移除
        if (m_parent) {
            auto& siblings = m_parent->m_children;
            siblings.erase(std::remove(siblings.begin(), siblings.end(), this),
                           siblings.end());
        }
    }

    // 元对象访问
    virtual const MetaObject* metaObject() const = 0;

    // 属性系统接口
    bool setProperty(const std::string& name, const std::any& value) {
        const MetaProperty* prop = metaObject()->property(name);
        if (!prop) {
            std::cout << "[QObject] 未找到属性: " << name << std::endl;
            return false;
        }

        return prop->write(value);
    }

    std::any property(const std::string& name) const {
        const MetaProperty* prop = metaObject()->property(name);
        if (!prop) {
            std::cout << "[QObject] 未找到属性: " << name << std::endl;
            return std::any{};
        }

        return prop->read();
    }

    // 方法调用接口
    std::any invokeMethod(const std::string& methodName,
                          const std::vector<std::any>& args = {}) {
        const MetaMethod* method = metaObject()->method(methodName);
        if (!method) {
            std::cout << "[QObject] 未找到方法: " << methodName << std::endl;
            return std::any{};
        }

        return method->invoke(args);
    }

    // 对象树管理
    QObject* parent() const { return m_parent; }
    const std::vector<QObject*>& children() const { return m_children; }

    // 调试信息
    void dumpObjectInfo() const { metaObject()->printInfo(); }

  protected:
    QObject* m_parent;
    std::vector<QObject*> m_children;
};

// ================================================================================================
// 6. 属性包装器 - 支持变更通知的属性
// ================================================================================================

template <typename T>
class Property {
  public:
    Property() = default;
    Property(const T& value) : m_value(value) {}

    // 获取值
    const T& value() const { return m_value; }
    operator const T&() const { return m_value; }

    // 设置值（带通知）
    Property& operator=(const T& newValue) {
        if (m_value != newValue) {
            T oldValue = m_value;
            m_value = newValue;

            std::cout << "[Property] 属性值变更: " << oldValue << " -> "
                      << newValue << std::endl;

            // 触发变更通知
            if (m_changeCallback) {
                m_changeCallback(oldValue, newValue);
            }
        }
        return *this;
    }

    // 设置变更回调
    void setChangeCallback(std::function<void(const T&, const T&)> callback) {
        m_changeCallback = callback;
    }

    // 绑定到另一个属性
    void bindTo(const Property<T>& other) {
        m_value = other.m_value;
        // 这里可以实现更复杂的绑定逻辑
    }

  private:
    T m_value{};
    std::function<void(const T&, const T&)> m_changeCallback;
};

// ================================================================================================
// 7. 具体类实现示例 - 演示元对象系统的使用
// ================================================================================================

// 简单的Person类
class Person : public QObject {
  public:
    // 属性定义
    Property<std::string> name;
    Property<int> age;
    Property<std::string> email;

    Person(QObject* parent = nullptr) : QObject(parent) {
        name = "Unknown";
        age = 0;
        email = "";

        // 设置属性变更监听
        name.setChangeCallback(
            [this](const std::string& old, const std::string& newVal) {
                std::cout << "[Person] 姓名变更: " << old << " -> " << newVal
                          << std::endl;
                nameChanged(newVal);
            });

        age.setChangeCallback([this](int old, int newVal) {
            std::cout << "[Person] 年龄变更: " << old << " -> " << newVal
                      << std::endl;
            ageChanged(newVal);
        });
    }

    // 元对象定义
    const MetaObject* metaObject() const override { return &staticMetaObject; }

    // 模拟信号发出
    void emit_nameChanged(const std::string& name) const {
        std::cout << "[Person] 发出信号 nameChanged: " << name << std::endl;
    }

    void emit_ageChanged(int age) const {
        std::cout << "[Person] 发出信号 ageChanged: " << age << std::endl;
    }

    // 公共槽函数
    void setPersonInfo(const std::string& newName, int newAge) {
        std::cout << "[Person] 设置个人信息: " << newName << ", " << newAge
                  << std::endl;
        name = newName;
        age = newAge;
    }

    void printInfo() const {
        std::cout << "[Person] 姓名: " << name.value()
                  << ", 年龄: " << age.value() << ", 邮箱: " << email.value()
                  << std::endl;
    }

    // 静态元对象
    static MetaObject staticMetaObject;

  private:
    // 简化的信号实现
    void emit(const std::string& signal) const {
        std::cout << "[Person] 发出信号: " << signal << std::endl;
    }

    void nameChanged(const std::string& name) const { emit_nameChanged(name); }
    void ageChanged(int age) const { emit_ageChanged(age); }
};

// 初始化Person的静态元对象
MetaObject Person::staticMetaObject("Person");

// Employee类，继承自Person
class Employee : public Person {
  public:
    Property<std::string> department;
    Property<double> salary;

    Employee(QObject* parent = nullptr) : Person(parent) {
        department = "Unknown";
        salary = 0.0;
    }

    const MetaObject* metaObject() const override { return &staticMetaObject; }

    void printEmployeeInfo() const {
        printInfo();
        std::cout << "[Employee] 部门: " << department.value()
                  << ", 薪资: " << salary.value() << std::endl;
    }

    static MetaObject staticMetaObject;
};

MetaObject Employee::staticMetaObject("Employee", &Person::staticMetaObject);

// ================================================================================================
// 8. 元对象初始化 - 模拟MOC (Meta Object Compiler) 的工作
// ================================================================================================

void initializeMetaObjects() {
    std::cout << "\n[MetaSystem] 初始化元对象系统..." << std::endl;

    // 初始化Person元对象
    {
        auto& metaObj = Person::staticMetaObject;

        // 添加属性（这通常由MOC自动生成）
        metaObj.addProperty(std::make_unique<MetaProperty>(
            "name", "std::string", nullptr,
            []() -> std::any { return std::string("getter"); },
            [](const std::any&) { /* setter */ }));

        metaObj.addProperty(std::make_unique<MetaProperty>(
            "age", "int", nullptr, []() -> std::any { return 0; },
            [](const std::any&) { /* setter */ }));

        metaObj.addProperty(std::make_unique<MetaProperty>(
            "email", "std::string", nullptr,
            []() -> std::any { return std::string("getter"); },
            [](const std::any&) { /* setter */ }));

        // 添加方法
        metaObj.addMethod(std::make_unique<MetaMethod>(
            "setPersonInfo", "void",
            std::vector<ParameterInfo>{{"name", "std::string"}, {"age", "int"}},
            MethodType::Slot));

        metaObj.addMethod(std::make_unique<MetaMethod>(
            "printInfo", "void", std::vector<ParameterInfo>{},
            MethodType::Method));

        // 添加信号
        metaObj.addMethod(std::make_unique<MetaMethod>(
            "nameChanged", "void",
            std::vector<ParameterInfo>{{"name", "std::string"}},
            MethodType::Signal));

        metaObj.addMethod(std::make_unique<MetaMethod>(
            "ageChanged", "void", std::vector<ParameterInfo>{{"age", "int"}},
            MethodType::Signal));
    }

    // 初始化Employee元对象
    {
        auto& metaObj = Employee::staticMetaObject;

        metaObj.addProperty(std::make_unique<MetaProperty>(
            "department", "std::string", nullptr,
            []() -> std::any { return std::string("getter"); },
            [](const std::any&) { /* setter */ }));

        metaObj.addProperty(std::make_unique<MetaProperty>(
            "salary", "double", nullptr, []() -> std::any { return 0.0; },
            [](const std::any&) { /* setter */ }));

        metaObj.addMethod(std::make_unique<MetaMethod>(
            "printEmployeeInfo", "void", std::vector<ParameterInfo>{},
            MethodType::Method));
    }

    std::cout << "[MetaSystem] 元对象系统初始化完成" << std::endl;
}

// ================================================================================================
// 9. 演示程序 - 完整的元对象系统使用
// ================================================================================================

void demonstrateBasicMetaSystem() {
    std::cout << "\n========================================" << std::endl;
    std::cout << "       基础元对象系统演示" << std::endl;
    std::cout << "========================================" << std::endl;

    // 创建对象
    auto person = std::make_unique<Person>();

    std::cout << "\n--- 显示元对象信息 ---" << std::endl;
    person->dumpObjectInfo();

    std::cout << "\n--- 测试属性系统 ---" << std::endl;

    // 直接设置属性
    person->name = "张三";
    person->age = 25;
    person->email = "zhangsan@example.com";

    person->printInfo();

    std::cout << "\n--- 测试反射属性访问 ---" << std::endl;

    // 通过反射设置属性（简化版本）
    person->setProperty("name", std::string("李四"));

    // 通过反射读取属性（简化版本）
    try {
        auto nameValue = person->property("name");
        // 注意：这里简化了类型转换
        std::cout << "[反射] 读取到name属性" << std::endl;
    } catch (const std::exception& e) {
        std::cout << "[反射] 属性访问失败: " << e.what() << std::endl;
    }

    std::cout << "\n--- 测试方法调用 ---" << std::endl;

    // 通过反射调用方法
    person->invokeMethod("printInfo");
}

void demonstrateInheritance() {
    std::cout << "\n========================================" << std::endl;
    std::cout << "       继承和元对象演示" << std::endl;
    std::cout << "========================================" << std::endl;

    auto employee = std::make_unique<Employee>();

    std::cout << "\n--- Employee元对象信息 ---" << std::endl;
    employee->dumpObjectInfo();

    std::cout << "\n--- 设置Employee属性 ---" << std::endl;

    // 设置继承的属性
    employee->name = "王五";
    employee->age = 30;
    employee->email = "wangwu@company.com";

    // 设置Employee特有属性
    employee->department = "技术部";
    employee->salary = 8000.0;

    employee->printEmployeeInfo();
}

void demonstratePropertyBinding() {
    std::cout << "\n========================================" << std::endl;
    std::cout << "       属性绑定演示" << std::endl;
    std::cout << "========================================" << std::endl;

    auto person1 = std::make_unique<Person>();
    auto person2 = std::make_unique<Person>();

    person1->name = "源对象";
    person1->age = 20;

    std::cout << "\n--- 属性变更监听 ---" << std::endl;

    // 设置属性变更监听
    person1->age.setChangeCallback([](int oldAge, int newAge) {
        std::cout << "[监听器] 年龄从 " << oldAge << " 变更为 " << newAge
                  << std::endl;
        if (newAge >= 18) {
            std::cout << "[监听器] 已成年!" << std::endl;
        }
    });

    // 触发属性变更
    person1->age = 17;
    person1->age = 18;
    person1->age = 25;
}

void demonstrateRuntimeReflection() {
    std::cout << "\n========================================" << std::endl;
    std::cout << "       运行时反射演示" << std::endl;
    std::cout << "========================================" << std::endl;

    auto person = std::make_unique<Person>();

    std::cout << "\n--- 枚举所有属性 ---" << std::endl;

    auto properties = person->metaObject()->properties();
    for (const auto* prop : properties) {
        std::cout << "发现属性: " << prop->name() << " (" << prop->typeName()
                  << ")" << std::endl;
    }

    std::cout << "\n--- 枚举所有方法 ---" << std::endl;

    auto methods = person->metaObject()->methods();
    for (const auto* method : methods) {
        std::cout << "发现方法: " << method->signature() << std::endl;
    }

    std::cout << "\n--- 动态类型检查 ---" << std::endl;

    QObject* obj = person.get();
    const MetaObject* meta = obj->metaObject();

    std::cout << "对象类型: " << meta->className() << std::endl;

    // 检查继承关系
    const MetaObject* current = meta;
    std::cout << "继承链: ";
    while (current) {
        std::cout << current->className();
        current = current->superClass();
        if (current) std::cout << " <- ";
    }
    std::cout << std::endl;
}

int main() {
    std::cout << "Qt元对象系统原理演示程序" << std::endl;
    std::cout << "========================" << std::endl;

    // 初始化元对象系统
    initializeMetaObjects();

    // 演示1：基础元对象系统
    demonstrateBasicMetaSystem();

    // 演示2：继承和元对象
    demonstrateInheritance();

    // 演示3：属性绑定
    demonstratePropertyBinding();

    // 演示4：运行时反射
    demonstrateRuntimeReflection();

    std::cout << "\n重要提示：" << std::endl;
    std::cout << "1. 元对象存储类的完整结构信息" << std::endl;
    std::cout << "2. 属性系统支持类型安全的反射访问" << std::endl;
    std::cout << "3. 方法信息包含签名和调用能力" << std::endl;
    std::cout << "4. 继承关系在元对象中得到保持" << std::endl;
    std::cout << "5. 运行时可以动态查询和操作对象" << std::endl;

    std::cout << "\n程序结束" << std::endl;
    return 0;
}
