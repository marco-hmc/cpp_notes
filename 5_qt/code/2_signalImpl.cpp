#include <algorithm>
#include <any>
#include <functional>
#include <iostream>
#include <memory>
#include <string>
#include <typeinfo>
#include <unordered_map>
#include <vector>

/*
====================================================================================================
                                Qt信号槽系统简化实现教学演示
====================================================================================================

本demo展示了Qt信号槽系统的核心工作原理：
1. 信号的定义和发出（emit机制）
2. 槽函数的定义和调用
3. 连接管理（connect/disconnect）
4. 自动连接清理（对象销毁时）
5. 参数传递和类型安全

主要组件：
- QObject: 所有支持信号槽的对象基类
- Signal: 信号类，管理连接的槽函数
- Connection: 连接信息，包含发送者、接收者、信号、槽
- ConnectionManager: 全局连接管理器

核心机制：
- 基于std::function的类型擦除
- 基于观察者模式的信号槽实现
- 自动的连接生命周期管理

====================================================================================================
*/

// 前置声明
class QObject;
class Connection;

// ================================================================================================
// 1. 连接管理系统
// ================================================================================================

// 连接ID类型
using ConnectionId = size_t;

// 连接信息结构
struct ConnectionInfo {
    ConnectionId id;
    QObject* sender;
    QObject* receiver;
    std::string signalName;
    std::string slotName;
    std::function<void()> slotFunction;  // 简化版本，不处理参数
    bool autoConnection;                 // 是否自动连接

    ConnectionInfo(ConnectionId id, QObject* sender, QObject* receiver,
                   const std::string& signal, const std::string& slot,
                   std::function<void()> func, bool autoConn = true)
        : id(id),
          sender(sender),
          receiver(receiver),
          signalName(signal),
          slotName(slot),
          slotFunction(func),
          autoConnection(autoConn) {}
};

// 全局连接管理器
class ConnectionManager {
  public:
    static ConnectionManager& instance() {
        static ConnectionManager instance;
        return instance;
    }

    // 添加连接
    ConnectionId addConnection(QObject* sender, QObject* receiver,
                               const std::string& signal,
                               const std::string& slot,
                               std::function<void()> slotFunc) {
        ConnectionId id = nextConnectionId++;

        auto connection = std::make_shared<ConnectionInfo>(
            id, sender, receiver, signal, slot, slotFunc);

        connections[id] = connection;

        // 按发送者分组
        senderConnections[sender].push_back(id);

        // 按接收者分组
        receiverConnections[receiver].push_back(id);

        std::cout << "[ConnectionManager] 添加连接 ID:" << id << " " << signal
                  << " -> " << slot << std::endl;

        return id;
    }

    // 移除连接
    bool removeConnection(ConnectionId id) {
        auto it = connections.find(id);
        if (it == connections.end()) {
            return false;
        }

        auto connection = it->second;

        // 从发送者列表中移除
        auto& senderList = senderConnections[connection->sender];
        senderList.erase(std::remove(senderList.begin(), senderList.end(), id),
                         senderList.end());

        // 从接收者列表中移除
        auto& receiverList = receiverConnections[connection->receiver];
        receiverList.erase(
            std::remove(receiverList.begin(), receiverList.end(), id),
            receiverList.end());

        connections.erase(it);

        std::cout << "[ConnectionManager] 移除连接 ID:" << id << std::endl;
        return true;
    }

    // 获取发送者的所有连接
    std::vector<std::shared_ptr<ConnectionInfo>> getSenderConnections(
        QObject* sender) {
        std::vector<std::shared_ptr<ConnectionInfo>> result;

        auto it = senderConnections.find(sender);
        if (it != senderConnections.end()) {
            for (ConnectionId id : it->second) {
                auto connIt = connections.find(id);
                if (connIt != connections.end()) {
                    result.push_back(connIt->second);
                }
            }
        }

        return result;
    }

    // 清理对象的所有连接
    void cleanupObject(QObject* obj) {
        std::cout << "[ConnectionManager] 清理对象的所有连接" << std::endl;

        // 清理作为发送者的连接
        auto senderIt = senderConnections.find(obj);
        if (senderIt != senderConnections.end()) {
            for (ConnectionId id : senderIt->second) {
                connections.erase(id);
            }
            senderConnections.erase(senderIt);
        }

        // 清理作为接收者的连接
        auto receiverIt = receiverConnections.find(obj);
        if (receiverIt != receiverConnections.end()) {
            for (ConnectionId id : receiverIt->second) {
                connections.erase(id);
            }
            receiverConnections.erase(receiverIt);
        }
    }

    // 调试输出
    void printConnections() {
        std::cout << "\n=== 当前连接状态 ===" << std::endl;
        for (const auto& pair : connections) {
            auto conn = pair.second;
            std::cout << "连接 " << conn->id << ": " << conn->signalName
                      << " -> " << conn->slotName << std::endl;
        }
        std::cout << "总连接数: " << connections.size() << std::endl;
    }

  private:
    ConnectionManager() : nextConnectionId(1) {}

    ConnectionId nextConnectionId;
    std::unordered_map<ConnectionId, std::shared_ptr<ConnectionInfo>>
        connections;
    std::unordered_map<QObject*, std::vector<ConnectionId>> senderConnections;
    std::unordered_map<QObject*, std::vector<ConnectionId>> receiverConnections;
};

// ================================================================================================
// 2. 信号类模板 - 支持不同参数类型的信号
// ================================================================================================

// 无参数信号
class Signal0 {
  public:
    Signal0(QObject* owner, const std::string& name)
        : m_owner(owner), m_signalName(name) {}

    // 发出信号
    void emit() {
        std::cout << "[Signal] 发出信号: " << m_signalName << std::endl;

        auto connections =
            ConnectionManager::instance().getSenderConnections(m_owner);

        for (auto& conn : connections) {
            if (conn->signalName == m_signalName && conn->slotFunction) {
                std::cout << "[Signal] 调用槽函数: " << conn->slotName
                          << std::endl;
                try {
                    conn->slotFunction();
                } catch (const std::exception& e) {
                    std::cout << "[Signal] 槽函数执行异常: " << e.what()
                              << std::endl;
                }
            }
        }
    }

    const std::string& name() const { return m_signalName; }

  private:
    QObject* m_owner;
    std::string m_signalName;
};

// 带一个参数的信号模板
template <typename T>
class Signal1 {
  public:
    Signal1(QObject* owner, const std::string& name)
        : m_owner(owner), m_signalName(name) {}

    // 发出信号（带参数）
    void emit(const T& arg) {
        std::cout << "[Signal] 发出信号: " << m_signalName << " 参数: " << arg
                  << std::endl;

        auto connections =
            ConnectionManager::instance().getSenderConnections(m_owner);

        for (auto& conn : connections) {
            if (conn->signalName == m_signalName && conn->slotFunction) {
                std::cout << "[Signal] 调用槽函数: " << conn->slotName
                          << std::endl;
                try {
                    // 注意：这里简化了参数传递，实际Qt使用更复杂的机制
                    conn->slotFunction();
                } catch (const std::exception& e) {
                    std::cout << "[Signal] 槽函数执行异常: " << e.what()
                              << std::endl;
                }
            }
        }
    }

    const std::string& name() const { return m_signalName; }

  private:
    QObject* m_owner;
    std::string m_signalName;
};

// ================================================================================================
// 3. QObject基类 - 所有支持信号槽的对象基类
// ================================================================================================

class QObject {
  public:
    QObject(const std::string& name = "QObject") : m_objectName(name) {
        std::cout << "[QObject] 创建对象: " << m_objectName << std::endl;
    }

    virtual ~QObject() {
        std::cout << "[QObject] 销毁对象: " << m_objectName << std::endl;
        // 清理所有相关连接
        ConnectionManager::instance().cleanupObject(this);
    }

    const std::string& objectName() const { return m_objectName; }
    void setObjectName(const std::string& name) { m_objectName = name; }

  public:
    // ============================================================================================
    // 4. 连接机制 - connect和disconnect函数
    // ============================================================================================

    // 静态连接函数 - 类似Qt的QObject::connect
    template <typename SenderType, typename ReceiverType>
    static ConnectionId connect(SenderType* sender, Signal0* signal,
                                ReceiverType* receiver,
                                std::function<void()> slot,
                                const std::string& slotName = "unknown_slot") {
        std::cout << "[QObject] 连接信号槽: " << signal->name() << " -> "
                  << slotName << std::endl;

        return ConnectionManager::instance().addConnection(
            sender, receiver, signal->name(), slotName, slot);
    }

    // 带参数的信号连接
    template <typename SenderType, typename ReceiverType, typename T>
    static ConnectionId connect(SenderType* sender, Signal1<T>* signal,
                                ReceiverType* receiver,
                                std::function<void()> slot,
                                const std::string& slotName = "unknown_slot") {
        std::cout << "[QObject] 连接带参数信号槽: " << signal->name() << " -> "
                  << slotName << std::endl;

        return ConnectionManager::instance().addConnection(
            sender, receiver, signal->name(), slotName, slot);
    }

    // 断开连接
    static bool disconnect(ConnectionId connectionId) {
        std::cout << "[QObject] 断开连接 ID: " << connectionId << std::endl;
        return ConnectionManager::instance().removeConnection(connectionId);
    }

    // 断开对象的所有连接
    static void disconnect(QObject* obj) {
        std::cout << "[QObject] 断开对象的所有连接: " << obj->objectName()
                  << std::endl;
        ConnectionManager::instance().cleanupObject(obj);
    }

  protected:
    std::string m_objectName;
};

// ================================================================================================
// 5. 具体的Widget类实现 - 演示信号槽的使用
// ================================================================================================

// 按钮类
class Button : public QObject {
  public:
    // 信号定义
    Signal0 clicked;
    Signal1<std::string> textChanged;

    Button(const std::string& text = "Button")
        : QObject("Button[" + text + "]"),
          clicked(this, "clicked"),
          textChanged(this, "textChanged"),
          m_text(text) {}

    // 模拟按钮点击
    void click() {
        std::cout << "\n[Button] " << objectName() << " 被点击!" << std::endl;
        clicked.emit();  // 发出clicked信号
    }

    // 设置文本
    void setText(const std::string& text) {
        if (m_text != text) {
            m_text = text;
            std::cout << "[Button] 文本改变为: " << text << std::endl;
            textChanged.emit(text);  // 发出textChanged信号
        }
    }

    const std::string& text() const { return m_text; }

  private:
    std::string m_text;
};

// 标签类
class Label : public QObject {
  public:
    Label(const std::string& text = "Label")
        : QObject("Label[" + text + "]"), m_text(text) {}

    // 槽函数：更新文本
    void updateText(const std::string& newText) {
        m_text = newText;
        std::cout << "[Label] 文本更新为: " << m_text << std::endl;
    }

    // 槽函数：显示消息
    void showMessage() {
        std::cout << "[Label] 显示消息: " << m_text << std::endl;
    }

    void setText(const std::string& text) { m_text = text; }
    const std::string& text() const { return m_text; }

  private:
    std::string m_text;
};

// 对话框类
class Dialog : public QObject {
  public:
    Dialog() : QObject("Dialog") {}

    // 槽函数：接受对话框
    void accept() { std::cout << "[Dialog] 对话框被接受" << std::endl; }

    // 槽函数：拒绝对话框
    void reject() { std::cout << "[Dialog] 对话框被拒绝" << std::endl; }

    // 槽函数：关闭对话框
    void close() { std::cout << "[Dialog] 对话框关闭" << std::endl; }
};

// 主窗口类
class MainWindow : public QObject {
  public:
    Signal0 windowClosed;

    MainWindow() : QObject("MainWindow"), windowClosed(this, "windowClosed") {}

    // 槽函数：处理按钮点击
    void onButtonClicked() {
        std::cout << "[MainWindow] 处理按钮点击事件" << std::endl;
    }

    // 槽函数：退出应用
    void quit() {
        std::cout << "[MainWindow] 退出应用程序" << std::endl;
        windowClosed.emit();
    }

    // 槽函数：显示关于信息
    void showAbout() {
        std::cout << "[MainWindow] 显示关于对话框" << std::endl;
    }
};

// ================================================================================================
// 6. 高级特性演示
// ================================================================================================

// 自定义连接类型
enum class ConnectionType {
    AutoConnection,
    DirectConnection,
    QueuedConnection
};

// 高级信号类，支持连接类型
class AdvancedSignal {
  public:
    AdvancedSignal(QObject* owner, const std::string& name)
        : m_owner(owner), m_signalName(name) {}

    void emit() {
        std::cout << "[AdvancedSignal] 发出高级信号: " << m_signalName
                  << std::endl;

        auto connections =
            ConnectionManager::instance().getSenderConnections(m_owner);

        for (auto& conn : connections) {
            if (conn->signalName == m_signalName) {
                if (conn->autoConnection) {
                    // 直接调用
                    std::cout << "[AdvancedSignal] 直接调用槽函数" << std::endl;
                    conn->slotFunction();
                } else {
                    // 这里可以实现队列调用等其他机制
                    std::cout << "[AdvancedSignal] 队列调用槽函数" << std::endl;
                    conn->slotFunction();
                }
            }
        }
    }

  private:
    QObject* m_owner;
    std::string m_signalName;
};

// Lambda表达式支持的连接
class LambdaConnector {
  public:
    template <typename Lambda>
    static ConnectionId connectLambda(QObject* sender, Signal0* signal,
                                      Lambda&& lambda) {
        std::cout << "[LambdaConnector] 连接Lambda表达式" << std::endl;

        // 将Lambda包装为std::function
        std::function<void()> func = std::forward<Lambda>(lambda);

        return ConnectionManager::instance().addConnection(
            sender, nullptr, signal->name(), "lambda", func);
    }
};

// ================================================================================================
// 7. 演示程序 - 完整的信号槽使用示例
// ================================================================================================

void demonstrateBasicSignalSlot() {
    std::cout << "\n========================================" << std::endl;
    std::cout << "       基础信号槽演示" << std::endl;
    std::cout << "========================================" << std::endl;

    // 创建对象
    auto button = std::make_unique<Button>("确定");
    auto label = std::make_unique<Label>("初始文本");
    auto dialog = std::make_unique<Dialog>();

    std::cout << "\n--- 建立连接 ---" << std::endl;

    // 连接信号槽：按钮点击 -> 标签显示消息
    auto conn1 = QObject::connect(
        button.get(), &button->clicked, label.get(),
        [label = label.get()]() { label->showMessage(); }, "showMessage");

    // 连接信号槽：按钮点击 -> 对话框接受
    auto conn2 = QObject::connect(
        button.get(), &button->clicked, dialog.get(),
        [dialog = dialog.get()]() { dialog->accept(); }, "accept");

    std::cout << "\n--- 触发信号 ---" << std::endl;

    // 触发信号
    button->click();

    // 显示连接状态
    ConnectionManager::instance().printConnections();

    std::cout << "\n--- 断开部分连接 ---" << std::endl;

    // 断开一个连接
    QObject::disconnect(conn1);

    // 再次触发信号
    button->click();

    ConnectionManager::instance().printConnections();
}

void demonstrateComplexSignalSlot() {
    std::cout << "\n========================================" << std::endl;
    std::cout << "       复杂信号槽演示" << std::endl;
    std::cout << "========================================" << std::endl;

    auto mainWindow = std::make_unique<MainWindow>();
    auto okButton = std::make_unique<Button>("OK");
    auto cancelButton = std::make_unique<Button>("Cancel");
    auto quitButton = std::make_unique<Button>("Quit");
    auto statusLabel = std::make_unique<Label>("就绪");

    std::cout << "\n--- 建立复杂连接网络 ---" << std::endl;

    // OK按钮 -> 主窗口处理
    QObject::connect(
        okButton.get(), &okButton->clicked, mainWindow.get(),
        [mainWindow = mainWindow.get()]() { mainWindow->onButtonClicked(); },
        "onButtonClicked");

    // OK按钮 -> 状态标签更新
    QObject::connect(
        okButton.get(), &okButton->clicked, statusLabel.get(),
        [statusLabel = statusLabel.get()]() {
            statusLabel->updateText("OK被点击");
        },
        "updateText");

    // Cancel按钮 -> 状态标签更新
    QObject::connect(
        cancelButton.get(), &cancelButton->clicked, statusLabel.get(),
        [statusLabel = statusLabel.get()]() {
            statusLabel->updateText("Cancel被点击");
        },
        "updateText");

    // Quit按钮 -> 主窗口退出
    QObject::connect(
        quitButton.get(), &quitButton->clicked, mainWindow.get(),
        [mainWindow = mainWindow.get()]() { mainWindow->quit(); }, "quit");

    // 主窗口关闭 -> 状态标签更新
    QObject::connect(
        mainWindow.get(), &mainWindow->windowClosed, statusLabel.get(),
        [statusLabel = statusLabel.get()]() {
            statusLabel->updateText("应用程序已退出");
        },
        "updateText");

    std::cout << "\n--- 模拟用户操作 ---" << std::endl;

    // 模拟用户操作序列
    okButton->click();
    std::cout << std::endl;

    cancelButton->click();
    std::cout << std::endl;

    quitButton->click();
    std::cout << std::endl;

    ConnectionManager::instance().printConnections();
}

void demonstrateLambdaConnections() {
    std::cout << "\n========================================" << std::endl;
    std::cout << "       Lambda表达式连接演示" << std::endl;
    std::cout << "========================================" << std::endl;

    auto button = std::make_unique<Button>("Lambda按钮");

    std::cout << "\n--- 使用Lambda表达式连接 ---" << std::endl;

    // 使用Lambda表达式
    int clickCount = 0;
    auto lambdaConn = LambdaConnector::connectLambda(
        button.get(), &button->clicked, [&clickCount]() {
            clickCount++;
            std::cout << "[Lambda] 按钮被点击了 " << clickCount << " 次"
                      << std::endl;
        });

    // 连接多个Lambda
    LambdaConnector::connectLambda(button.get(), &button->clicked, []() {
        std::cout << "[Lambda] 这是另一个Lambda响应" << std::endl;
    });

    std::cout << "\n--- 触发Lambda连接 ---" << std::endl;

    // 多次点击测试
    for (int i = 0; i < 3; ++i) {
        button->click();
        std::cout << std::endl;
    }
}

void demonstrateAutoCleanup() {
    std::cout << "\n========================================" << std::endl;
    std::cout << "       自动清理演示" << std::endl;
    std::cout << "========================================" << std::endl;

    ConnectionId conn1, conn2;

    {
        std::cout << "\n--- 创建临时对象并建立连接 ---" << std::endl;

        auto tempButton = std::make_unique<Button>("临时按钮");
        auto tempLabel = std::make_unique<Label>("临时标签");

        // 建立连接
        conn1 = QObject::connect(
            tempButton.get(), &tempButton->clicked, tempLabel.get(),
            [tempLabel = tempLabel.get()]() { tempLabel->showMessage(); },
            "showMessage");

        ConnectionManager::instance().printConnections();

        // 测试连接
        tempButton->click();

        std::cout << "\n--- 对象即将销毁 ---" << std::endl;

        // 对象在作用域结束时自动销毁，连接会被自动清理
    }

    std::cout << "\n--- 对象销毁后的连接状态 ---" << std::endl;
    ConnectionManager::instance().printConnections();
}

int main() {
    std::cout << "Qt信号槽系统原理演示程序" << std::endl;
    std::cout << "========================" << std::endl;

    // 演示1：基础信号槽使用
    demonstrateBasicSignalSlot();

    // 演示2：复杂信号槽网络
    demonstrateComplexSignalSlot();

    // 演示3：Lambda表达式连接
    demonstrateLambdaConnections();

    // 演示4：自动清理机制
    demonstrateAutoCleanup();

    std::cout << "\n程序结束" << std::endl;
    return 0;
}
