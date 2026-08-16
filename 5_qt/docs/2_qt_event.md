---
layout: post
title: （二）Qt 那些事儿：事件循环机制
categories: C++
related_posts: True
tags: Qt
toc:
  sidebar: right
---

## （二）Qt 那些事儿：事件循环机制

[toc]

### 1. concepts

#### 1.1 什么是事件循环？

Qt 事件循环（Event Loop）是整个框架的核心，它基于**生产者-消费者**模式运作：

```
操作系统 → 事件队列 → Qt事件循环 → 控件处理
   ↑          ↑          ↑         ↑
生产事件    缓存事件    消费事件   响应事件
```

**核心机制：**

- **事件生产**：操作系统捕获用户操作（鼠标、键盘等）
- **事件缓存**：事件被放入队列等待处理
- **事件消费**：Qt 从队列取出事件并分发
- **事件响应**：目标控件处理事件

在 Qt 框架中，事件循环（Event Loop）处于核心地位，负责管理和处理应用程序中各类事件。无论是用户在界面上的点击、输入等操作，还是系统产生的定时器事件、状态变化通知等，都需由程序捕捉并做出响应。

操作系统会捕获这些事件，发送到程序和 os 之间的一个缓存区，也叫事件队列。程序会不定期从这个事件队列取出事件消费，所谓的程序未响应其实就是这个事件队列已满，无法继续添加事件，因此当前出于无法响应的状态。而 Qt 作为一个框架，在这个过程中屏蔽了不同平台产生的事件类型，不同平台的事件获取方式，并给出了统一的事件消费、事件分发机制。

又因为事件的处理（分发、消费）和事件的生成不是同一个主体，前者是程序自身，而后者是 os 的事情，因此即使事件在处理的过程中，事件也可以不停生产并添加到事件队列中。即上述的生产事件、缓存事件是os环境的事情，而消费事件、响应事件是则是qt程序中主线程一直在重复做的事情。

事件循环基于队列机制循环处理事件。当事件队列中有等待处理的事件时，事件循环被激活并处理这些事件；若队列为空，事件循环则进入阻塞状态，等待新事件发生。这种阻塞，让程序在等待事件发生时保持低功耗，仅在必要时唤醒执行相关操作，高效利用系统资源。

#### 1.2 Qt 程序对事件的具体处理机制

关于操作系统如何产生事件并将其送入进程的事件队列（例如中断、信号注册、内核向进程投递等），属于操作系统的实现细节，此处不再展开。本文侧重讲解 Qt 如何接收、封装并消费这些事件。

在程序接收操作系统分发的事件（如鼠标点击、键盘输入、窗口大小变化等）后，借助事件循环处理并传递给相应控件。以 Qt 为例，详细过程如下：

1. **事件的消费和加工**

   操作系统将事件消息发送至前台窗口。以 Windows 为例，Qt 内部使用`QWindowsEventDispatcher`接收`WM_MOUSEMOVE`、`WM_LBUTTONDOWN`等消息，随后封装为 Qt 自己的事件对象（如`QMouseEvent`）。

   Qt 将平台事件统一加工成 Qt 事件，屏蔽平台差异：

   ```cpp
   // Windows: WM_MOUSEMOVE, WM_LBUTTONDOWN
   // Linux: X11 events
   // macOS: Cocoa events
   // ↓ Qt内部转换
   // QMouseEvent, QKeyEvent, QPaintEvent
   ```

   Qt 程序启动时执行`QApplication::exec()`，这是一个持续运行的循环函数，不断从事件队列消费事件：

   ```cpp
   int main(int argc, char *argv[]) {
       QApplication app(argc, argv);
       MainWindow w;
       w.show();
       return app.exec();  // 启动事件循环
   }
   {
         int QApplication::exec() {
              QEventLoop eventLoop;
              return eventLoop.exec();  // 进入事件循环
         }
    }
    {   
        int QEventLoop::exec() {
              while (true) {
                  QEvent *event = fetchNextEvent(); // 从队列取出事件
                  if (event) {
                      QCoreApplication::notify(event->target(), event); // 分发事件
                  } else {
                      waitForEvent(); // 队列空时阻塞等待
                  }
              }
            return exitCode;
        }
   }
   ```

   事件循环基于操作系统消息机制，封装在`QEventLoop`类中。Qt 将平台消息转换为`QEvent`对象并放入事件队列（由`QCoreApplication`管理）。执行`app.exec()`时启动事件循环机制，通过`QEventLoop::exec()`进行 while 循环，不断取出并处理事件。

   总结：`QApplication::exec()`启动事件循环，持续从事件队列消费事件，调用`QCoreApplication::notify()`分发事件。

2. **Qt 对事件的分发**

   Qt 的事件分发是直接传入目标控件，而非父对象逐层传递。当鼠标点击发生时，Qt 精准定位最终目标控件（如`QPushButton`），直接发送事件给它。这种定位在`QApplication::notify()`中完成，借助`QWidget::find()`等机制确定接收事件的具体控件。取出事件后，通过`QCoreApplication::notify(QObject *receiver, QEvent *event)`确定接收事件的控件并分发。该函数负责将事件分发给接收者，并调用`receiver->event(event)`函数。不同事件的分发方式：

   - **鼠标事件**：通过坐标映射确定对应控件接收
   - **键盘事件**：由获得焦点的控件接收
   - **定时器事件**：由设置了`QTimer`的控件或对象接收
   - **自定义事件**：手动投递或发送
   | 类型                | 分发方式                                   |
   | ------------------- | ------------------------------------------ |
   | 鼠标/键盘/触摸事件  | 🚀 直接分发给目标控件                      |
   | 绘制事件 PaintEvent | 🧱 由外层控件递归向子控件调用              |
   | 自定义事件          | 🚀 使用`postEvent`/`sendEvent`手动指定目标 |
   | 拦截机制            | 🛑 `installEventFilter()`先于正常分发      |

   **注意**：普通输入事件直接发送至目标控件，但绘制事件（`QPaintEvent`）不同。绘制事件由框架自动产生，分发顺序按控件层级从外到内调用，如`MainWindow::paintEvent() → QWidget::paintEvent() → QPushButton::paintEvent()`。

   以鼠标事件为例：

   ```cpp
   // 在 QApplication::notify 中
   // Qt直接定位目标控件receiver，不逐层传递
   {
        bool QCoreApplication::notify(QObject* receiver, QEvent* ev) {
            if (!receiver) return false;

            for (QObject* filter : receiver->installedEventFilters()) {
                if (filter->eventFilter(receiver, ev)) {
                    return true; 
                }
            }

            bool handled = receiver->event(ev); // 对 QWidget 来说，会在这里进入 QWidget::event
            return handled;
        }
   }
   {    
        bool QWidget::event(QEvent *ev) {
            switch (ev->type()) {
                case QEvent::MouseButtonPress:
                    mousePressEvent(static_cast<QMouseEvent*>(ev));
                    return true;
                case QEvent::KeyPress:
                    keyPressEvent(static_cast<QKeyEvent*>(ev));
                    return true;
                // 其它事件类型...
                default:
                    return QWidget::event(ev); // 交给基类处理/默认分发
            }
        }
   }

   ```

3. **控件对事件的消费**

   事件到达控件（QObject 派生类）后，先调用`event()`函数，再分发给具体处理函数：

   ```cpp
   bool QWidget::event(QEvent *e) {
       switch (e->type()) {
           case QEvent::MouseButtonPress:
               return mousePressEvent(static_cast<QMouseEvent *>(e));
           case QEvent::KeyPress:
               return keyPressEvent(static_cast<QKeyEvent *>(e));
           ...
       }
       return false;
   }
   ```

   `event()`是控件处理所有事件的统一入口，Qt 根据事件类型调用专门的函数。开发者可重写这些处理函数实现自定义行为。

   **事件处理返回值的意义：**

   - **返回`true`**：事件已处理完毕，Qt 事件系统认为不需要再传递给其他对象（包括父控件）
   - **返回`false`**：当前控件未处理该事件，Qt 事件系统将继续分发给其他对象。一般是父对象，但也可能是安装的事件过滤器等，也有可能是同级对象，具体取决于事件类型和分发机制。

   返回值决定事件是否"终止传播"：`true`终止传播，`false`允许事件继续传递。

#### 1.3 如何介入事件处理流程的时机与方式

使用事件过滤器（事件拦截机制）可在事件到达目标控件**之前**进行拦截处理：

```cpp
    // 事件过滤器类 MyFilter
   {
        bool QCoreApplication::notify(QObject* receiver, QEvent* ev) {
            if (!receiver) return false;

            // 事件过滤器优先处理
            for (QObject* filter : receiver->installedEventFilters()) {
                if (filter->eventFilter(receiver, ev)) {
                    return true; 
                }
            }

            bool handled = receiver->event(ev);
            return handled;
        }
   }

    {
        bool MyFilter::eventFilter(QObject *watched, QEvent *event) {
            if (event->type() == QEvent::KeyPress) {
                qDebug() << "Key pressed!";
                return true;
            }
            return false;
    }

    targetWidget->installEventFilter(myFilter);
}
// 注意：此行为不会对子对象生效，如需对子对象安装eventFilter，需要找到子对象调用此方法
```

`eventFilter()`是`QObject`类的成员函数，通常在`QObject`或其子类中重写，用于过滤其他对象的事件。安装事件过滤器后，当目标对象接收事件时，`eventFilter()`函数优先被调用，可以决定是否拦截事件或进行特殊处理。

### 2. 事件的生成

在 Qt 中，事件（`QEvent`）是对象间传递信息的机制。除了外部事件（鼠标、键盘、窗口重绘等），还有系统内部事件（定时器消息、进程间消息等）。事件的构造函数不是私有的，我们可以直接从事件基类派生并定义自己的事件类型。可以说事件的生成主要有两种方式：操作系统产生（如鼠标点击、键盘输入等交互事件）和程序主动生成。这里不讨论操作系统产生的事件，重点介绍程序如何主动生成和发送事件。

#### 2.1 主动生成事件的方式

**(1) `sendEvent(QObject *receiver, QEvent *event)`**

- **同步调用**：事件立即发送到目标对象，调用链立刻进入`receiver->event()`
- 事件处理完成后才返回调用者
- 不进入 Qt 事件队列，不等待事件循环
- 适合**需要立即执行的场景**
- 因为立即执行，若在非 UI 线程调用，会违反线程亲和性，可能导致崩溃
- 会阻塞当前线程直到事件处理完成

```cpp
QMouseEvent event(QEvent::MouseButtonPress, QPointF(10, 10), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
QCoreApplication::sendEvent(widget, &event);  // 立即调用 widget->event(&event)
```

**(2) `postEvent(QObject *receiver, QEvent *event)`**

- **异步调用**：将事件放入 Qt 事件队列，等到事件循环处理时才调用`receiver->event()`
- 不会立即处理，返回时事件还未处理
- 适合跨线程通信、延迟处理、避免阻塞
- `postEvent`会自动接管`event`的内存（Qt 事件队列负责 delete）
- 目标对象销毁时，未处理的事件会被自动丢弃并释放
- 更安全地跨线程发送事件，Qt 会把事件派发到目标对象所在线程的事件循环

```cpp
QMouseEvent *event = new QMouseEvent(QEvent::MouseButtonPress, QPointF(10, 10), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
QCoreApplication::postEvent(widget, event);  // 放入事件队列，稍后执行
```

**(3) `sendPostedEvents(...)` —— 刷新/处理已入队的 postEvent 事件**

- 作用：立即处理当前线程事件队列中已由 `postEvent()` 放入的“已挂起（posted）”事件，等价于将若干已排队事件立即分发给它们的接收者而不等待常规的事件循环调度。
- 常用重载：
  - `QCoreApplication::sendPostedEvents()` —— 处理所有已挂起的事件（当前线程的事件队列）。
  - `QCoreApplication::sendPostedEvents(QObject *receiver, int eventType = 0)` —— 仅处理目标对象（和可选事件类型）对应的已挂起事件。
- 与 `sendEvent` 的区别：  
  - `sendEvent` 是直接、同步地把一个新构造的事件交给指定接收者并立即调用 `receiver->event()`；  
  - `sendPostedEvents` 是把已经通过 `postEvent` 放入队列的事件取出并立即处理（用于“刷新”或强制将排队事件送达），通常由框架内部调用，也可由应用在特殊场景下使用以强制刷新事件处理。
- 与 `postEvent` 的关系：`postEvent` 将事件入队并交由 Qt 管理内存；`sendPostedEvents` 则是一个主动“冲刷队列”的操作，促使这些被 post 的事件立即被派发。
- 注意事项：
  - 只能在接收者所属线程调用（线程亲和性要求）。
  - 不改变事件的所有权语义：被处理的事件仍由 Qt 负责释放（postEvent 提交后）。
  - 应谨慎使用；频繁强制刷新可能导致复杂的重入问题或破坏事件循环期望的调度顺序。

示例（立即处理目标对象的已 post 事件）：

```cpp
// 在主线程中（或接收者所属线程）
QCoreApplication::postEvent(widget, new QEvent(QEvent::User));
// 强制立即处理所有已挂起的事件（而不是等到下一个事件循环迭代）
QCoreApplication::sendPostedEvents(widget, QEvent::User);
```

**（4）挂起事件的提前消费 - `processEvents`**

`processEvents()`是在阻塞代码中促使 Qt 对已排队事件进行"抢先处理"，维持界面响应性的关键手段：

```cpp
void MainWindow::onLoadClicked() {
    // UI显示"正在加载"
    ui->label->setText("Loading...");

    // 这里不调用 processEvents，UI 可能不会立即刷新
    // 开始加载一个大文件（阻塞主线程）
    loadBigFile();

    // 加载完再刷新 UI
    ui->label->setText("Load done");
}
```

在此实现中，由于设置`label`文本后未调用`processEvents()`，执行`loadBigFile()`这一阻塞操作时，UI 可能无法及时刷新显示"Loading..."。

改进后的实现：

```cpp
void MainWindow::onLoadClicked() {
    ui->label->setText("Loading...");
    qApp->processEvents();  // 立即处理事件，刷新界面

    loadBigFile(); // 阻塞操作

    ui->label->setText("Load done");
}
```

`processEvents()`方法处理事件队列中的所有挂起事件，包括用户输入、窗口更新、定时器事件等。通过调用`qApp->processEvents()`，在设置文本后立即处理事件，确保 UI 及时刷新。

**使用注意事项：**

1. **性能问题**：频繁调用可能引发性能下降，每次调用都会处理所有挂起事件
2. **避免递归事件**：在事件处理过程中再次调用可能导致递归，使逻辑复杂
3. **替代方案**：优先采用异步操作（如`QThread`或`QtConcurrent`）防止阻塞事件循环



### 2. 子事件循环

#### 2.1 什么是子事件循环？

现在有这么一个场景，如果我想做文件未保存，点击关闭，然后弹出一个对话框（确切来说，是模态对话框），问是否确定未保存就关闭的功能就需要这个能力。从用户体验上来说，当前对话框需要优先处理，其他任何原有功能按钮都不需要响应了。从代码那理解就是，这个时候不希望有任何其他事件被处理，直到我处理完这个对话框为止。实现这个目的就需要子事件循环。

正如前所述，Qt 应用程序启动时会创建一个主事件循环（Main Event Loop），通过调用`QApplication::exec()`进入持续运行的循环状态，负责处理所有事件。那只需要复用事件循环逻辑，新增一个子事件循环（Sub Event Loop），来暂停主事件循环流程，这个时候操作系统产生的事件只会被放入到子事件循环的事件队列中。而子事件循环不认知原有功能按钮等控件，只认知当前对话框的事件处理。等对话框处理完毕后，子事件循环退出，主事件循环恢复继续处理原有事件。如此子事件循环就实现了“暂停当前事件处理流程，专注处理特定任务”的能力。

当然，子事件循环并不局限于这种模态对话框场景，任何需要暂停当前操作流程、等待用户输入或异步事件完成的场景都可以使用子事件循环。 常见应用场景包括：

1. **暂停当前函数执行以显示模态对话框**：如`QDialog::exec()`利用子事件循环暂停当前操作流程，等待用户输入

2. **等待异步事件完成**：

   ```cpp
   QEventLoop loop;
   connect(task, &AsyncTask::done, &loop, &QEventLoop::quit);
   loop.exec();  // 等待异步信号触发
   ```

3. **在不中断主事件循环的前提下维持 UI 响应性**：
   ```cpp
   QEventLoop loop;
   while (!operationFinished) {
       doOneStepOfLongTask();
       loop.processEvents();  // 处理用户输入和界面刷新
       if (shouldCancelOperation) break;
   }
   ```

其中第三个场景可能一下子不是很理解，后面会继续补充。

`QEventLoop`主要接口：

| 接口名                                                            | 说明                                         |
| ----------------------------------------------------------------- | -------------------------------------------- |
| `exec(QEventLoop::ProcessEventsFlags flags = AllEvents)`          | 启动事件循环                                 |
| `exit(int returnCode = 0)`                                        | 停止事件循环，并返回状态码                   |
| `quit()`                                                          | 信号：用于退出事件循环                       |
| `isRunning()`                                                     | 判断事件循环是否正在运行                     |
| `processEvents(QEventLoop::ProcessEventsFlags flags = AllEvents)` | 立即处理所有待处理事件                       |
| `wakeUp()`                                                        | 唤醒处于阻塞状态的事件循环，常用于线程间通信 |

- **`wakeUp()`**：主要用于唤醒因事件队列无事件而阻塞的事件循环，通常在多线程场景下用于线程间通信
- **`isRunning()`**：判断当前是否正在运行事件循环，避免重复调用`exec()`防止嵌套过深或死锁

### 3. 如何实现同步形式的UI 交互？

在 UI 交互的处理中，常有一种如此要求的需求：

```cpp
StartDrawLineCommand();
auto pnt1 = GetPoint("请选择起点");  // 等待用户点击
auto pnt2 = GetPoint("请选择终点");  // 再等待用户点击
DrawLine(pnt1, pnt2);
```

这种同步执行流程直观清晰：一行一行执行，`GetPoint()`会"停下来等待"用户点击，用户点击后函数返回再继续执行下一行。这种写法就像控制台程序或脚本那样，自然清晰，也便于维护。

可那如何实现`GetPoint()`这个函数呢？它需要等待用户点击，然后返回点击的坐标。在这个过程中界面不能卡死，比如说我鼠标移动了，界面要能刷新，按钮要能点，这些都不能卡死，而且又要让点击产生的`mouseClick`事件是专门为了当前的这个`GetPoint`处理，不让其他`widget`给消费，还又不能过分复杂化。特别是`GetPoint()`这个函数的调用方式是同步的，必须等用户点完才能返回。

只能说事件循环机制，天然就是为了实现异步而存在，和同步不兼容的。可以这么理解：产生的事件都是塞进事件队列里，事件队列按顺序处理事件，即异步消费；不能够产生事件，不入事件队列，直接同步消费。从事件的消费角度来说，事件循环机制天然是异步的，无法做到同步等待用户输入。

为了实现这种同步机制，一般通过子事件循环模拟同步等待。

#### 3.1 使用 QEventLoop 启动“子事件循环”

这就需要前面提到的子事件循环机制。通过`QEventLoop`，它可以临时开启一个新的事件循环，让 UI 不会卡死，同时主流程“停下来等结果”，模拟同步行为。

示意代码如下：

```cpp
QPoint GetPoint(MyCanvas *viewport, const QString &hint) {
    QPoint point;
    if (!viewport) return point;

    QEventLoop loop;
    QPointer<MyCanvas> vp(viewport);            
    QMetaObject::Connection conn;

    conn = QObject::connect(vp.data(), &MyCanvas::clicked, [&](QPoint pt){
        point = pt;
        QObject::disconnect(conn);              
        loop.quit();
    });

    showHint(hint);
    loop.exec();  // 启动子事件循环，等待用户点击，这里会“暂停”主流程，产生同步阻塞效果
    return point;                               
}
```

你可以理解为：主流程暂时“挂起”，进入一个新的事件处理阶段，即`loop.exec()`；用户点击后触发回调，退出循环，即`loop.quit()`，主流程恢复继续执行。这就实现了看起来是同步的等待，但实际上 Qt 仍然在正常处理事件，不会卡 UI。底层由事件驱动 + 子事件循环机制支撑，表面上是“同步流程”，实际上是异步事件响应。

这种做法在 Qt 的机制上构建了一套统一的指令调度和交互系统，既保留异步驱动的优势，又提供可控、清晰的"同步式"交互体验。

#### 3.2 协程方式实现同步的 ui 交互

随着 C++20 引入协程支持，我们可以使用更现代的方式来实现看似同步的 UI 交互，避免复杂的事件循环嵌套。

##### 3.2.1 Qt 协程 UI 交互框架实现

首先，我们需要定义一个协程框架来处理 UI 交互：

```cpp
#include <coroutine>
#include <optional>
#include <QEventLoop>
#include <QTimer>
#include <QMouseEvent>
#include <QWidget>
#include <QApplication>

// 协程任务类型
template<typename T>
struct Task {
    struct promise_type {
        T value{};
        std::exception_ptr exception = nullptr;

        Task get_return_object() {
            return Task{std::coroutine_handle<promise_type>::from_promise(*this)};
        }

        std::suspend_never initial_suspend() noexcept { return {}; }
        std::suspend_never final_suspend() noexcept { return {}; }

        void return_value(T val) { value = std::move(val); }

        void unhandled_exception() {
            exception = std::current_exception();
        }
    };

    std::coroutine_handle<promise_type> coro;

    Task(std::coroutine_handle<promise_type> h) : coro(h) {}

    ~Task() {
        if (coro) coro.destroy();
    }

    // 移动语义
    Task(Task&& other) noexcept : coro(std::exchange(other.coro, {})) {}
    Task& operator=(Task&& other) noexcept {
        if (this != &other) {
            if (coro) coro.destroy();
            coro = std::exchange(other.coro, {});
        }
        return *this;
    }

    // 禁止拷贝
    Task(const Task&) = delete;
    Task& operator=(const Task&) = delete;

    T get_result() {
        if (coro.promise().exception) {
            std::rethrow_exception(coro.promise().exception);
        }
        return coro.promise().value;
    }
};

// 等待用户点击的 awaiter
class PointAwaiter : public QObject {
    Q_OBJECT

public:
    PointAwaiter(QWidget* widget, const QString& hint)
        : widget_(widget), hint_(hint) {}

    bool await_ready() const noexcept { return false; }

    void await_suspend(std::coroutine_handle<> handle) {
        handle_ = handle;
        showHint(hint_);
        installEventFilter();
    }

    QPoint await_resume() {
        removeEventFilter();
        return result_point_;
    }

private slots:
    void onTimeout() {
        removeEventFilter();
        cancelled_ = true;
        if (handle_) {
            handle_.resume();
        }
    }

private:
    QWidget* widget_;
    QString hint_;
    QPoint result_point_;
    std::coroutine_handle<> handle_;
    bool cancelled_ = false;
    QTimer* timeout_timer_ = nullptr;

    void showHint(const QString& text) {
        if (widget_) {
            widget_->setToolTip(text);
            widget_->setStatusTip(text);
        }
    }

    void installEventFilter() {
        if (widget_) {
            widget_->installEventFilter(this);

            // 设置超时机制
            timeout_timer_ = new QTimer(this);
            timeout_timer_->setSingleShot(true);
            connect(timeout_timer_, &QTimer::timeout, this, &PointAwaiter::onTimeout);
            timeout_timer_->start(30000); // 30秒超时
        }
    }

    void removeEventFilter() {
        if (widget_) {
            widget_->removeEventFilter(this);
        }
        if (timeout_timer_) {
            timeout_timer_->stop();
            timeout_timer_->deleteLater();
            timeout_timer_ = nullptr;
        }
    }

    bool eventFilter(QObject* obj, QEvent* event) override {
        if (event->type() == QEvent::MouseButtonPress) {
            QMouseEvent* mouseEvent = static_cast<QMouseEvent*>(event);
            if (mouseEvent->button() == Qt::LeftButton) {
                result_point_ = mouseEvent->pos();
                removeEventFilter();
                if (handle_) {
                    handle_.resume();
                }
                return true; // 事件已处理
            }
        } else if (event->type() == QEvent::KeyPress) {
            QKeyEvent* keyEvent = static_cast<QKeyEvent*>(event);
            if (keyEvent->key() == Qt::Key_Escape) {
                cancelled_ = true;
                removeEventFilter();
                if (handle_) {
                    handle_.resume();
                }
                return true;
            }
        }
        return QObject::eventFilter(obj, event);
    }
};
```

##### 3.2.2 协程 UI 交互的实际应用

使用上述框架，我们可以实现非常自然的 UI 交互逻辑：

```cpp
// 绘制线条的协程函数 - 代码看起来是同步的！
Task<bool> drawLineCommand(QWidget* canvas) {
    try {
        // 获取起点
        QPoint startPoint = co_await PointAwaiter(canvas, "请选择起点");
        // 显示临时标记
        showTemporaryMarker(startPoint);
        // 获取终点
        QPoint endPoint = co_await PointAwaiter(canvas, "请选择终点");
        // 绘制线条
        drawLine(startPoint, endPoint);
        co_return true;

    } catch (const std::exception& e) {
        qDebug() << "绘制线条被取消:" << e.what();
        co_return false;
    }
}

// 嵌套命令的例子 - 组合多个协程
Task<bool> complexDrawingCommand(QWidget* canvas) {
    // 先画一条线
    bool lineResult = co_await drawLineCommand(canvas);
    if (!lineResult) {
        co_return false;
    }

    co_return lineResult;
}
```

##### 3.2.3 协程任务的启动和管理

为了在 Qt 应用中使用协程，我们需要一个任务调度器：

```cpp
class CoroutineScheduler : public QObject {
    Q_OBJECT

public:
    template<typename T>
    void schedule(Task<T> task) {
        // 使用QTimer让协程在事件循环中执行
        QTimer::singleShot(0, this, [this, task = std::move(task)]() mutable {
            try {
                // 协程会在需要等待时自动暂停
                // 当用户操作完成时会自动恢复
                T result = task.get_result();
                emit taskCompleted(QVariant::fromValue(result));
            } catch (const std::exception& e) {
                qDebug() << "协程执行异常:" << e.what();
                emit taskFailed(QString::fromStdString(e.what()));
            }
        });
    }

signals:
    void taskCompleted(const QVariant& result);
    void taskFailed(const QString& error);

private:
    std::vector<std::unique_ptr<QObject>> activeTasks_;
};

// 在主窗口中使用
class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    MainWindow(QWidget* parent = nullptr) : QMainWindow(parent) {
        setupUI();

        connect(&scheduler_, &CoroutineScheduler::taskCompleted,
                this, &MainWindow::onTaskCompleted);
        connect(&scheduler_, &CoroutineScheduler::taskFailed,
                this, &MainWindow::onTaskFailed);
    }

private slots:
    void onDrawLineClicked() {
        scheduler_.schedule(drawLineCommand(ui->canvas));
    }

    void onDrawRectClicked() {
        scheduler_.schedule(drawRectangleCommand(ui->canvas));
    }

    void onComplexDrawClicked() {
        scheduler_.schedule(complexDrawingCommand(ui->canvas));
    }

    void onTaskCompleted(const QVariant& result) {
        statusBar()->showMessage("操作完成", 2000);
    }

    void onTaskFailed(const QString& error) {
        statusBar()->showMessage(QString("操作失败: %1").arg(error), 5000);
    }

private:
    CoroutineScheduler scheduler_;
    // UI 组件...
};
```


### 99. quiz

#### 1. 多线程场景下的事件处理问题

在 Qt 中，只有主线程（即 GUI 线程）能够对 UI 控件进行操作，原因主要有以下两点：

1. **事件循环的主线程限制**：子线程不能直接调用 UI 控件的方法或访问 UI，否则会产生未定义行为，甚至导致程序崩溃。这是因为 UI 组件的创建与管理均在主线程中完成，其生命周期与主线程紧密相关。若子线程对 UI 组件进行操作，极有可能在 UI 组件尚未完全创建或已被销毁时进行访问，进而引发错误。

2. **UI 框架的线程安全性**：Qt 的 UI 框架并非线程安全。若多个线程同时对 UI 组件进行操作，极易引发数据竞争。例如，当两个线程同时试图修改同一个按钮的文本时，按钮的文本内容将处于不可预测状态，严重时会致使程序崩溃。

Qt 的 UI 更新依赖于事件循环，主事件循环运行在主线程，负责处理各类 UI 事件，如绘制、重绘、鼠标点击等。而子线程没有自身的主事件循环，无法正确处理这些 UI 事件。若在子线程中进行 UI 操作，很可能导致 UI 组件无法正确更新或重绘。

在 Qt 客户端程序中，子线程不能执行 UI 操作，可通过信号/槽机制（`Qt::QueuedConnection`）或使用 `QMetaObject::invokeMethod` 实现子线程与主线程的通信，从而安全地更新 UI。以下是示例代码：

```cpp
#include <QApplication>
#include <QWidget>
#include <QLabel>
#include <QVBoxLayout>
#include <QThread>
#include <QMetaObject>

class WorkerThread : public QThread {
    Q_OBJECT
signals:
    void updateSignal(const QString&);

public:
    void run() override {
        QThread::sleep(2);
        emit updateSignal("Updated from thread");
    }
};

class MainWindow : public QWidget {
    Q_OBJECT

public:
    MainWindow() {
        QLabel* label = new QLabel("Initial text");
        QVBoxLayout* layout = new QVBoxLayout(this);
        layout->addWidget(label);

        WorkerThread* thread = new WorkerThread(this);
        connect(thread, &WorkerThread::updateSignal, [label](const QString& text) {
            label->setText(text);
        });
        thread->start();
    }
};

int main(int argc, char *argv[]) {
    QApplication a(argc, argv);
    MainWindow w;
    w.show();
    return a.exec();
}
```

在上述示例中，`WorkerThread` 子线程通过 `updateSignal` 信号将消息发送到主线程，主线程接收到信号后更新 `QLabel` 的文本。若直接在子线程中更新 `QLabel` 的文本，就会出现问题。

总之，为确保程序的稳定性与正确性，UI 操作应在主线程中进行，子线程可借助信号与槽机制或 `QMetaObject::invokeMethod` 与主线程通信，由主线程完成 UI 更新。

#### 2. 何时需使用 QSignalBlocker？

QSignalBlocker 在以下情形中颇具效用：

1. **状态修改但避免触发信号**：当需对对象状态进行修改，同时又不希望该修改触发任何信号时，可使用 QSignalBlocker。比如，更新 `QSpinBox` 的值，但不希望触发 `valueChanged` 信号。在此场景下，QSignalBlocker 可暂时阻断信号发射，确保状态修改过程不受信号处理逻辑干扰。
2. **批量操作后统一处理信号**：若要执行一系列操作，且这些操作可能触发多个信号，但期望仅在所有操作完成后再处理这些信号，QSignalBlocker 就派上用场了。例如，对 `QStandardItemModel` 的多个项进行修改，只希望在全部修改完成后再更新视图。利用 QSignalBlocker 可在操作期间抑制信号发射，待所有操作结束后，再让信号正常触发，从而实现对信号处理时机的精准控制。
3. **防止信号循环**：当存在两个相互关联的控件，一个控件状态改变会引发另一个控件状态改变，反之亦然时，为避免在特定时间段内产生循环信号，可使用 QSignalBlocker。比如，在修改其中一个控件状态时，通过 QSignalBlocker 阻止其发射信号，有效避免无限信号循环的产生。

需留意的是，QSignalBlocker 会阻断所有信号，包括可能期望处理的信号，所以应谨慎使用。若有可能，应通过优化代码设计，从根源上避免不必要的信号触发，而非过度依赖 QSignalBlocker。
