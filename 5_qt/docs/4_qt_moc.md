---
layout: post
title: （四）Qt 那些事儿：Qt的核心机制-MOC 机制
categories: C++
related_posts: True
tags: Qt
toc:
  sidebar: right
---

## （四）Qt 那些事儿：Qt 的核心机制-MOC 机制

### 0. moc 基本概念

**MOC（Meta-Object Compiler，元对象编译器）** 是 Qt 自带的预处理工具，扫描包含特定宏（如`Q_OBJECT`、`signals`、`slots`等）的头文件，自动生成额外的 C++源码文件（通常命名为`moc_xxx.cpp`）。这些生成文件与用户代码一同被标准 C++编译器编译，构建 Qt 的**元对象系统（Meta-Object System）**。

MOC 本质上是 Qt 对标准 C++的**语言级扩展机制**，通过自动生成补充代码，弥补 C++在反射、运行时类型信息、动态通信等方面的不足。moc 文件就是 Qt 在编译期“把类的反射/信号/属性信息”扁平化成一组静态表 + 分派/桥接函数 —— 这些表由 QMetaObject 在运行时解释并驱动信号/槽、属性、枚举和动态调用。

**主要功能**：

| 功能           | 描述                 | 实现方式                       |
| -------------- | -------------------- | ------------------------------ |
| 元对象信息     | 提供运行时类型信息   | 生成类名、方法、属性的元数据表 |
| 动态属性       | 支持运行时属性读写   | 解析`Q_PROPERTY`宏生成访问接口 |
| 信号与槽机制   | 实现对象间松耦合通信 | 生成信号实现代码和连接管理     |
| 运行时方法调用 | 通过字符串名调用方法 | 处理`Q_INVOKABLE`和槽函数      |
| 国际化支持     | 处理翻译相关接口     | 生成`tr()`等国际化代码结构     |

**工作流程**：

1. **扫描代码**：查找包含`Q_OBJECT`宏的类，分析信号、槽、属性等元素
2. **生成元对象代码**：为每个符合条件的类生成对应的`moc_xxx.cpp`文件
3. **编译与链接**：生成的代码（`moc_xxx.cpp`）与用户源码一起编译到最终可执行文件

**使用条件**：

- 类中定义了信号（`signals`）
- 类中定义了槽（`slots`）
- 类中使用`Q_PROPERTY`定义了属性
- 类中使用`Q_INVOKABLE`暴露方法给元对象系统

**生成的代码结构**：

1. **字符串表**：存储类名、方法名、参数名等
2. **元数据表**：描述方法数量、属性数量、参数类型等
3. **静态调用分派函数**：处理信号发射和方法调用
4. **静态元对象**：包含所有元信息
5. **元对象接口实现**：提供运行时访问接口
6. **信号函数实现**：自动生成的信号发射代码

一般而言，MOC 的触发和生成过程由构建系统（如 qmake、CMake）自动管理，开发者只需在类定义中正确使用`Q_OBJECT`等宏，并确保生成的`moc_xxx.cpp`文件被编译链接即可。

### 1. Qt 的元对象信息

下面，首先以这一段代码为例子，讲解 Qt 会生成了什么元对象信息。这些云对象信息是 Qt 的反射机制的核心，支持信号槽、属性访问、动态调用等功能。

什么是反射呢？ 反射是指在运行时检查和调用对象的属性和方法的能力。Qt 的元对象系统为 C++ 提供了类似动态语言的反射机制，使得程序在运行时能够获取类的类型信息、枚举属性、动态调用方法等。

```c++
#include <QObject>
class MyObject : public QObject {
    Q_OBJECT  // 必须添加此宏，否则 MOC 不会处理
public:
signals:
    void mySignal(int value);  // 信号
slots:
    void mySlot(int value);    // 槽函数
};
```

它还生成字符串池、二进制描述表、分派函数、信号实现、属性/枚举的辅助描述与若干桥接代码。这些共同实现了 Qt 的反射、信号/槽与属性系统。QMetaObject 则通过一套完整的表/索引/偏移接口把这些信息以可查询、可调用的形式暴露出来，支持动态调用、反射枚举、属性访问与跨线程参数传递等功能。

其意义在于

1. **获取类名**：使用 `className()` 方法获取运行时类名。
2. **获取和设置属性**：使用 `property()`、`setProperty()` 或通过 `QMetaProperty` 访问属性。
3. **调用方法**：使用 `QMetaObject::invokeMethod()` 动态调用对象的方法。
4. **枚举元数据**：遍历类的属性列表、信号槽列表、枚举类型等。

- moc（除了生成 static QMetaObject 外）常见输出（精简一览）

  - `qt_meta_stringdata_x`（字符串池）：类名 / 方法名 / 参数名等以单块 C 字符串存放，其他表用索引引用。
  - `qt_meta_data_x`（元数据数组）：紧凑的二进制描述表（revision、方法/属性计数、偏移、参数类型索引、flags 等）。
  - `qt_static_metacall`：静态分派器（methodId → C++ 调用），供 invoke/connect 使用。
  - `qt_metacall`：实例层级的入口（会先向父类委派），处理动态调用与参数注册。
  - 信号实现：moc 为每个 signal 生成成员函数（构造参数指针数组并调用 QMetaObject::activate）。
  - 属性/枚举的辅助代码：getter/setter wrapper、QMetaEnum 映射、Q_CLASSINFO 桥接等。
  - 自动连接表与插件元数据：connectSlotsByName 表、Q_PLUGIN_METADATA 的 JSON 桥接代码。

- qt_meta\_\* 与运行时的对应关系（快速对照）

  - 字符串池（qt_meta_stringdata） ⇄ QMetaObject 中的名字索引（className / method name / param name）
  - 元数据数组（qt_meta_data） ⇄ QMetaMethod / QMetaProperty 的计数、偏移与类型描述
  - qt_static_metacall / qt_metacall ⇄ QMetaObject::invokeMethod / QMetaMethod::invoke 的底层实现
  - signal 成员函数 ⇄ QMetaObject::activate（决定直接调用或封装为事件以支持跨线程）

- QMetaObject 常见可查询信息（按用途分组）
  - `类型基础`：
    - className(), superClass(), metaObject(), staticMetaObject
  - `方法`（反射/调用）
    - methodCount()/method(i)、methodOffset()
    - indexOfMethod()/indexOfSignal()/indexOfSlot()
    - QMetaMethod：signature、parameterTypes、returnType、methodType、invoke()
  - `属性`（反射/读写）
    - propertyCount()/property(i)、propertyOffset()
    - QMetaProperty：name、typeName、isReadable/isWritable、hasNotifySignal、read()/write()
  - `枚举与类信息`
    - enumeratorCount()/enumerator(i)、QMetaEnum（key/value 映射）
    - classInfoCount()/classInfo(i) —— 对应 Q_CLASSINFO
  - `构造与工厂`（若暴露）
    - constructorCount()/constructor(i)、QMetaObject::newInstance
  - `辅助索引与限制`
    - normalizedSignature()/indexOfMethod() 用于精确匹配

```cpp
// 示例：运行时枚举元数据（打印）
QObject *o = &obj;
const QMetaObject *m = o->metaObject();
qDebug() << "class" << m->className();
for (int i = m->propertyOffset(); i < m->propertyCount(); ++i) {
    QMetaProperty p = m->property(i);
    qDebug() << " property:" << p.name() << p.typeName()
             << (p.isReadable()? "R":"") << (p.isWritable()? "W":"")
             << (p.hasNotifySignal()? "NOTIFY":"");
}

for (int i = m->methodOffset(); i < m->methodCount(); ++i) {
    QMetaMethod mm = m->method(i);
    qDebug() << " method:" << mm.methodSignature();
}

int ei = m->indexOfEnumerator("MyEnum");
if (ei >= 0) {
    QMetaEnum me = m->enumerator(ei);
    qDebug() << " enum keys:" << me.keyCount();
}
```

### 2. 信号槽

- **信号槽是什么** Qt 的信号与槽机制是一种高效、灵活的事件处理系统，用于对象之间的通信。它允许一个对象在特定事件发生时**主动通知**其他对象，而接收方可以**自由决定**如何处理，从而实现模块之间的低耦合交互。这种机制极大提升了代码的可维护性与复用性。信号与槽机制依托 MOC（元对象编译器）生成的代码来实现，包括信号与槽的绑定关系、事件传递，以及跨线程通信中的消息封装与分发。

**核心特性**：

- **类型安全**：编译期检查参数类型匹配
- **运行时动态连接**：可在运行时建立或断开连接
- **跨线程通信**：自动处理线程间安全调用
- **多对多连接**：一个信号可连接多个槽，多个信号可连接同一槽

* **信号函数体**不是你写的，moc 生成：内部只干一件事——`QMetaObject::activate`。
* **activate**：同线程直接调，跨线程**打包成事件**投到对方线程。
* **qt_metacall / qt_static_metacall**：把“方法索引 + 参数指针数组”映射到**真正的 C++ 函数调用**。
* **staticMetaObject**：元信息总表，反射、连接、invokeMethod 都靠它。

#### 2.1 信号槽的使用，其声明及连接

```cpp
class Button : public QObject {
    Q_OBJECT
// 信号声明
signals:
    void clicked();                    // 无参信号
    void valueChanged(int newValue);   // 带参信号
};

class Application : public QObject {
    Q_OBJECT
// 槽声明
public slots:
    void onClicked() {
        qDebug() << "Button clicked!";
    }
    void onValueChanged(int value) {
        qDebug() << "Value:" << value;
    }
};

// 信号槽绑定
{
    QObject::connect(&button, &Button::clicked,
                     &app, &Application::onClicked);

    // 不推荐：容易出错且无编译期校验
    QObject::connect(&button, SIGNAL(clicked()), &app, SLOT(onClicked()));
}

// 信号发射
{
    // 推荐写法 — emit 是宏，无运行时开销
    emit mySignal(42);

    // 实际上 moc 为信号生成了一个普通成员函数，因此可以直接调用：
    myObject->mySignal(42); // 等价（但语义上建议使用 emit）

    // 动态调用（运行时、字符串名）：
    QMetaObject::invokeMethod(obj, "someSlot", Qt::QueuedConnection, Q_ARG(int, 1));
}
```

#### 2.2 信号槽背后的实现

假设有如下一个简单的 Qt 类：

##### 2.2.1 信号槽的注册阶段

```cpp
#include <QObject>

class MyObject : public QObject {
    Q_OBJECT  // 必须添加此宏，否则 MOC 不会处理

public:

signals:
    void mySignal(int value);  // 信号
slots:
    void mySlot(int value);    // 槽函数
};
```

在编译流程中，MOC 会扫描该类的头文件，发现 `Q_OBJECT` 宏后解析信号与槽的声明，并生成一个名为 `moc_MyObject.cpp` 的文件，其中包含：

- 用于描述 `mySignal` 和 `mySlot` 的元对象信息表；
- `mySignal` 的具体实现，用于触发元对象系统的连接和事件分发逻辑；

  ```c++
  void MyObject::mySignal(int _t1)
  {
      void *_a[] = { nullptr, const_cast<void*>(reinterpret_cast<const void*>(&_t1)) };
      // 这个过程其实是向发送事件到对应的QObject，需要的信息都会记录在元对象表里面。
      QMetaObject::activate(this, &staticMetaObject, 1, _a);
  }
  ```

- 支持运行时动态调用信号和槽的 `qt_metacall()` 函数及相关辅助函数。
  ```c++
  static void qt_static_metacall(QObject *obj, QMetaObject::Call call, int methodId, void **a) {
        if (call == QMetaObject::InvokeMetaMethod) {
            auto *self = static_cast<MyObject*>(obj);
            switch (methodId) {
            ...
            case 1: { // mySignal(int)
                int arg = *reinterpret_cast<int*>(a[1]);
                self->mySignal(arg);
                break;
            }
            ...
            }
        }
  }
  ```

##### 2.2.2 连接阶段

1. `QObject::connect()`记录信号与槽的绑定关系
2. 根据`Qt::ConnectionType`决定调用方式
3. 将连接信息存储在发送者的连接表中

当调用 `QObject::connect()` 时，Qt 会将信号与槽的绑定关系记录到元对象系统的连接表中，并根据 `Qt::ConnectionType` 决定调用方式（直接调用、事件队列等）。

- `connect(sender, &MyObject::mySignal, receiver, &ReceiverType::someSlot, type)` 时：

1.  利用 **元对象**信息（方法表）拿到信号/槽的**索引**与**参数类型**；
2.  把连接关系挂到 `sender` 的私有连接表里；
3.  记录 `ConnectionType`（`Auto/Direct/Queued/BlockingQueued/Unique` 等）。

- 运行时根据 **发送线程 == 接收线程** 与 `ConnectionType` 决定**直接调用**还是**排队事件**。

##### 2.2.3 发射阶段

1. `emit mySignal(value)`调用 MOC 生成的信号实现
2. 信号实现调用`QMetaObject::activate()`
3. 查找所有连接，根据线程情况选择调用方式：
   - **同线程**：直接函数调用
   - **跨线程**：封装为事件投递到目标线程队列

**连接阶段** 当调用 `QObject::connect()` 时，Qt 会将信号与槽的绑定关系记录到元对象系统的连接表中，并根据 `Qt::ConnectionType` 决定调用方式（直接调用、事件队列等）。

- `connect(sender, &MyObject::mySignal, receiver, &ReceiverType::someSlot, type)` 时：

1.  利用 **元对象**信息（方法表）拿到信号/槽的**索引**与**参数类型**；
2.  把连接关系挂到 `sender` 的私有连接表里；
3.  记录 `ConnectionType`（`Auto/Direct/Queued/BlockingQueued/Unique` 等）。

- 运行时根据 **发送线程 == 接收线程** 与 `ConnectionType` 决定**直接调用**还是**排队事件**。

##### 2.2.4 跨线程处理流程

- **信号和槽跨线程**：当信号和槽跨线程连接时，Qt 借助事件队列机制确保槽函数在正确线程被调用。

Qt 的事件循环与信号槽机制共同构建了强大的事件处理和对象间通信框架，支持同步与异步操作以及跨线程通信。

当不同线程触发信号时，若信号和槽跨越线程（即信号发出者与槽函数接收者位于不同线程），Qt 使用消息队列传递事件：

- 信号触发时，相关事件（即信号激活的动作）被放入事件队列。
- 事件循环按顺序处理队列中的事件。当处理到信号相关事件时，依据 `QObject::connect()` 建立的连接，找到并调用对应的槽函数。
- 若信号和槽在同一线程，槽函数通常直接（同步）调用。若在不同线程，Qt 会将槽函数的调用封装为一个事件，发送到接收者所在线程的事件队列，由该线程的事件循环异步处理。

```
发送线程: emit signal()
    ↓
QMetaObject::activate() 序列化参数
    ↓
投递QMetaCallEvent到目标线程事件队列
    ↓
目标线程: 事件循环处理QMetaCallEvent
    ↓
调用qt_metacall() → 槽函数执行
```

信号与槽的运行原理依赖 Qt 元对象系统：

**跨线程处理** 若信号与槽不在同一线程，Qt 会将调用封装为事件投递到目标线程的事件队列中，由事件循环在合适的时机调用槽函数，保证线程安全。

#### 2.3 信号槽与 event() 函数、回调函数、`QAction`的对比

信号槽的本质**条件触发**，和传统的**事件处理**（如重写 `event()` 函数）、**回调函数**（如函数指针、lambda）以及`QAction`（封装可复用的动作）无本质区别。

只是封装层次和耦合度不同，信号槽机制提供了更高层次的抽象和更强的灵活性，支持多播、跨线程通信和类型安全，而传统事件处理和回调函数则更直接但耦合度较高。

QAction 则是对信号槽机制的进一步封装，提供了可复用的“动作”概念，适用于菜单、工具栏等场景，支持快捷键、图标和状态提示等功能。

| 维度                |                    event()（重写事件处理） | 回调（callback / lambda）    | QAction                                   | 信号 — 槽（signals/slots）                         |
| ------------------- | -----------------------------------------: | ---------------------------- | ----------------------------------------- | -------------------------------------------------- |
| 概念 / 用途         | 处理底层或框架事件（鼠标、键盘、定制事件） | 将行为作为参数传入，直接调用 | 封装可复用的“动作”并提供信号/属性         | Qt 的发布-订阅机制，对象间解耦通信                 |
| 耦合度              |               中等（处理者与事件类型耦合） | 高（调用者需知道回调）       | 低（动作可复用、可绑定多个目标）          | 低（发送者与接收者互不依赖）                       |
| 多播支持            |                             否（单一处理） | 否（需手动组合）             | 部分（多个接收者可连接同一 QAction 信号） | 是（一个信号可连多个槽）                           |
| 同步 / 异步         |                     异步（由事件循环触发） | 同步（除非回调内部异步）     | 支持同步与异步；                          | 支持同步与异步（Direct / Queued / BlockingQueued） |
| 跨线程              |                  依赖事件投递（postEvent） | 需手动同步或使用线程安全队列 | 跨线程需配合信号/事件                     | 原生支持跨线程（Queued，需要注册 metatype）        |
| 类型安全            |                            靠手动检查/封装 | 编译期类型检查（签名匹配）   | 强（信号参数、动作属性有类型）            | 强（编译期检查指针语法；运行时字符串方式较弱）     |
| 参数传递            |                   事件类（可继承携带数据） | 任意（通过捕获或参数）       | 通过信号/属性或触发时传递                 | 明确签名；跨线程需可序列化（qRegisterMetaType）    |
| 可组合性 / 可复用性 |                     低（面向单对象的处理） | 中（需手工组合）             | 高（可在菜单、工具栏重复使用）            | 高（模块间低耦合、高复用）                         |
| 调试/可测性         |                     容易跟踪（覆盖点固定） | 简单（回调直接调用栈）       | 易于测试（有明确触发点）                  | 易于单元测试（可以 invoke 或断言连接）             |
| 典型适用场景        |               需要处理框架事件或自定义事件 | 性能敏感或轻量内联逻辑       | 菜单/工具栏/快捷键/可复用动作             | 模块间通信、异步任务、UI 更新、跨线程通知          |

在 Qt 应用开发中，经常会遇到**一个事件需要多个模块同时响应**的场景。比如用户点击按钮后，需要：

- 清空标签内容；
- 记录日志；
- 通知后端业务模块；
- 启动界面动画。

这些操作分属不同模块，但都依赖同一个“按钮点击”事件。

```cpp
// **信号槽方案**：
// 一个信号连接多个槽
QObject::connect(button, &Button::clicked, label, &QLabel::clear);
QObject::connect(button, &Button::clicked, logger, &Logger::writeLog);
QObject::connect(button, &Button::clicked, backend, &Backend::notify);
QObject::connect(button, &Button::clicked, this, &MainWindow::startAnimation);

// **传统回调方案**：
{
    // 需要手动组合所有操作
    button->setCallback([=]() {
        label->clear();
        logger->writeLog();
        backend->notify();
        startAnimation();
    });
}

{
    // QAction 方案：
    QAction *act = new QAction(tr("Save"), this);
    act->setShortcut(QKeySequence::Save);
    connect(act, &QAction::triggered, this, &MainWindow::saveFile);
    menuFile->addAction(act);
    toolBar->addAction(act);
}

{
    // 自定义 QEvent 并异步发送：
    class MyEvent : public QEvent {
    public:
        static QEvent::Type type() {
            static int t = QEvent::registerEventType();
            return static_cast<QEvent::Type>(t);
        }
        MyEvent(int v): QEvent(type()), value(v) {}
        int value;
    };

    QCoreApplication::postEvent(target, new MyEvent(42));

    // 在 QWidget 中统一拦截（重写 event()）：
    bool MyWidget::event(QEvent *e) {
        if (e->type() == MyEvent::type()) {
            auto *me = static_cast<MyEvent*>(e);
            handleCustom(me->value);
            return true; // 已处理，阻止继续分派
        }
        return QWidget::event(e); // 交给默认分派（mouse/key/...）
    }
}
```

### 3. 动态属性和元属性

#### 3.1 qt 的元属性

元属性是通过 `Q_PROPERTY` 宏声明的属性，MOC 会为其生成对应的元信息，使得这些属性可以在运行时被查询、读写，并且被 Qt 的工具（如 Qt Designer、QML）识别和使用。元属性支持反射操作，可以通过 `QMetaProperty` 获取属性的名称、类型、可读写性等信息，并且可以动态地读取或修改属性值。其意义在于提供了一种机制，使得对象的属性可以在运行时被动态访问和修改，同时也支持工具的集成和自动化处理，极大地增强了 Qt 的灵活性和可扩展性。

比如说，在`QtDesigner`中，`Q_PROPERTY`定义的属性会自动显示在属性编辑器中，允许开发者通过图形界面设置属性值，而不需要编写额外的代码来处理这些属性。这种机制使得 Qt 在开发复杂的用户界面时非常高效和便捷。

- **元对象系统支持**：通过 `Q_PROPERTY` 定义的属性和动态属性都可以在运行时查询、修改，便于反射和脚本绑定。
- **工具支持**：`Q_PROPERTY` 定义的属性可被 Qt Designer、QML 等工具识别并编辑，而直接在类中暴露 `public` 成员变量则无法享受这种支持。
-
- 常见属性标记（在 Q_PROPERTY 中）

  - READ / WRITE / NOTIFY / CONSTANT / DESIGNABLE / STORED / SCRIPTABLE 等 —— 决定可读写性、是否有变更通知及工具可见性。

```cpp
class Person : public QObject {
    Q_OBJECT
    Q_PROPERTY(int age READ age WRITE setAge NOTIFY ageChanged)
    Q_PROPERTY(QString name READ name CONSTANT)
public:
    Person(QObject *p=nullptr): QObject(p), m_age(0) {}
    int age() const { return m_age; }
    void setAge(int v) { if (m_age==v) return; m_age = v; emit ageChanged(v); }
    QString name() const { return QStringLiteral("marco"); }
signals:
    void ageChanged(int);
private:
    int m_age;
};
```

#### 3.2 qt 的动态属性

**动态属性** `QObject` 允许在运行时添加、修改、删除属性，这就是**动态属性**（Dynamic Property）。可以在不修改类定义的情况下，为对象添加额外信息。

```cpp
QObject *obj = new QObject();
// 添加动态属性
obj->setProperty("dynamicProperty", 123);
// 获取动态属性值
QVariant value = obj->property("dynamicProperty");
// 删除动态属性（设置为无效 QVariant）
obj->setProperty("dynamicProperty", QVariant());
// 获取对象的所有动态属性名
QList<QByteArray> props = obj->dynamicPropertyNames();
```

#### 3.3 属性背后的实现

Qt 的不管是元属性还是动态属性功能都依赖于元对象系统。

- **写入**：`QObject::setProperty()` 会先判断属性是否存在于静态属性表（由 `moc` 生成）；如果不存在，则直接将其添加到动态属性表中。
- **读取**：`QObject::property()` 会先查找静态属性表，再查找动态属性表。
- **枚举**：`dynamicPropertyNames()` 会直接返回动态属性表的所有键名。

- 动态属性完全在运行时生效，不需要重新编译类。
- 静态属性由 `moc` 生成的元对象描述；动态属性则由运行时的属性表维护。
- QML、Qt Designer、序列化系统都可以利用这套机制进行对象的属性管理。

在`.ui`中定义的属性也是通过`Q_PROPERTY`暴露的元属性，MOC 生成的代码会将这些属性的信息记录在元对象表中，使得它们在运行时可被查询和修改。

这大大增强了 Qt 的灵活性和可扩展性，使得开发者可以在不修改类定义的情况下动态地为对象添加属性，或者通过工具（如 Qt Designer）方便地设置属性值。

### 98. quiz

#### 1. 为什么 C++ 需要 moc 才能反射？

- 标准 C++ 并没有运行时类型枚举、属性反射等功能（`typeid` 只能返回类名等非常有限的信息）；
- moc 通过 **在编译前生成额外的 C++ 代码**，弥补了这一缺陷，实现了近似动态语言的反射能力；
- 因为一切都是在编译时生成的代码，所以运行时几乎没有额外开销。

**总结**： Qt 的反射是由 moc 在编译期生成元信息表和调用分发代码来实现的，运行时只需查表调用，因此性能较高；相比 Java、C# 这种纯运行时反射机制，Qt 反射更偏向静态生成 + 运行时查表的混合模式。

### 99. appendix

#### 1. moc 代码例子

```cpp
/****************************************************************************
** Meta object code from reading C++ file 'main.cpp'
**
** Created by: The Qt Meta Object Compiler version 67 (Qt 5.14.2)
**
** WARNING! All changes made in this file will be lost!
*****************************************************************************/

#include <QtCore/qbytearray.h>
#include <QtCore/qmetatype.h>

#include <memory>
#if !defined(Q_MOC_OUTPUT_REVISION)
#error "The header file 'main.cpp' doesn't include <QObject>."
#elif Q_MOC_OUTPUT_REVISION != 67
#error "This file was generated using the moc from 5.14.2. It"
#error "cannot be used with the include files from this version of Qt."
#error "(The moc has changed too much.)"
#endif

QT_BEGIN_MOC_NAMESPACE
QT_WARNING_PUSH
QT_WARNING_DISABLE_DEPRECATED

struct qt_meta_stringdata_MyObject_t {
    QByteArrayData data[5];
    char stringdata0[32];
};

#define QT_MOC_LITERAL(idx, ofs, len)                                        \
    Q_STATIC_BYTE_ARRAY_DATA_HEADER_INITIALIZER_WITH_OFFSET(                 \
        len, qptrdiff(offsetof(qt_meta_stringdata_MyObject_t, stringdata0) + \
                      ofs - idx * sizeof(QByteArrayData)))
static const qt_meta_stringdata_MyObject_t qt_meta_stringdata_MyObject = {
    {
        QT_MOC_LITERAL(0, 0, 8),   // "MyObject"
        QT_MOC_LITERAL(1, 9, 8),   // "mySignal"
        QT_MOC_LITERAL(2, 18, 0),  // ""
        QT_MOC_LITERAL(3, 19, 5),  // "value"
        QT_MOC_LITERAL(4, 25, 6)   // "mySlot"

    },
    "MyObject\0mySignal\0\0value\0mySlot"};
#undef QT_MOC_LITERAL

static const uint qt_meta_data_MyObject[] = {

    // content:
    8,      // revision
    0,      // classname
    0, 0,   // classinfo
    2, 14,  // methods
    0, 0,   // properties
    0, 0,   // enums/sets
    0, 0,   // constructors
    0,      // flags
    1,      // signalCount

    // signals: name, argc, parameters, tag, flags
    1, 1, 24, 2, 0x06 /* Public */,

    // slots: name, argc, parameters, tag, flags
    4, 1, 27, 2, 0x0a /* Public */,

    // signals: parameters
    QMetaType::Void, QMetaType::Int, 3,

    // slots: parameters
    QMetaType::Void, QMetaType::Int, 3,

    0  // eod
};

void MyObject::qt_static_metacall(QObject *_o, QMetaObject::Call _c, int _id,
                                  void **_a) {
    if (_c == QMetaObject::InvokeMetaMethod) {
        auto *_t = static_cast<MyObject *>(_o);
        Q_UNUSED(_t)
        switch (_id) {
            case 0:
                _t->mySignal((*reinterpret_cast<int(*)>(_a[1])));
                break;
            case 1:
                _t->mySlot((*reinterpret_cast<int(*)>(_a[1])));
                break;
            default:;
        }
    } else if (_c == QMetaObject::IndexOfMethod) {
        int *result = reinterpret_cast<int *>(_a[0]);
        {
            using _t = void (MyObject::*)(int);
            if (*reinterpret_cast<_t *>(_a[1]) ==
                static_cast<_t>(&MyObject::mySignal)) {
                *result = 0;
                return;
            }
        }
    }
}

QT_INIT_METAOBJECT const QMetaObject MyObject::staticMetaObject = {
    {QMetaObject::SuperData::link<QObject::staticMetaObject>(),
     qt_meta_stringdata_MyObject.data, qt_meta_data_MyObject,
     qt_static_metacall, nullptr, nullptr}};

const QMetaObject *MyObject::metaObject() const {
    return QObject::d_ptr->metaObject ? QObject::d_ptr->dynamicMetaObject()
                                      : &staticMetaObject;
}

void *MyObject::qt_metacast(const char *_clname) {
    if (!_clname) return nullptr;
    if (!strcmp(_clname, qt_meta_stringdata_MyObject.stringdata0))
        return static_cast<void *>(this);
    return QObject::qt_metacast(_clname);
}

int MyObject::qt_metacall(QMetaObject::Call _c, int _id, void **_a) {
    _id = QObject::qt_metacall(_c, _id, _a);
    if (_id < 0) return _id;
    if (_c == QMetaObject::InvokeMetaMethod) {
        if (_id < 2) qt_static_metacall(this, _c, _id, _a);
        _id -= 2;
    } else if (_c == QMetaObject::RegisterMethodArgumentMetaType) {
        if (_id < 2) *reinterpret_cast<int *>(_a[0]) = -1;
        _id -= 2;
    }
    return _id;
}

// SIGNAL 0
void MyObject::mySignal(int _t1) {
    void *_a[] = {nullptr, const_cast<void *>(reinterpret_cast<const void *>(
                               std::addressof(_t1)))};
    QMetaObject::activate(this, &staticMetaObject, 0, _a);
}
QT_WARNING_POP
QT_END_MOC_NAMESPACE

```
