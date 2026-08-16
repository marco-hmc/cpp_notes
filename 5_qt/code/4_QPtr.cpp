#include <algorithm>
#include <iostream>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

/*
====================================================================================================
                                Qt QPointer 弱引用系统简化实现教学演示
====================================================================================================

本demo展示了Qt QPointer的核心工作原理：
1. 弱引用的概念和实现机制
2. 对象销毁时的自动失效机制
3. 守卫者模式的实现
4. 避免悬空指针的安全访问

主要组件：
- QObject: 被观察的对象基类，维护观察者列表
- QPointerBase: 弱引用基类，实现观察者接口
- QPointer<T>: 类型安全的弱引用模板类
- GuardRegistry: 全局守卫者注册表

核心机制：
- 观察者模式：QPointer作为观察者，QObject作为被观察者
- 自动失效：对象销毁时通知所有QPointer实例
- 空指针安全：QPointer失效后自动变为nullptr

====================================================================================================
*/

// 前置声明
class QObject;

// (Removed duplicate QPointerBase definition)

// ================================================================================================
// 1. 守卫者注册表 - 管理弱引用关系
// ================================================================================================

class GuardRegistry {
  public:
    static GuardRegistry& instance() {
        static GuardRegistry registry;
        return registry;
    }

    // 注册守卫者到对象
    void addGuard(QObject* object, QPointerBase* guard) {
        if (object && guard) {
            m_guards[object].insert(guard);
            std::cout << "[GuardRegistry] 注册守卫者到对象: " << object
                      << std::endl;
        }
    }

    // 从对象移除守卫者
    void removeGuard(QObject* object, QPointerBase* guard) {
        if (object && guard) {
            auto it = m_guards.find(object);
            if (it != m_guards.end()) {
                it->second.erase(guard);
                if (it->second.empty()) {
                    m_guards.erase(it);
                }
                std::cout << "[GuardRegistry] 移除守卫者: " << object
                          << std::endl;
            }
        }
    }

    // 对象销毁时通知所有守卫者
    void notifyObjectDestroyed(QObject* object) {
        auto it = m_guards.find(object);
        if (it != m_guards.end()) {
            std::cout << "[GuardRegistry] 通知 " << it->second.size()
                      << " 个守卫者对象已销毁: " << object << std::endl;

            // 通知所有守卫者
            for (QPointerBase* guard : it->second) {
                guard->objectDestroyed();
            }

            // 清理注册表
            m_guards.erase(it);
        }
    }

    // 获取对象的守卫者数量
    size_t getGuardCount(QObject* object) const {
        auto it = m_guards.find(object);
        return it != m_guards.end() ? it->second.size() : 0;
    }

    // 调试信息
    void printRegistry() const {
        std::cout << "\n=== 守卫者注册表状态 ===" << std::endl;
        for (const auto& pair : m_guards) {
            std::cout << "对象 " << pair.first << " 有 " << pair.second.size()
                      << " 个守卫者" << std::endl;
        }
        std::cout << "总计: " << m_guards.size() << " 个被守卫的对象"
                  << std::endl;
    }

  private:
    std::unordered_map<QObject*, std::unordered_set<QPointerBase*>> m_guards;
};

// ================================================================================================
// 2. QPointer基类 - 弱引用实现基础
// ================================================================================================

class QPointerBase {
  public:
    QPointerBase() : m_object(nullptr) {}

    QPointerBase(QObject* object) : m_object(nullptr) { setObject(object); }

    QPointerBase(const QPointerBase& other) : m_object(nullptr) {
        setObject(other.m_object);
    }

    QPointerBase& operator=(const QPointerBase& other) {
        if (this != &other) {
            setObject(other.m_object);
        }
        return *this;
    }

    virtual ~QPointerBase() { setObject(nullptr); }

    // 设置被观察的对象
    void setObject(QObject* object) {
        if (m_object == object) {
            return;
        }

        // 从旧对象注销
        if (m_object) {
            GuardRegistry::instance().removeGuard(m_object, this);
        }

        // 注册到新对象
        m_object = object;
        if (m_object) {
            GuardRegistry::instance().addGuard(m_object, this);
        }
    }

    // 获取当前对象指针
    QObject* data() const { return m_object; }

    // 检查是否为空
    bool isNull() const { return m_object == nullptr; }

    // 对象销毁通知（由GuardRegistry调用）
    void objectDestroyed() {
        std::cout << "[QPointerBase] 收到对象销毁通知，清空指针" << std::endl;
        m_object = nullptr;  // 自动失效
    }

    // 清空指针
    void clear() { setObject(nullptr); }

  protected:
    QObject* m_object;
};

// ================================================================================================
// 2. QPointer基类 - 弱引用实现基础
// ================================================================================================

class QPointerBase {
  public:
    QPointerBase() : m_object(nullptr) {}

    QPointerBase(QObject* object) : m_object(nullptr) { setObject(object); }

    QPointerBase(const QPointerBase& other) : m_object(nullptr) {
        setObject(other.m_object);
    }

    QPointerBase& operator=(const QPointerBase& other) {
        if (this != &other) {
            setObject(other.m_object);
        }
        return *this;
    }

    virtual ~QPointerBase() { setObject(nullptr); }

    // 设置被观察的对象
    void setObject(QObject* object) {
        if (m_object == object) {
            return;
        }

        // 从旧对象注销
        if (m_object) {
            GuardRegistry::instance().removeGuard(m_object, this);
        }

        // 注册到新对象
        m_object = object;
        if (m_object) {
            GuardRegistry::instance().addGuard(m_object, this);
        }
    }

    // 获取当前对象指针
    QObject* data() const { return m_object; }

    // 检查是否为空
    bool isNull() const { return m_object == nullptr; }

    // 对象销毁通知（由GuardRegistry调用）
    void objectDestroyed() {
        std::cout << "[QPointerBase] 收到对象销毁通知，清空指针" << std::endl;
        m_object = nullptr;  // 自动失效
    }

    // 清空指针
    void clear() { setObject(nullptr); }

  protected:
    QObject* m_object;
};

// ================================================================================================
// 3. QObject基类 - 支持弱引用的对象
// ================================================================================================

class QObject {
  public:
    QObject(const std::string& name = "QObject") : m_objectName(name) {
        std::cout << "[QObject] 创建对象: " << m_objectName
                  << " (地址: " << this << ")" << std::endl;
    }

    virtual ~QObject() {
        std::cout << "[QObject] 开始销毁对象: " << m_objectName
                  << " (地址: " << this << ")" << std::endl;

        // 通知所有守卫者对象即将销毁
        GuardRegistry::instance().notifyObjectDestroyed(this);

        std::cout << "[QObject] 对象销毁完成: " << m_objectName << std::endl;
    }

    const std::string& objectName() const { return m_objectName; }
    void setObjectName(const std::string& name) { m_objectName = name; }

    // 获取当前守卫者数量
    size_t getGuardCount() const {
        return GuardRegistry::instance().getGuardCount(
            const_cast<QObject*>(this));
    }

  protected:
    std::string m_objectName;
};

// ================================================================================================
// 4. QPointer模板类 - 类型安全的弱引用
// ================================================================================================

template <typename T>
class QPointer : public QPointerBase {
  public:
    // 构造函数
    QPointer() : QPointerBase() {}

    QPointer(T* object) : QPointerBase(object) {}

    QPointer(const QPointer<T>& other) : QPointerBase(other) {}

    // 赋值操作符
    QPointer<T>& operator=(T* object) {
        setObject(object);
        return *this;
    }

    QPointer<T>& operator=(const QPointer<T>& other) {
        QPointerBase::operator=(other);
        return *this;
    }

    // 类型安全的访问方法
    T* data() const { return static_cast<T*>(m_object); }

    T* operator->() const { return data(); }

    T& operator*() const {
        T* ptr = data();
        if (!ptr) {
            throw std::runtime_error("QPointer: 尝试解引用空指针");
        }
        return *ptr;
    }

    // 类型转换操作符
    operator T*() const { return data(); }

    // 比较操作符
    bool operator==(const QPointer<T>& other) const {
        return data() == other.data();
    }

    bool operator!=(const QPointer<T>& other) const {
        return data() != other.data();
    }

    bool operator==(T* object) const { return data() == object; }

    bool operator!=(T* object) const { return data() != object; }

    // 布尔转换
    explicit operator bool() const { return !isNull(); }

    // 调试信息
    void printInfo() const {
        std::cout << "[QPointer] 指向: " << (data() ? "有效对象" : "nullptr")
                  << " (地址: " << data() << ")" << std::endl;
    }
};

// ================================================================================================
// 5. 具体类实现 - 演示弱引用的使用
// ================================================================================================

// Widget类 - 模拟Qt控件
class Widget : public QObject {
  public:
    Widget(const std::string& name)
        : QObject("Widget[" + name + "]"), m_visible(true) {}

    void setVisible(bool visible) {
        m_visible = visible;
        std::cout << "[Widget] " << objectName()
                  << " 可见性: " << (visible ? "显示" : "隐藏") << std::endl;
    }

    bool isVisible() const { return m_visible; }

    void doSomething() {
        std::cout << "[Widget] " << objectName() << " 执行某些操作"
                  << std::endl;
    }

  private:
    bool m_visible;
};

// Window类 - 模拟窗口
class Window : public QObject {
  public:
    Window(const std::string& title) : QObject("Window[" + title + "]") {}

    void show() {
        std::cout << "[Window] " << objectName() << " 显示窗口" << std::endl;
    }

    void close() {
        std::cout << "[Window] " << objectName() << " 关闭窗口" << std::endl;
    }

    void update() {
        std::cout << "[Window] " << objectName() << " 更新窗口内容"
                  << std::endl;
    }
};

// ================================================================================================
// 6. 高级特性演示
// ================================================================================================

// 弱引用管理器 - 管理多个弱引用
class WeakReferenceManager {
  public:
    template <typename T>
    void addReference(const std::string& name, QPointer<T> ptr) {
        m_references[name] = std::make_shared<QPointerHolder<T>>(ptr);
        std::cout << "[WeakRefManager] 添加弱引用: " << name << std::endl;
    }

    void removeReference(const std::string& name) {
        auto it = m_references.find(name);
        if (it != m_references.end()) {
            m_references.erase(it);
            std::cout << "[WeakRefManager] 移除弱引用: " << name << std::endl;
        }
    }

    void checkReferences() {
        std::cout << "\n=== 弱引用状态检查 ===" << std::endl;
        for (const auto& pair : m_references) {
            bool isValid = pair.second->isValid();
            std::cout << "引用 '" << pair.first
                      << "': " << (isValid ? "有效" : "已失效") << std::endl;
        }
    }

    void cleanupInvalidReferences() {
        std::cout << "\n[WeakRefManager] 清理失效的弱引用..." << std::endl;
        auto it = m_references.begin();
        while (it != m_references.end()) {
            if (!it->second->isValid()) {
                std::cout << "清理失效引用: " << it->first << std::endl;
                it = m_references.erase(it);
            } else {
                ++it;
            }
        }
    }

  private:
    // 类型擦除的弱引用容器
    class IPointerHolder {
      public:
        virtual ~IPointerHolder() = default;
        virtual bool isValid() const = 0;
    };

    template <typename T>
    class QPointerHolder : public IPointerHolder {
      public:
        QPointerHolder(QPointer<T> ptr) : m_ptr(ptr) {}
        bool isValid() const override { return !m_ptr.isNull(); }

      private:
        QPointer<T> m_ptr;
    };

    std::unordered_map<std::string, std::shared_ptr<IPointerHolder>>
        m_references;
};

// 智能删除器 - 延迟删除支持
class DeferredDeleter {
  public:
    template <typename T>
    void deleteLater(T* object) {
        if (object) {
            m_pendingDeletes.push_back(std::unique_ptr<QObject>(object));
            std::cout << "[DeferredDeleter] 对象标记为延迟删除: "
                      << object->objectName() << std::endl;
        }
    }

    void processPendingDeletes() {
        std::cout << "\n[DeferredDeleter] 处理 " << m_pendingDeletes.size()
                  << " 个待删除对象" << std::endl;
        m_pendingDeletes.clear();  // 自动调用析构函数
        std::cout << "[DeferredDeleter] 延迟删除完成" << std::endl;
    }

  private:
    std::vector<std::unique_ptr<QObject>> m_pendingDeletes;
};

// ================================================================================================
// 7. 演示程序 - 完整的弱引用使用示例
// ================================================================================================

void demonstrateBasicQPointer() {
    std::cout << "\n========================================" << std::endl;
    std::cout << "       基础QPointer演示" << std::endl;
    std::cout << "========================================" << std::endl;

    // 创建对象和弱引用
    auto widget = new Widget("MainWidget");
    QPointer<Widget> weakRef1(widget);
    QPointer<Widget> weakRef2 = widget;

    std::cout << "\n--- 创建弱引用后的状态 ---" << std::endl;
    weakRef1.printInfo();
    weakRef2.printInfo();
    std::cout << "对象守卫者数量: " << widget->getGuardCount() << std::endl;

    std::cout << "\n--- 通过弱引用访问对象 ---" << std::endl;
    if (weakRef1) {
        weakRef1->doSomething();
        weakRef1->setVisible(false);
    }

    if (weakRef2) {
        std::cout << "Widget可见性: " << weakRef2->isVisible() << std::endl;
    }

    std::cout << "\n--- 销毁对象 ---" << std::endl;
    delete widget;

    std::cout << "\n--- 对象销毁后的弱引用状态 ---" << std::endl;
    weakRef1.printInfo();
    weakRef2.printInfo();

    // 尝试访问已销毁的对象
    if (!weakRef1) {
        std::cout << "弱引用1已失效，安全避免悬空指针访问" << std::endl;
    }

    if (!weakRef2) {
        std::cout << "弱引用2已失效，安全避免悬空指针访问" << std::endl;
    }
}

void demonstrateMultipleReferences() {
    std::cout << "\n========================================" << std::endl;
    std::cout << "       多重弱引用演示" << std::endl;
    std::cout << "========================================" << std::endl;

    auto window = new Window("主窗口");

    // 创建多个弱引用
    std::vector<QPointer<Window>> weakRefs;
    for (int i = 0; i < 5; ++i) {
        weakRefs.emplace_back(window);
        std::cout << "创建弱引用 #" << i + 1 << std::endl;
    }

    std::cout << "\n对象守卫者数量: " << window->getGuardCount() << std::endl;
    GuardRegistry::instance().printRegistry();

    std::cout << "\n--- 通过不同弱引用访问对象 ---" << std::endl;
    for (size_t i = 0; i < weakRefs.size(); ++i) {
        if (weakRefs[i]) {
            std::cout << "弱引用 #" << i + 1 << " 调用方法" << std::endl;
            weakRefs[i]->update();
        }
    }

    std::cout << "\n--- 销毁对象 ---" << std::endl;
    delete window;

    std::cout << "\n--- 检查所有弱引用状态 ---" << std::endl;
    for (size_t i = 0; i < weakRefs.size(); ++i) {
        std::cout << "弱引用 #" << i + 1 << ": "
                  << (weakRefs[i] ? "有效" : "已失效") << std::endl;
    }

    GuardRegistry::instance().printRegistry();
}

void demonstrateWeakReferenceManager() {
    std::cout << "\n========================================" << std::endl;
    std::cout << "       弱引用管理器演示" << std::endl;
    std::cout << "========================================" << std::endl;

    WeakReferenceManager manager;

    // 创建对象
    auto widget1 = new Widget("Widget1");
    auto widget2 = new Widget("Widget2");
    auto window1 = new Window("Window1");

    // 添加到管理器
    manager.addReference("mainWidget", QPointer<Widget>(widget1));
    manager.addReference("sideWidget", QPointer<Widget>(widget2));
    manager.addReference("primaryWindow", QPointer<Window>(window1));

    std::cout << "\n--- 初始状态检查 ---" << std::endl;
    manager.checkReferences();

    std::cout << "\n--- 删除部分对象 ---" << std::endl;
    delete widget1;

    manager.checkReferences();

    std::cout << "\n--- 删除更多对象 ---" << std::endl;
    delete window1;

    manager.checkReferences();
    manager.cleanupInvalidReferences();

    std::cout << "\n--- 清理后再次检查 ---" << std::endl;
    manager.checkReferences();

    // 清理剩余对象
    delete widget2;
}

void demonstrateDeferredDeletion() {
    std::cout << "\n========================================" << std::endl;
    std::cout << "       延迟删除演示" << std::endl;
    std::cout << "========================================" << std::endl;

    DeferredDeleter deleter;

    // 创建对象和弱引用
    auto widget = new Widget("ToBeDeleted");
    QPointer<Widget> weakRef(widget);

    std::cout << "\n--- 标记对象为延迟删除 ---" << std::endl;
    weakRef.printInfo();
    deleter.deleteLater(widget);

    // 对象还未真正删除
    std::cout << "\n--- 延迟删除期间的状态 ---" << std::endl;
    weakRef.printInfo();
    if (weakRef) {
        std::cout << "对象仍然可以访问: " << weakRef->objectName() << std::endl;
    }

    std::cout << "\n--- 处理延迟删除 ---" << std::endl;
    deleter.processPendingDeletes();

    std::cout << "\n--- 删除后的弱引用状态 ---" << std::endl;
    weakRef.printInfo();
}

void demonstrateExceptionSafety() {
    std::cout << "\n========================================" << std::endl;
    std::cout << "       异常安全演示" << std::endl;
    std::cout << "========================================" << std::endl;

    QPointer<Widget> weakRef;

    try {
        auto widget = new Widget("ExceptionTest");
        weakRef = widget;

        std::cout << "\n--- 正常访问 ---" << std::endl;
        if (weakRef) {
            weakRef->doSomething();
        }

        // 模拟异常情况
        delete widget;

        std::cout << "\n--- 异常安全访问 ---" << std::endl;
        if (weakRef) {
            // 这里不会执行，因为对象已被销毁
            weakRef->doSomething();
        } else {
            std::cout << "安全：弱引用已失效，避免访问悬空指针" << std::endl;
        }

        // 尝试解引用空的弱引用（会抛出异常）
        std::cout << "\n--- 测试异常抛出 ---" << std::endl;
        try {
            Widget& ref = *weakRef;  // 这会抛出异常
            ref.doSomething();
        } catch (const std::exception& e) {
            std::cout << "捕获异常: " << e.what() << std::endl;
        }

    } catch (const std::exception& e) {
        std::cout << "外层异常: " << e.what() << std::endl;
    }
}

int main() {
    std::cout << "Qt QPointer 弱引用系统原理演示程序" << std::endl;
    std::cout << "===================================" << std::endl;

    // 演示1：基础QPointer使用
    demonstrateBasicQPointer();

    // 演示2：多重弱引用
    demonstrateMultipleReferences();

    // 演示3：弱引用管理器
    demonstrateWeakReferenceManager();

    // 演示4：延迟删除
    demonstrateDeferredDeletion();

    // 演示5：异常安全
    demonstrateExceptionSafety();

    std::cout << "\n重要提示：" << std::endl;
    std::cout << "1. QPointer不影响对象的生命周期" << std::endl;
    std::cout << "2. 对象销毁时QPointer自动失效" << std::endl;
    std::cout << "3. 通过观察者模式实现自动通知机制" << std::endl;
    std::cout << "4. 提供异常安全的对象访问方式" << std::endl;
    std::cout << "5. 避免悬空指针导致的程序崩溃" << std::endl;

    std::cout << "\n程序结束" << std::endl;
    return 0;
}
