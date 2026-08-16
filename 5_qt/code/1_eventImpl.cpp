#include <chrono>
#include <functional>
#include <iostream>
#include <memory>
#include <queue>
#include <thread>
#include <unordered_map>
#include <vector>

/*
====================================================================================================
                                Qt事件系统简化实现教学演示
====================================================================================================

本demo展示了Qt事件系统的核心工作原理：
1. 事件的产生（模拟操作系统事件）
2. 事件的分发（QApplication的事件循环）
3. 事件的传递（父子widget之间的事件传播）
4. 事件的处理（具体widget的事件响应）

主要组件：
- Event: 事件基类，包含事件类型和目标widget
- Widget: 控件基类，具有父子关系和事件处理能力
- Application: 应用程序类，负责事件循环和分发
- EventLoop: 事件循环，从操作系统获取事件并分发

====================================================================================================
*/

// 前置声明
class Widget;
class Application;

// ================================================================================================
// 1. 事件系统基础类
// ================================================================================================

// 事件类型枚举
enum class EventType {
    None = 0,
    MousePress = 1,
    MouseRelease = 2,
    MouseMove = 3,
    KeyPress = 4,
    KeyRelease = 5,
    Paint = 6,
    Resize = 7,
    Close = 8,
    Timer = 9,
    Custom = 100
};

// 基础事件类
class Event {
  public:
    Event(EventType type) : m_type(type), m_accepted(false) {}
    virtual ~Event() = default;

    EventType type() const { return m_type; }

    bool isAccepted() const { return m_accepted; }
    void accept() { m_accepted = true; }
    void ignore() { m_accepted = false; }

    virtual std::string toString() const {
        return "Event(type=" + std::to_string(static_cast<int>(m_type)) + ")";
    }

  protected:
    EventType m_type;
    bool m_accepted;
};

// 鼠标事件
class MouseEvent : public Event {
  public:
    MouseEvent(EventType type, int x, int y, int button = 0)
        : Event(type), m_x(x), m_y(y), m_button(button) {}

    int x() const { return m_x; }
    int y() const { return m_y; }
    int button() const { return m_button; }

    std::string toString() const override {
        return "MouseEvent(type=" + std::to_string(static_cast<int>(type())) +
               ", x=" + std::to_string(m_x) + ", y=" + std::to_string(m_y) +
               ", button=" + std::to_string(m_button) + ")";
    }

  private:
    int m_x, m_y, m_button;
};

// 键盘事件
class KeyEvent : public Event {
  public:
    KeyEvent(EventType type, int key, const std::string& text = "")
        : Event(type), m_key(key), m_text(text) {}

    int key() const { return m_key; }
    const std::string& text() const { return m_text; }

    std::string toString() const override {
        return "KeyEvent(type=" + std::to_string(static_cast<int>(type())) +
               ", key=" + std::to_string(m_key) + ", text='" + m_text + "')";
    }

  private:
    int m_key;
    std::string m_text;
};

// 绘制事件
class PaintEvent : public Event {
  public:
    PaintEvent(int x, int y, int width, int height)
        : Event(EventType::Paint),
          m_x(x),
          m_y(y),
          m_width(width),
          m_height(height) {}

    int x() const { return m_x; }
    int y() const { return m_y; }
    int width() const { return m_width; }
    int height() const { return m_height; }

    std::string toString() const override {
        return "PaintEvent(rect=[" + std::to_string(m_x) + "," +
               std::to_string(m_y) + "," + std::to_string(m_width) + "," +
               std::to_string(m_height) + "])";
    }

  private:
    int m_x, m_y, m_width, m_height;
};

// ================================================================================================
// 2. Widget系统 - 模拟Qt的QWidget
// ================================================================================================

class Widget {
  public:
    Widget(Widget* parent = nullptr, const std::string& name = "Widget")
        : m_parent(parent),
          m_name(name),
          m_x(0),
          m_y(0),
          m_width(100),
          m_height(100) {
        if (m_parent) {
            m_parent->addChild(this);
        }

        std::cout << "[Widget] 创建: " << m_name
                  << " (parent: " << (m_parent ? m_parent->name() : "nullptr")
                  << ")" << std::endl;
    }

    virtual ~Widget() {
        std::cout << "[Widget] 销毁: " << m_name << std::endl;

        // 清理子控件
        for (auto child : m_children) {
            delete child;
        }
        m_children.clear();

        // 从父控件中移除
        if (m_parent) {
            m_parent->removeChild(this);
        }
    }

    // 基本属性
    const std::string& name() const { return m_name; }
    Widget* parent() const { return m_parent; }
    const std::vector<Widget*>& children() const { return m_children; }

    // 几何属性
    void setGeometry(int x, int y, int width, int height) {
        m_x = x;
        m_y = y;
        m_width = width;
        m_height = height;
    }

    int x() const { return m_x; }
    int y() const { return m_y; }
    int width() const { return m_width; }
    int height() const { return m_height; }

    // 坐标转换
    struct Point {
        int x, y;
    };

    Point mapToGlobal(int x, int y) const {
        int globalX = x + m_x;
        int globalY = y + m_y;

        const Widget* current = m_parent;
        while (current) {
            globalX += current->m_x;
            globalY += current->m_y;
            current = current->m_parent;
        }

        return {globalX, globalY};
    }

    Point mapFromGlobal(int x, int y) const {
        Point global = mapToGlobal(0, 0);
        return {x - global.x, y - global.y};
    }

    // 检查点是否在widget内
    bool contains(int x, int y) const {
        return x >= m_x && x < m_x + m_width && y >= m_y && y < m_y + m_height;
    }

    // 查找指定位置的子控件
    Widget* childAt(int x, int y) const {
        // 从后往前查找（后添加的在上层）
        for (auto it = m_children.rbegin(); it != m_children.rend(); ++it) {
            Widget* child = *it;
            if (child->contains(x, y)) {
                return child;
            }
        }
        return nullptr;
    }

    // ============================================================================================
    // 3. 事件处理机制 - 模拟Qt的事件系统
    // ============================================================================================

    // 主要的事件分发函数
    bool event(Event* e) {
        std::cout << "[" << m_name << "] 接收事件: " << e->toString()
                  << std::endl;

        // 根据事件类型分发到具体的处理函数
        switch (e->type()) {
            case EventType::MousePress:
                return mousePressEvent(static_cast<MouseEvent*>(e));
            case EventType::MouseRelease:
                return mouseReleaseEvent(static_cast<MouseEvent*>(e));
            case EventType::MouseMove:
                return mouseMoveEvent(static_cast<MouseEvent*>(e));
            case EventType::KeyPress:
                return keyPressEvent(static_cast<KeyEvent*>(e));
            case EventType::KeyRelease:
                return keyReleaseEvent(static_cast<KeyEvent*>(e));
            case EventType::Paint:
                return paintEvent(static_cast<PaintEvent*>(e));
            default:
                return false;
        }
    }

    // 事件传播机制 - 向父控件传播事件
    void propagateEvent(Event* e) {
        std::cout << "[" << m_name << "] 事件传播开始: " << e->toString()
                  << std::endl;

        // 首先尝试当前控件处理
        if (event(e)) {
            e->accept();
            std::cout << "[" << m_name << "] 事件被接受并处理" << std::endl;
            return;
        }

        // 如果当前控件没有处理，向父控件传播
        if (m_parent && !e->isAccepted()) {
            std::cout << "[" << m_name
                      << "] 向父控件传播事件: " << m_parent->name()
                      << std::endl;
            m_parent->propagateEvent(e);
        } else if (!e->isAccepted()) {
            std::cout << "[" << m_name << "] 事件未被处理，已到达顶层"
                      << std::endl;
        }
    }

  protected:
    // 具体的事件处理虚函数（可被子类重写）
    virtual bool mousePressEvent(MouseEvent* e) {
        std::cout << "[" << m_name << "] 默认鼠标按下处理" << std::endl;
        return false;  // 不处理，继续传播
    }

    virtual bool mouseReleaseEvent(MouseEvent* e) {
        std::cout << "[" << m_name << "] 默认鼠标释放处理" << std::endl;
        return false;
    }

    virtual bool mouseMoveEvent(MouseEvent* e) {
        return false;  // 鼠标移动事件通常不需要默认处理
    }

    virtual bool keyPressEvent(KeyEvent* e) {
        std::cout << "[" << m_name << "] 默认按键处理" << std::endl;
        return false;
    }

    virtual bool keyReleaseEvent(KeyEvent* e) { return false; }

    virtual bool paintEvent(PaintEvent* e) {
        std::cout << "[" << m_name << "] 默认绘制处理" << std::endl;
        return true;  // 绘制事件通常都被处理
    }

  private:
    void addChild(Widget* child) { m_children.push_back(child); }

    void removeChild(Widget* child) {
        m_children.erase(
            std::remove(m_children.begin(), m_children.end(), child),
            m_children.end());
    }

  private:
    Widget* m_parent;
    std::vector<Widget*> m_children;
    std::string m_name;
    int m_x, m_y, m_width, m_height;
};

// ================================================================================================
// 4. 具体的Widget实现示例
// ================================================================================================

// 按钮控件
class Button : public Widget {
  public:
    Button(Widget* parent = nullptr, const std::string& text = "Button")
        : Widget(parent, "Button[" + text + "]"),
          m_text(text),
          m_pressed(false) {}

  protected:
    bool mousePressEvent(MouseEvent* e) override {
        std::cout << "[" << name() << "] 按钮被按下！位置: (" << e->x() << ","
                  << e->y() << ")" << std::endl;
        m_pressed = true;

        // 模拟按钮点击处理
        if (m_clickHandler) {
            m_clickHandler();
        }

        return true;  // 按钮处理了鼠标事件
    }

    bool mouseReleaseEvent(MouseEvent* e) override {
        if (m_pressed) {
            std::cout << "[" << name() << "] 按钮被释放" << std::endl;
            m_pressed = false;
        }
        return true;
    }

  public:
    void setClickHandler(std::function<void()> handler) {
        m_clickHandler = handler;
    }

  private:
    std::string m_text;
    bool m_pressed;
    std::function<void()> m_clickHandler;
};

// 文本输入框
class LineEdit : public Widget {
  public:
    LineEdit(Widget* parent = nullptr, const std::string& placeholder = "")
        : Widget(parent, "LineEdit"),
          m_text(""),
          m_placeholder(placeholder),
          m_hasFocus(false) {}

  protected:
    bool mousePressEvent(MouseEvent* e) override {
        std::cout << "[" << name() << "] 文本框获得焦点" << std::endl;
        m_hasFocus = true;
        return true;
    }

    bool keyPressEvent(KeyEvent* e) override {
        if (m_hasFocus) {
            if (e->key() == 8) {  // 退格键
                if (!m_text.empty()) {
                    m_text.pop_back();
                    std::cout << "[" << name() << "] 删除字符，当前文本: '"
                              << m_text << "'" << std::endl;
                }
            } else if (e->key() == 13) {  // 回车键
                std::cout << "[" << name() << "] 确认输入: '" << m_text << "'"
                          << std::endl;
            } else if (!e->text().empty()) {
                m_text += e->text();
                std::cout << "[" << name() << "] 输入字符，当前文本: '"
                          << m_text << "'" << std::endl;
            }
            return true;
        }
        return false;
    }

  public:
    const std::string& text() const { return m_text; }
    void setText(const std::string& text) { m_text = text; }

  private:
    std::string m_text;
    std::string m_placeholder;
    bool m_hasFocus;
};

// 标签控件
class Label : public Widget {
  public:
    Label(Widget* parent = nullptr, const std::string& text = "Label")
        : Widget(parent, "Label[" + text + "]"), m_text(text) {}

  protected:
    bool paintEvent(PaintEvent* e) override {
        std::cout << "[" << name() << "] 绘制标签文本: '" << m_text << "'"
                  << std::endl;
        return true;
    }

  public:
    void setText(const std::string& text) { m_text = text; }
    const std::string& text() const { return m_text; }

  private:
    std::string m_text;
};

// ================================================================================================
// 5. 应用程序和事件循环 - 模拟QApplication
// ================================================================================================

class Application {
  public:
    Application() : m_running(false), m_mainWidget(nullptr) {
        std::cout << "[Application] 应用程序创建" << std::endl;
    }

    ~Application() {
        std::cout << "[Application] 应用程序销毁" << std::endl;
        if (m_mainWidget) {
            delete m_mainWidget;
        }
    }

    void setMainWidget(Widget* widget) {
        m_mainWidget = widget;
        std::cout << "[Application] 设置主窗口: " << widget->name()
                  << std::endl;
    }

    // ============================================================================================
    // 6. 事件分发机制 - 核心功能
    // ============================================================================================

    // 发送事件到指定widget
    bool sendEvent(Widget* receiver, Event* event) {
        if (!receiver) {
            std::cout << "[Application] 错误：接收者为空" << std::endl;
            return false;
        }

        std::cout << "[Application] 直接发送事件到 " << receiver->name() << ": "
                  << event->toString() << std::endl;

        receiver->propagateEvent(event);
        return event->isAccepted();
    }

    // 投递事件到事件队列
    void postEvent(Widget* receiver, Event* event) {
        std::cout << "[Application] 投递事件到队列，目标: "
                  << (receiver ? receiver->name() : "nullptr")
                  << ", 事件: " << event->toString() << std::endl;

        m_eventQueue.push({receiver, std::unique_ptr<Event>(event)});
    }

    // 根据位置查找目标widget
    Widget* widgetAt(int x, int y) {
        if (!m_mainWidget) return nullptr;

        return findWidgetAt(m_mainWidget, x, y);
    }

    // 处理事件队列中的所有事件
    void processEvents() {
        std::cout << "[Application] 处理事件队列，当前队列大小: "
                  << m_eventQueue.size() << std::endl;

        while (!m_eventQueue.empty()) {
            auto& eventItem = m_eventQueue.front();

            if (eventItem.receiver) {
                sendEvent(eventItem.receiver, eventItem.event.get());
            } else {
                std::cout << "[Application] 警告：事件接收者已被销毁，丢弃事件"
                          << std::endl;
            }

            m_eventQueue.pop();
        }
    }

    // ============================================================================================
    // 7. 事件循环 - 模拟从操作系统接收事件
    // ============================================================================================

    int exec() {
        std::cout << "[Application] 开始事件循环" << std::endl;
        m_running = true;

        // 模拟操作系统事件源
        std::thread osEventThread(&Application::simulateOSEvents, this);

        int frameCount = 0;
        while (m_running && frameCount < 20) {  // 限制运行帧数用于演示
            // 处理事件队列
            processEvents();

            // 模拟绘制更新
            if (m_mainWidget && frameCount % 5 == 0) {
                auto paintEvent = new PaintEvent(0, 0, m_mainWidget->width(),
                                                 m_mainWidget->height());
                postEvent(m_mainWidget, paintEvent);
            }

            // 模拟60FPS
            std::this_thread::sleep_for(std::chrono::milliseconds(16));
            frameCount++;
        }

        m_running = false;
        if (osEventThread.joinable()) {
            osEventThread.join();
        }

        std::cout << "[Application] 事件循环结束" << std::endl;
        return 0;
    }

    void quit() {
        std::cout << "[Application] 请求退出" << std::endl;
        m_running = false;
    }

  private:
    // 递归查找指定位置的widget
    Widget* findWidgetAt(Widget* root, int x, int y) {
        if (!root || !root->contains(x, y)) {
            return nullptr;
        }

        // 查找子控件
        Widget* child = root->childAt(x, y);
        if (child) {
            // 递归查找更深层的子控件
            auto localPoint = child->mapFromGlobal(x, y);
            Widget* deepChild = findWidgetAt(child, localPoint.x, localPoint.y);
            return deepChild ? deepChild : child;
        }

        return root;
    }

    // 模拟操作系统事件生成
    void simulateOSEvents() {
        std::cout << "[OSSimulator] 操作系统事件模拟器启动" << std::endl;

        int eventCount = 0;
        while (m_running && eventCount < 10) {
            std::this_thread::sleep_for(std::chrono::milliseconds(500));

            // 模拟不同类型的事件
            switch (eventCount % 4) {
                case 0: {
                    // 鼠标点击事件
                    int x = 50 + (eventCount * 10) % 200;
                    int y = 50 + (eventCount * 5) % 100;

                    Widget* target = widgetAt(x, y);
                    auto mouseEvent =
                        new MouseEvent(EventType::MousePress, x, y, 1);

                    std::cout
                        << "[OSSimulator] 生成鼠标事件，位置: (" << x << ","
                        << y
                        << "), 目标: " << (target ? target->name() : "none")
                        << std::endl;

                    postEvent(target, mouseEvent);
                    break;
                }
                case 1: {
                    // 键盘事件
                    char keys[] = {'A', 'B', 'C', 'D', 'E'};
                    char key = keys[eventCount % 5];

                    auto keyEvent = new KeyEvent(EventType::KeyPress, key,
                                                 std::string(1, key));

                    std::cout << "[OSSimulator] 生成键盘事件，按键: " << key
                              << std::endl;

                    // 键盘事件通常发送给有焦点的控件，这里简化为主窗口
                    postEvent(m_mainWidget, keyEvent);
                    break;
                }
                case 2: {
                    // 鼠标移动事件
                    int x = 100 + (eventCount * 20) % 150;
                    int y = 75 + (eventCount * 15) % 50;

                    auto moveEvent =
                        new MouseEvent(EventType::MouseMove, x, y, 0);
                    Widget* target = widgetAt(x, y);

                    if (target) {
                        postEvent(target, moveEvent);
                    }
                    break;
                }
                case 3: {
                    // 模拟窗口重绘请求
                    if (m_mainWidget) {
                        auto paintEvent =
                            new PaintEvent(0, 0, m_mainWidget->width(),
                                           m_mainWidget->height());
                        postEvent(m_mainWidget, paintEvent);
                    }
                    break;
                }
            }

            eventCount++;
        }

        std::cout << "[OSSimulator] 操作系统事件模拟器结束" << std::endl;
    }

  private:
    struct EventItem {
        Widget* receiver;
        std::unique_ptr<Event> event;
    };

    bool m_running;
    Widget* m_mainWidget;
    std::queue<EventItem> m_eventQueue;
};

// ================================================================================================
// 8. 演示程序 - 完整的应用示例
// ================================================================================================

void demonstrateQtEventSystem() {
    std::cout << "\n========================================" << std::endl;
    std::cout << "     Qt事件系统工作原理演示" << std::endl;
    std::cout << "========================================" << std::endl;

    // 创建应用程序
    Application app;

    // 创建主窗口和控件层次结构
    auto mainWindow = new Widget(nullptr, "MainWindow");
    mainWindow->setGeometry(0, 0, 400, 300);

    auto layout = new Widget(mainWindow, "Layout");
    layout->setGeometry(10, 10, 380, 280);

    auto button1 = new Button(layout, "确定");
    button1->setGeometry(20, 20, 80, 30);
    button1->setClickHandler(
        []() { std::cout << "*** 确定按钮被点击！***" << std::endl; });

    auto button2 = new Button(layout, "取消");
    button2->setGeometry(120, 20, 80, 30);
    button2->setClickHandler([&app]() {
        std::cout << "*** 取消按钮被点击！退出应用 ***" << std::endl;
        app.quit();
    });

    auto lineEdit = new LineEdit(layout, "请输入文本");
    lineEdit->setGeometry(20, 70, 200, 25);

    auto label = new Label(layout, "这是一个标签");
    label->setGeometry(20, 110, 150, 20);

    // 设置主窗口
    app.setMainWidget(mainWindow);

    std::cout << "\n控件层次结构创建完成：" << std::endl;
    std::cout << "MainWindow (0,0,400,300)" << std::endl;
    std::cout << "  └─Layout (10,10,380,280)" << std::endl;
    std::cout << "      ├─Button[确定] (20,20,80,30)" << std::endl;
    std::cout << "      ├─Button[取消] (120,20,80,30)" << std::endl;
    std::cout << "      ├─LineEdit (20,70,200,25)" << std::endl;
    std::cout << "      └─Label[这是一个标签] (20,110,150,20)" << std::endl;

    std::cout << "\n开始事件循环演示...\n" << std::endl;

    // 运行应用程序
    int result = app.exec();

    std::cout << "\n应用程序退出，返回值: " << result << std::endl;
}

// 简化的事件分发演示
void demonstrateEventPropagation() {
    std::cout << "\n========================================" << std::endl;
    std::cout << "       事件传播机制演示" << std::endl;
    std::cout << "========================================" << std::endl;

    // 创建嵌套的widget结构
    auto parent = new Widget(nullptr, "ParentWidget");
    auto child = new Widget(parent, "ChildWidget");
    auto grandChild = new Widget(child, "GrandChildWidget");

    // 设置几何属性
    parent->setGeometry(0, 0, 200, 200);
    child->setGeometry(50, 50, 100, 100);
    grandChild->setGeometry(25, 25, 50, 50);

    std::cout << "创建了三层嵌套的widget结构" << std::endl;
    std::cout << "ParentWidget -> ChildWidget -> GrandChildWidget" << std::endl;

    // 创建一个鼠标事件
    auto mouseEvent = new MouseEvent(EventType::MousePress, 100, 100, 1);

    std::cout << "\n发送鼠标事件到最深层的widget..." << std::endl;
    grandChild->propagateEvent(mouseEvent);

    std::cout << "\n事件传播完成，清理资源..." << std::endl;
    delete mouseEvent;
    delete parent;  // 会自动删除所有子widget
}

int main() {
    std::cout << "Qt事件系统原理演示程序" << std::endl;
    std::cout << "========================" << std::endl;

    // 演示1：基础事件传播
    demonstrateEventPropagation();

    // 演示2：完整的事件系统
    demonstrateQtEventSystem();

    std::cout << "\n程序结束" << std::endl;
    return 0;
}
