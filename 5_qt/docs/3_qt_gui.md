---
layout: post
title: （三）Qt 那些事儿：GUI 编程
categories: C++
related_posts: True
tags: Qt
toc:
  sidebar: right
---

## （三）Qt 那些事儿：GUI 编程

Qt GUI 编程是 Qt 框架的核心组成部分，提供了丰富的图形用户界面开发工具和组件。通过 widgets（控件）、stylesheet（样式表）、layout（布局）和 MVC（模型-视图-控制器）模式的协同工作，开发者可以构建出功能强大、界面美观、用户体验良好的桌面应用程序。

### 1 Widgets（控件）

Widgets 是 Qt GUI 编程的基础构建块，每个可视化界面元素都是一个 widget。Qt 提供了丰富的预定义控件，同时也支持自定义控件的开发。

#### 1.1 控件类型

- **基础控件类型**

  - 输入控件（Input Widgets）
    - `QLineEdit`：单行文本输入框，支持文本验证、占位符、密码模式等
    - `QTextEdit`：多行富文本编辑器，支持 HTML 格式、图片插入等
    - `QSpinBox/QDoubleSpinBox`：数值输入框，支持范围限制、步长设置
    - `QComboBox`：下拉选择框，支持可编辑和不可编辑模式
  - 显示控件（Display Widgets）
    - `QLabel`：文本和图片显示控件
    - `QProgressBar`：进度条控件
  - 按钮控件（Button Widgets）
    - `QPushButton`：标准按钮
    - `QCheckBox`：复选框
    - `QRadioButton`：单选按钮
    - `QToolButton`：工具按钮
  - 容器控件（Container Widgets）
    - `QGroupBox`：分组框
    - `QTabWidget`：选项卡容器
    - `QStackedWidget`：堆叠容器
    - `QScrollArea`：滚动区域

- **高级控件**

  - 列表和树控件
    - `QListWidget`：简单列表控件
    - `QTreeWidget`：树形控件
    - `QTableWidget`：表格控件
  - 对话框类
    - `QMessageBox`：消息对话框
    - `QFileDialog`：文件选择对话框
    - `QColorDialog`：颜色选择对话框
    - `QFontDialog`：字体选择对话框

- **界面组件**
  - `QDockWidget（停靠窗口）`: DockWidget 是一种可停靠的窗口部件，它可以在主窗口的边缘停靠，并且可以通过拖拽来重新排列位置。
  - `QMdiArea（多文档接口）`：MDI 窗口（Multiple Document Interface，多文档接口窗口）是一种用户界面策略，允许应用程序在一个主窗口中同时打开和处理多个子窗口。

### 2 Stylesheet（样式表）

Qt 样式表（Qt Style Sheets，简称 QSS）是 Qt 用于自定义界面外观的机制，语法和功能类似网页开发中的 CSS，但专为 Qt 控件适配。借助 QSS，开发者能轻松美化 Qt 应用界面，无需大幅改动控件底层实现。

**QSS 的核心特点**：

1. **声明式语法**：与 CSS 类似，用选择器定位控件，属性定义样式。
2. **深度集成 Qt 控件**：支持所有标准控件，识别控件状态（如 hover、pressed 等）。
3. **动态性**：运行时可动态修改样式，实现主题切换。
4. **层叠性**：多个样式规则叠加生效，后定义的覆盖冲突规则。
5. **轻量级**：无需编译，文本解析应用样式，便于快速调整。

**QSS 的局限性**：

1. **特性支持有限**：不支持 CSS 的 Flex 布局、动画等高级特性。
2. **控件兼容性问题**：部分复杂控件（如 `QTableView`）子元素样式定制需特殊处理。
3. **性能影响**：复杂 QSS 规则可能影响界面渲染性能，尤其在多控件场景。

QSS 是 Qt 中强大的界面美化机制，通过类 CSS 语法，开发者能快速定制控件外观，实现个性化界面。它易用且灵活，是 Qt 应用界面设计的重要工具，适合频繁调整界面风格或支持主题切换的场景。

#### 2.1 样式表基础语法

QSS 规则由选择器和声明块构成，格式为：

```css
选择器 {
  属性1: 值1;
  属性2: 值2;
  ...;
}
```

**选择器类型**：

1. **类型选择器**：匹配指定类型控件，如 `QPushButton` 匹配所有按钮。
2. **类选择器**：匹配继承自指定类的控件，如 `.QPushButton` 匹配 `QPushButton` 及其子类。
3. **ID 选择器**：匹配指定 `objectName` 的控件，如 `QPushButton#okBtn` 匹配 `objectName` 为 `okBtn` 的按钮。
4. **属性选择器**：匹配有指定属性的控件，如 `QLineEdit[readOnly="true"]` 匹配只读输入框。
5. **状态选择器**：匹配特定状态的控件，如 `QPushButton:hover` 匹配鼠标悬停的按钮。
6. **后代选择器**：匹配父控件下的子控件，如 `QDialog QPushButton` 匹配对话框中的按钮。

**常用属性**：

1. **颜色**：`color`（文本颜色）、`background-color`（背景色）等。
2. **字体**：`font-family`（字体）、`font-size`（字号）等。
3. **边框**：`border`（边框样式）、`border-radius`（边框圆角）等。
4. **布局**：`padding`（内边距）、`margin`（外边距）等。
5. **背景**：`background-image`（背景图片）、`background-repeat`（背景重复方式）等。

#### 2.2 样式设置

**1. 代码直接设置**：用 `setStyleSheet()` 为单个控件或整个应用设置样式。

    ```cpp
    // 单个按钮设置样式
    QPushButton *btn = new QPushButton("Click Me");
    btn->setStyleSheet("QPushButton { color: white; background-color: blue; border-radius: 5px; }"
                    "QPushButton:hover { background-color: darkblue; }");

    // 为整个应用设置全局样式
    qApp->setStyleSheet("QLineEdit { border: 1px solid gray; padding: 2px; }"
                        "QCheckBox:checked { color: green; }");
    ```

**2. 从文件加载**：将 QSS 样式写入 `.qss` 文件，程序读取应用。

    ```cpp
    // 加载 QSS 文件
    QFile file("style.qss");
    if (file.open(QFile::ReadOnly)) {
        QString style = QLatin1String(file.readAll());
        qApp->setStyleSheet(style);
        file.close();
    }
    ```

**3. Qt Designer 中设置**：在 Qt Designer 的「属性编辑器」里，为控件的 `styleSheet` 属性填写 QSS 规则。

### 3 Layout（布局）

Qt 的控件布局管理机制是一套自动组织界面元素（控件）位置与大小的系统。它能让界面在窗口尺寸改变、屏幕分辨率不同或内容动态调整时，始终保持合理布局结构与视觉协调性，是 Qt 界面开发的核心优势之一，极大简化了跨平台、自适应界面的实现，在多设备、多分辨率场景中不可或缺。

Qt 的布局管理系统提供了自动化的控件位置和尺寸管理，确保界面在不同窗口大小和分辨率下都能正确显示。

#### 3.1 基础布局类型

**核心布局管理器类型**：Qt 提供多种布局管理器类，满足不同布局需求：

1. **QHBoxLayout**：水平布局，控件沿水平方向从左到右排列。
2. **QVBoxLayout**：垂直布局，控件沿垂直方向从上到下排列。
3. **QGridLayout**：网格布局，控件按行列坐标（行号、列号）排列，支持跨行列合并。
4. **QFormLayout**：表单布局，专门用于创建"标签 - 输入框"形式的表单，标签与输入控件自动对齐。
5. **QStackedLayout**：栈式布局，一次只显示一个控件（类似选项卡），通过索引切换显示内容。

#### 3.2 背后的实现机制

Qt 布局管理的自动调整能力基于以下核心机制：

1. **尺寸提示（Size Hint）**：每个控件通过 `sizeHint()` 提供一个"建议尺寸"（如按钮的默认大小由文字长度决定），布局管理器以此作为初始分配依据。

2. **尺寸策略（Size Policy）**：控件的 `sizePolicy` 属性（`QSizePolicy`）定义其在水平/垂直方向的拉伸和收缩规则，包括：

   - 水平/垂直方向是否允许拉伸（`Expanding`/`Fixed` 等）。
   - 优先级（如 `Preferred` 表示优先使用 `sizeHint`，`Minimum` 表示不小于 `sizeHint`）。

3. **布局计算流程**：当窗口尺寸变化时，布局管理器触发重算：

   - 收集所有子控件的 `sizeHint` 和 `sizePolicy`。
   - 根据布局类型（水平/垂直/网格）和伸缩因子分配总空间。
   - 调整控件大小并设置位置（调用 `setGeometry()`）。
   - 递归处理嵌套布局。

4. **事件驱动机制**：窗口大小变化时会触发 `resizeEvent`，布局管理器监听此事件并重新计算布局，确保界面实时更新。

### 4. UIC（用户界面编译器）机制

Qt 框架提供了一套高效的用户界面开发机制，其中 `.ui` 文件、信号槽的可视化连接、布局管理以及 Widget 插件机制是构建现代化图形界面的核心组成部分。

在构建阶段使用 Qt 的 uic（User Interface Compiler）将 .ui 文件转成 C++ 头文件（通常是 `ui_xxx.h`）或对应语言的源文件，编译后直接使用生成的类以避免运行时解析开销。

典型流程：

1. 把 .ui 加入构建系统（qmake/CMake），构建工具调用 uic 生成 `ui_xxx.h`。
2. 在你的 QWidget/QMainWindow 子类中包含生成的头文件，并在构造函数里调用。
3. 编译项目，生成的代码成为可执行的一部分。

CMake 示例：

- 使用 AUTOUIC（推荐，Qt5/Qt6 支持）：
  - 在 CMakeLists.txt 中：
    - set(CMAKE_AUTOUIC ON)
    - target_sources(myapp PRIVATE forms/myform.ui)
  - 或使用老的方式（Qt5）：
    - qt5_wrap_ui(UIC_HEADERS forms/myform.ui)
    - add_executable(myapp ${UIC_HEADERS} ...)

**UIC 编译流程**： `.ui` 文件采用 XML 格式，用于描述用户界面中的控件层级、属性、布局等内容。在 Qt Creator 中，通过内置的图形化编辑器创建和编辑 `.ui` 文件，无需手写界面代码。项目构建过程中，Qt 会自动调用用户界面编译器 `uic`（User Interface Compiler），将 `.ui` 文件转换为对应的 C++ 头文件（通常命名为 `ui_xxx.h`）。该头文件中定义了一个 `Ui::Form` 类，其名称与 `.ui` 文件一致，包含所有控件的声明及 `setupUi()` 方法，用于创建并初始化界面元素。

最小 C++ 使用示例：

```cpp
// 使用示例（伪代码）
#include "ui_myform.h" // 由 uic 生成

class MyForm : public QWidget {
    Q_OBJECT
public:
    MyForm(QWidget *parent = nullptr) : QWidget(parent) {
        ui.setupUi(this); // 将生成的 UI 绑定到 this
        // 现在可以使用 ui.pushButton 等成员或 findChild
        connect(ui.pushButtonOK, &QPushButton::clicked, this, &MyForm::onOk);
    }
private:
    Ui::MyForm ui; // 由 uic 在 ui_myform.h 中定义
};
```

上述示例中，`MyForm` 通过 `Ui::Form` 类构建用户界面，并在构造函数中调用 `setupUi()` 完成界面的配置。通过这一机制，开发者可专注于业务逻辑，无需手动管理界面构造流程。

**Widget 插件机制**：对于更高级的界面需求，Qt 提供了 `widgetPlugin` 机制，用于扩展 Qt Designer 的控件库。通过编写插件，开发者可以将自定义控件集成到 Qt Designer 中，使其像标准控件一样可视化编辑和配置。

`widgetPlugin` 实质是一个动态链接库（Windows 下为 `.dll`，Linux 下为 `.so`），内含一个或多个自定义控件的实现。当 Qt Designer 启动时，它会自动加载插件，使开发者能够在设计时使用这些控件。例如，若创建了一个自定义图表控件并封装为插件，Qt Designer 便可将其加入控件面板，供开发者拖放使用。

该机制不仅提升了界面设计的灵活性，还使得 Qt Designer 成为一个可扩展的 GUI 编辑平台，适用于多样化、专业化的界面开发需求。

综上所述，Qt 通过 `.ui` 文件、信号槽可视化连接、强大的布局系统以及 Widget 插件机制，为用户界面的快速构建与定制提供了系统而高效的解决方案，极大提升了开发效率与用户体验的一致性。


#### 4.1 AUTOUIC：它到底做了什么？

- 核心功能（简要）

  - AUTOUIC 是 CMake 的一项自动化功能：当启用 set(CMAKE*AUTOUIC ON) 时，CMake 会在构建过程中自动调用 Qt 的 uic（User Interface Compiler）去处理列入目标的 .ui 文件，生成对应的 ui*\*.h 头文件并把它们纳入构建流程，免去手动运行 uic 的步骤。

- 触发与收集 .ui 的方式

  - CMake 会查找传递到 target（例如 add_executable/target_sources）中的 .ui 文件，或直接出现在 add_executable 的源列表里（如示例中的 forms/myform.ui）。
  - 只要 .ui 文件在目标的源列表或通过 target_sources 指定，AUTOUIC 就会处理它。

- 生成内容与放置位置

  - uic 生成的头文件通常命名为 ui\_<form>.h，内容在构建目录中生成（CMAKE_CURRENT_BINARY_DIR 下的某个子目录）。
  - CMake 会自动把构建目录加入编译器包含路径（so that #include "ui_myform.h" works），因此源代码可以直接包含或在某些配置下通过 AUTOUIC 自动注入，不必手动管理生成文件的位置。

- 依赖与增量构建

  - 当 .ui 修改后，CMake 会重新运行 uic 以生成新的 `ui_xxx.h`，保证源代码在下一次编译时使用最新头文件。这就是为什么修改 .ui 后需要重新构建但不需要手动运行 uic。

### 99. quiz

#### 1. 控件更新和重绘机制

**update() vs repaint()**： Qt 提供了两种不同的控件更新机制：

```cpp
class CustomWidget : public QWidget {
private:
    int value;

public:
    void setValue(int newValue) {
        if (value != newValue) {
            value = newValue;

            // update() - 延迟更新，在下次事件循环中重绘
            update();  // 推荐使用，性能更好

            // repaint() - 立即重绘，不等待事件循环
            // repaint();  // 只在需要立即更新时使用
        }
    }

protected:
    void paintEvent(QPaintEvent *event) override {
        QPainter painter(this);
        painter.drawText(rect(), Qt::AlignCenter, QString::number(value));
    }
};

// 使用场景示例
void demonstrateUpdateMethods() {
    CustomWidget *widget = new CustomWidget();

    // 批量更新时使用 update()
    for (int i = 0; i < 100; ++i) {
        widget->setValue(i);  // 每次调用 update()
    }
    // Qt 会合并这些更新请求，只进行一次重绘

    // 需要立即更新时使用 repaint()
    widget->setValue(200);
    widget->repaint();  // 立即重绘，不等待事件循环
}
```

### 100. appendix

#### 1. qss 选择器

```css
/* 类型选择器 - 影响所有 QPushButton */
QPushButton {
  background-color: #4caf50;
  border: none;
  color: white;
  padding: 8px 16px;
  border-radius: 4px;
}

/* ID选择器 - 影响特定objectName的控件 */
QPushButton#submitButton {
  background-color: #f44336;
}

/* 类选择器 - 影响继承关系 */
.QPushButton {
  font-weight: bold;
}

/* 状态选择器 - 控件状态 */
QPushButton:hover {
  background-color: #45a049;
}

QPushButton:pressed {
  background-color: #3d8b40;
}

QPushButton:disabled {
  background-color: #cccccc;
  color: #666666;
}
```

**属性选择器**：

```css
/* 属性选择器 */
QLineEdit[readOnly="true"] {
  background-color: #f0f0f0;
  color: #888888;
}

/* 复合选择器 */
QDialog QPushButton {
  min-width: 80px;
  min-height: 25px;
}
```

#### 2. qss 常用样式属性

```css
/* 背景和边框 */
QWidget {
  background-color: #ffffff;
  background-image: url(:/images/background.png);
  background-repeat: no-repeat;
  background-position: center;

  border: 2px solid #cccccc;
  border-radius: 8px;
  border-top-left-radius: 10px;
  border-bottom-right-radius: 0px;
}

/* 字体和文本 */
QLabel {
  font-family: "Arial", "Microsoft YaHei";
  font-size: 14px;
  font-weight: bold;
  font-style: italic;
  color: #333333;
  text-align: center;
}

/* 布局和间距 */
QPushButton {
  padding: 10px 20px;
  margin: 5px;
  min-width: 100px;
  max-width: 200px;
  min-height: 30px;
}
```

#### 3. qss 高级样式技巧

```css
/* QTableView 样式 */
QTableView {
  gridline-color: #d0d0d0;
  background-color: #ffffff;
  alternate-background-color: #f5f5f5;
}

QTableView::item {
  padding: 5px;
  border-bottom: 1px solid #e0e0e0;
}

QTableView::item:selected {
  background-color: #3daee9;
  color: white;
}

/* QScrollBar 样式 */
QScrollBar:vertical {
  background: #f0f0f0;
  width: 12px;
  border: none;
}

QScrollBar::handle:vertical {
  background: #c0c0c0;
  min-height: 20px;
  border-radius: 6px;
}

QScrollBar::handle:vertical:hover {
  background: #a0a0a0;
}
```

#### 4. qss 主题切换实现

```cpp
class ThemeManager {
public:
    enum Theme { Light, Dark };

    static void applyTheme(Theme theme) {
        QString styleSheet;

        if (theme == Light) {
            styleSheet = loadStyleSheet(":/styles/light.qss");
        } else {
            styleSheet = loadStyleSheet(":/styles/dark.qss");
        }

        qApp->setStyleSheet(styleSheet);
    }

private:
    static QString loadStyleSheet(const QString &path) {
        QFile file(path);
        if (file.open(QIODevice::ReadOnly)) {
            return file.readAll();
        }
        return QString();
    }
};
```

#### 5. dock widget用法

```cpp
class MainWindow : public QMainWindow {
public:
    MainWindow() {
        // 创建停靠窗口
        QDockWidget *dockWidget = new QDockWidget("工具面板", this);

        // 创建停靠窗口的内容
        QListWidget *listWidget = new QListWidget();
        listWidget->addItems({"工具1", "工具2", "工具3"});
        dockWidget->setWidget(listWidget);

        // 设置停靠区域
        dockWidget->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);

        // 添加到主窗口
        addDockWidget(Qt::LeftDockWidgetArea, dockWidget);

        // 设置停靠窗口特性
        dockWidget->setFeatures(QDockWidget::DockWidgetMovable |
                               QDockWidget::DockWidgetFloatable |
                               QDockWidget::DockWidgetClosable);
    }
};
```

#### 6. MDI (Multiple Document Interface)用法

```cpp
class MDIApplication : public QMainWindow {
private:
    QMdiArea *mdiArea;

public:
    MDIApplication() {
        // 创建MDI区域
        mdiArea = new QMdiArea();
        setCentralWidget(mdiArea);

        // 创建菜单
        createMenus();
    }

private slots:
    void newDocument() {
        // 创建新的子窗口
        QTextEdit *textEdit = new QTextEdit();
        QMdiSubWindow *subWindow = mdiArea->addSubWindow(textEdit);
        subWindow->setWindowTitle("新文档");
        subWindow->show();
    }

    void cascadeWindows() {
        mdiArea->cascadeSubWindows();
    }

    void tileWindows() {
        mdiArea->tileSubWindows();
    }

private:
    void createMenus() {
        QMenu *fileMenu = menuBar()->addMenu("文件");
        fileMenu->addAction("新建", this, &MDIApplication::newDocument);

        QMenu *windowMenu = menuBar()->addMenu("窗口");
        windowMenu->addAction("层叠", this, &MDIApplication::cascadeWindows);
        windowMenu->addAction("平铺", this, &MDIApplication::tileWindows);
    }
};
```
