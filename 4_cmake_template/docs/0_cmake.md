---
layout: post
title: CMake 那些事儿（一）：基本概念
categories: cpp
related_posts: True
tags: cpp cmake
toc:
  sidebar: right
---

## CMake 那些事儿（一）：基本概念

### 1. 基本概念

#### 1.1 什么是构建工具？

工程的构建需要有一个文件指定编译路径，怎么调用编译器，生成什么对象（库还是可执行文件）等等，这个文件叫构建文件。而能够解析构建文件，知道怎么调用编译器和连接器生成目标对象的就是构建工具，`make`就是一种构建工具。工程构建的输出或者说叫产出，就是目标对象，也叫`target`。目标对象可以是：

- 可执行文件
- 静态库（.a/.lib）
- 动态库（.so/.dll）
- 自定义脚本（如清理、测试等）

**常见构建工具与构建文件的对应关系**：

- Make ↔ Makefile
- MSBuild ↔ .vcxproj
- Ninja ↔ build.ninja

#### 1.2 CMake 是什么？

可构建文件的编写是非常麻烦的，尤其是对于大型项目来说，构建文件往往非常复杂，维护起来也很麻烦。特别在于不同模块之间的关系、编译器属性设置、跨平台等等。CMake 就是为了解决这个问题而诞生的。CMake 是一个**构建文件生成器**，它：

- 解析 CMakeLists.txt 脚本
- 生成对应平台的构建文件（Makefile、.vcxproj、build.ninja 等）
- 支持跨平台构建

**发展演化简述**：

1. **早期**：Make - Makefile（Make 是工具根据 Makefile 这个脚本文件（理解成配置文件也不是不行的）去编译工程，但是 Makefile 语法复杂，大型项目困难）
2. **CMake 出现**：通过 CMakeLists.txt 生成 Makefile
3. **Visual Studio**：GUI 操作生成 .vcxproj 文件，等同于 Makefile
4. **CMake 扩展**：支持生成 .vcxproj 等多种构建文件
5. **Ninja 优化**：Google 推出的高效构建工具，相当于 make 的上位版本，有利于并行，编译速度快

#### 1.3 CMake 工作流程

```
CMakeLists.txt → CMake → 构建文件 → 构建工具 → 目标文件
     ↑              ↓        ↓           ↓          ↓
   编写脚本      配置生成    Makefile    Make      可执行文件
                           .vcxproj   MSBuild    库文件等
                          build.ninja  Ninja
```

```bash
# 配置阶段：生成构建文件
cmake -S . -B build -G "Ninja" -DCMAKE_BUILD_TYPE=Release
# 构建阶段：使用生成的构建文件编译目标
cmake --build build -j
```

不同构建工具的构建命令不同，比如说`makefile`是用`make`，但其他则不是。因此cmake统一了接口，开发者只需要使用 CMake 的命令，CMake 会根据生成的构建文件调用对应的构建工具进行编译。

### 2. 目标生成

一个目标（target）就是构建产物的意思，可能是可执行文件，也可能是库文件，甚至是一个脚本。CMake 通过 `add_executable()`、`add_library()` 等命令来定义目标，并指定其源文件和属性。每个目标都可以有自己的编译选项、链接库和安装规则。

#### 2.1 定义目标

```cmake
## 可执行文件
add_executable(my_app main.cpp utils.cpp)

## 静态库
add_library(my_static_lib STATIC lib.cpp)

## 动态库
add_library(my_shared_lib SHARED lib.cpp)

## 接口库（仅头文件）
add_library(my_interface_lib INTERFACE)

## 对象库（不生成独立文件）
add_library(my_object_lib OBJECT lib.cpp)

## 自定义目标（脚本）
add_custom_target(custom_target
    COMMAND echo "Custom command"
    COMMENT "Running custom target"
)

## 测试目标
add_test(NAME test_name COMMAND test_executable)
```

#### 2.2 怎么理解接口库？

一句话，就是为了让其他目标继承接口库的配置，如引入目录和编译选项等等。

```cmake
# 定义接口库
{
    add_library(args INTERFACE)

    # 为接口库添加配置
    target_include_directories(args INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/include)
    target_compile_options(args INTERFACE -Wall -Wextra)
    target_compile_definitions(args INTERFACE ENABLE_DEBUG=1)
}

{
    # 其他目标通过链接接口库来继承其配置
    add_executable(my_app main.cpp)
    target_link_libraries(my_app PRIVATE args)
}
```

#### 2.3 怎么理解对象库？
对象库是一种特殊的库类型，它不会生成独立的库文件，而是将源文件编译成对象文件（.o/.obj），然后这些对象文件可以被其他目标链接使用。对象库通常用于代码重用和模块化设计，可以避免生成冗余的库文件。

对象库是一种“**只编译、不打包**”的目标：`add_library(xxx OBJECT ...)` 会把源文件编译成一组对象文件（`.o/.obj`），但**不会生成**静态库（`.a/.lib`）或动态库（`.so/.dll`）这种“可分发的库文件”。  
它的核心价值是：**让同一批源文件“编译一次，多处复用（在同一构建树内）”**，并把编译选项/包含目录/宏等用 target 属性集中管理。


```cmake
    # 定义对象库
    add_library(my_object_lib OBJECT lib.cpp)
    # 其他目标链接对象库
    add_executable(my_app main.cpp $<TARGET_OBJECTS:my_object_lib>)
```

对象库和静态库/动态库对比，好处在于：
- 避免生成冗余库文件：这个的好处见仁见智把，这其实准确来说是表现，但有时候表现也是目的，这个表现可以导致省去符号的导入导出问题。
- 省去导入导出符号的麻烦：因为对象库不生成独立的库文件，所以不涉及导入导出符号的问题，特别是在跨平台开发中，可以避免一些平台特有的符号管理问题。
- 更灵活的构建配置：对象库允许你为同一批源文件设置不同的编译选项和包含目录，适用于需要在不同目标中以不同方式使用同一代码的场景。

#### 2.4 怎么理解自定义目标？
自定义目标是 CMake 中的一种特殊目标类型，它不对应任何实际的可执行文件或库文件，而是用于执行特定的命令或脚本。自定义目标通常用于构建过程中需要执行一些额外的任务，如生成代码、运行测试、清理构建产物等。

```cmake
add_custom_target(custom_target
    COMMAND echo "Running custom target"
    COMMENT "This is a custom target that runs a command"
)
```

#### 2.5 怎么理解预定义目标？

CMake 自动生成的特殊目标，实际上就是默认生成的`add_custom_target`：

| 目标         | 用途                                                                          |
| ------------ | ----------------------------------------------------------------------------- |
| `all`        | 构建项目中的所有目标（默认目标）                                              |
| `install`    | 将构建生成的文件安装到指定目录                                                |
| `package`    | 创建项目的分发包（.tar.gz、.zip、.deb 等）                                    |
| `clean`      | 清理构建生成的文件                                                            |
| `zero_check` | 检查 CMakeLists.txt 是否有变化，并在变更时自动触发 CMake 重新生成构建系统文件 |

### 3. 路径和编译配置

CMake 允许为每个目标指定头文件搜索路径、链接库和编译选项等配置。这些配置可以通过 `target_include_directories()`、`target_link_libraries()` 和 `target_compile_options()` 等命令来设置。

因为这些配置项有可见性（visibility）的概念，所以需要指定是 `PUBLIC`、`PRIVATE` 还是 `INTERFACE`。

#### 3.1 包含目录和链接库

```cmake
    ## 指定头文件搜索路径
    target_include_directories(target
        PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include
        PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/public_include
        INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/interface_include
    )

    ## 链接库
    target_link_libraries(target
        PRIVATE private_lib
        PUBLIC public_lib
        INTERFACE interface_lib
    )

    ## 添加库搜索路径（不推荐）
    link_directories(/path/to/lib)
```

#### 3.2 可见性说明

可见性属性 `[PUBLIC|PRIVATE|INTERFACE]` 控制目标的属性（如头文件路径、链接库、编译选项）如何传播给依赖它的其他目标。

| 可见性      | 含义                           | 应用场景             |
| ----------- | ------------------------------ | -------------------- |
| `PRIVATE`   | 仅目标自身使用                 | 内部实现细节         |
| `PUBLIC`    | 目标自身和依赖它的目标都使用   | 公共接口             |
| `INTERFACE` | 仅依赖它的目标使用，自身不使用 | 纯头文件库、接口定义 |

**示例**：

```cmake
    # 创建一个库
    add_library(my_lib src.cpp)

    # 为库设置头文件路径（不同可见性）
    target_include_directories(my_lib
        PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/private_include    # 只有 my_lib 能用
        PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/public_include      # my_lib 和依赖它的目标都能用
        INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/interface_include # 只有依赖 my_lib 的目标能用
    )

    # 创建可执行文件并链接库
    add_executable(my_executable main.cpp)
    target_link_libraries(my_executable PRIVATE my_lib)
```

**结果分析**：

- `my_lib` 可以使用：`private_include/` 和 `public_include/` 中的头文件
- `my_executable` 可以使用：`public_include/` 和 `interface_include/` 中的头文件
- `my_executable` **不能**使用：`private_include/` 中的头文件

#### 3.3 编译选项设置

```cmake
# 推荐方#式
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_BUILD_TYPE Release)

## 目标特定的编译选项
target_compile_options(target PRIVATE -Wall -Wextra)
target_compile_definitions(target PRIVATE DEBUG=1)

## 全局编译选项（不推荐）

add_definitions(-DDEBUG)
add_compile_options(-Wall)

> **不推荐原因**：
> 这些命令会将编译选项或宏定义应用到整个项目的所有目标，容易造成全局污染，影响第三方库或不相关模块的编译行为。
> 推荐使用 `target_compile_definitions()` 和 `target_compile_options()` 只针对特定目标设置选项，保证构建过程更可控、更模块化。
```

- **为什么有时候看到用 `add_definitions()` 添加的内容不像编译器选项？**  
  这是因为 `add_definitions()` 主要用于添加预处理器宏（如 `-DDEBUG`），而不是常规的编译器选项。它传递的参数会作为宏定义传递给预处理阶段，而不是直接影响编译器的行为。如果需要设置编译器选项，推荐使用 `target_compile_options()` 或 `target_compile_definitions()`，这样可以更精确地控制目标的编译参数和宏定义。

### 4. 项目组织

有时候一个项目会比较大，或者说有多个模块，这个时候就需要对项目进行组织管理了。这个时候项目或者说工程，工程内部有多个模块（或者说生成目标），每个模块之间是独立生成，但上下层之间相互依赖，希望能够通过一个统一的入口去管理和组织。一般就是通过子目录的形式。

`add_subdirectory()` 用于将指定的子目录纳入当前 CMake 项目的构建流程。这样每个子目录都可以拥有自己的 `CMakeLists.txt`，实现模块化管理和独立配置。

**常见使用场景：**

- 多模块项目：将不同功能模块拆分到独立目录，分别管理源文件和依赖。
- 集成第三方库：将外部库源码作为子目录引入，统一构建。
- 测试或工具模块：将测试代码或构建工具单独组织，便于维护。

**示例：**

```cmake
    # 主 CMakeLists.txt
    cmake_minimum_required(VERSION 3.15)
    project(MyProject)

    # 添加各模块子目录
    add_subdirectory(src)
    add_subdirectory(tests)
    add_subdirectory(third_party)

    # src/CMakeLists.txt
    add_library(mylib source1.cpp source2.cpp)
    target_include_directories(mylib PUBLIC ../include)
```

每个子目录的 `CMakeLists.txt` 可以独立定义目标、依赖和编译选项，主项目统一管理整体构建流程，提升可维护性和扩展性。

### 5. 其他

#### 5.1 模块化脚本

当整个项目比较大，或者说有一些通用的脚本逻辑需要复用，这个时候就可以将这些脚本逻辑写到单独的`.cmake`文件中，然后通过`include()`命令引入使用。

`.cmake` 文件是 CMake 的脚本模块，通常用于封装常用的函数、宏或配置，便于在多个 CMakeLists.txt 中复用。

**如何复用脚本逻辑？**  
将通用的 CMake 逻辑（如函数、宏定义）写入 `.cmake` 文件，然后通过 `include()` 命令在需要的地方引入。

```cmake
    # 引入自定义模块
    {
        include(cmake/MyModule.cmake)
    }

    # 自定义模块内容（cmake/MyModule.cmake）：
    {   
        function(add_my_library name)
        add_library(${name} ${ARGN})
        target_compile_features(${name} PUBLIC cxx_std_17)
        endfunction()
    }
```

这样可以在主 CMakeLists.txt 或其他模块中直接调用 `add_my_library()`，实现脚本逻辑的模块化和复用，提高项目的可维护性和扩展性。

#### 5.2 项目测试

单元测试是软件开发过程中非常重要的一环，可以帮助我们验证代码的正确性和稳定性。工程一旦变大，测试的重点就不只是“写出测试”，还包括：

- 如何把测试纳入构建系统
- 如何批量运行、过滤、并行运行测试
- 如何给测试分组、设置超时、生成报告
- 如何让 IDE/CI 统一识别测试结果

这时就需要区分 **测试框架** 和 **测试管理工具**。

- `GoogleTest / Catch2 / doctest` 等：属于**下游测试框架**，负责提供 `TEST()`、断言、fixture、参数化测试等能力，也就是“**怎么写测试**”。
- `CTest`：属于 **CMake/CTest 体系中的测试管理工具**，负责统一登记、发现、调度、过滤、并行执行和汇总测试，也就是“**怎么管测试、怎么跑测试**”。

可以把它们理解成一种上下游关系：

> `CTest` 是上游的测试管理器；下游可以对接任何能通过命令行启动并返回退出码的测试程序，而不局限于某一个单元测试框架。

因此，`CTest` 并不是 `GoogleTest` 的替代品，`GoogleTest` 也不是 `CTest` 的上位版本；两者解决的问题不同，但经常配合使用。

实际工程里，CMake 的测试支持主要体现在下面几层：

1. **构建层**：先通过 `add_executable()` 之类的命令生成测试程序。
2. **注册层**：再通过 `add_test()` 或 `gtest_discover_tests()` 把测试程序（或具体测试用例）登记给 `CTest`。
3. **调度层**：最后通过 `ctest` 命令统一运行、过滤、并发执行并汇总结果。
4. **工具层**：IDE/CI 往往优先读取 `CTest` 注册结果；若 IDE 也支持某个测试框架适配器，则还能展示更细粒度的框架级测试信息。比如VS默认支持Gtest，在VS的`Test Explorer`窗口就可以查看单测用例。

##### 5.2.1 CMakeLists.txt 中关于`ctest`的相关语法

先强调一个容易混淆的点：

- `ctest` **不负责编译测试代码**，它只负责运行已经注册过的测试。
- `add_test()` **不会生成测试程序**，它只是把某个命令注册为一个测试项。
- 因此，大多数情况下仍然需要先写 `add_executable(test_xxx ...)`，再用 `add_test()` 把它交给 `CTest` 管理。

最基本的工作流如下：

```cmake
    ## 启用测试支持，必须在add_test前调用。
    enable_testing()

    ## 添加测试可执行文件
    add_executable(test_main test_main.cpp)

    ## 添加测试
    ## add_test(NAME <name> COMMAND <exe> [args...])
    add_test(NAME unit_tests COMMAND test_main)
    add_test(NAME integration_tests COMMAND test_main --integration)

    ## 设置测试属性
    ## set_tests_properties(<TEST_TARGETs> PROPERTIES ...)
    set_tests_properties(unit_tests PROPERTIES
        PASS_REGULAR_EXPRESSION "All tests passed" # 如果测试输出（stdout/stderr）包含此正则，则判定为通过（通常用于没有返回码判断的脚本）。
        TIMEOUT 30 # 测试超时时间（秒）。达到后 ctest 会终止测试并判为失败。
        LABELS rich # 给测试打标签（分号分隔），方便用 ctest -L / --label-regex 过滤执行。
        RUN_SERIAL ON # ON 表示该测试必须串行运行（不能与并行测试同时执行）。
        ...
    )
```

上面的含义是：

- `enable_testing()`：启用 CTest 支持，使当前构建树可以生成测试元数据。
- `add_executable(test_main ...)`：生成测试程序。
- `add_test(NAME ... COMMAND ...)`：向 `CTest` 注册一个测试项，本质上就是“运行某条命令并根据退出码判断成功或失败”。
- `set_tests_properties(...)`：给测试项增加超时、标签、串行执行等管理属性。

注意这里 `CTest` 并不关心 `test_main` 是用什么写的。它可以是：

- 基于 `GoogleTest` 的测试程序
- 基于 `Catch2` 的测试程序
- 自己手写断言的普通可执行文件
- Python / Shell / Lua 等脚本

只要这条命令能被执行，并能通过退出码或输出规则表达“通过/失败”，就可以纳入 `CTest` 管理。

配置完成后，可以通过命令行用 `ctest` 统一调度这些测试。例如：

```bash
    # 构建#并运行测试
    cmake --build build
    cd build
    ctest                    # 运行所有测试
    ctest -N                 # 只列出已注册测试，不执行
    ctest -V                 # 详细输出
    ctest -R unit_tests      # 运行特定测试
    ctest -L rich            # 运行带某个 label 的测试
    ctest -j4                # 并行运行测试
    ctest --output-on-failure # 仅在失败时打印详细输出
```

可以看到，`ctest` 的价值不在于“写测试”，而在于“管理测试集”。它特别适合：

- 本地开发时按名称或标签快速筛选测试
- 在 CI 中统一执行各类测试程序
- 把不同框架、不同语言写的测试收拢到同一个入口下

##### 5.2.2 与 GoogleTest 集成（推荐工作流）

`GoogleTest` 是 C++ 里最常见的单元测试框架之一。它负责提供：

- `TEST()` / `TEST_F()` / `TEST_P()` 等测试组织方式
- `EXPECT_*` / `ASSERT_*` 等断言
- fixture、参数化测试、typed tests 等框架能力

而在 CMake 项目中，最常见的组合方式是：

1. 用 `GoogleTest` 写测试代码。
2. 生成测试可执行文件。
3. 再把这个可执行文件注册给 `CTest`。

有两种常见注册方式。

**方式一：把整个测试程序注册成一个 `CTest` 测试项**

```cmake
enable_testing()

add_executable(sample_test tests/sample_test.cpp)
target_link_libraries(sample_test PRIVATE GTest::gtest GTest::gtest_main)

add_test(NAME sample_test COMMAND sample_test)
```

这种方式最简单，但对 `CTest` 而言，`sample_test` 只是**一个**测试项；程序内部有多少个 `TEST(...)` case，`CTest` 默认并不知道。

**方式二：使用 `gtest_discover_tests()` 自动发现每个 GoogleTest 用例**

```cmake
# 获取 GoogleTest（方式一：FetchContent，推荐用于模板/CI）
include(FetchContent)
FetchContent_Declare(
  googletest
  GIT_REPOSITORY https://github.com/google/googletest.git
  GIT_TAG v1.14.0
  GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(googletest)

# 或者（方式二）：系统已安装时
# find_package(GTest REQUIRED)

# 定义测试可执行文件
add_executable(sample_test tests/sample_test.cpp)

# 关联 GoogleTest 与依赖
target_link_libraries(sample_test PRIVATE
  GTest::gtest
  GTest::gtest_main
)

# 启用测试与自动发现
enable_testing() # 要在add_test前执行
include(GoogleTest)
gtest_discover_tests(sample_test
  WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
  DISCOVERY_MODE PRE_TEST
)
```

这时的语义不是“扫描源码里有没有 `TEST()` 宏”，而是：

- 先构建出 `sample_test` 可执行文件
- 再利用 `GoogleTest` 自身提供的测试列表能力，获取其中有哪些测试用例
- 最后把这些测试用例逐个注册给 `CTest`

这样做的好处是：

- `ctest -N` 能看到更细粒度的测试项
- `ctest -R` 可以更精准地筛选某个 `GoogleTest` case
- IDE/CI 往往也更容易展示每个 case 的独立结果

因此可以这样理解两者关系：

- `GoogleTest` 决定“测试代码怎么写、断言怎么做”
- `CTest` 决定“这些测试如何被统一登记、调度和执行”
- `gtest_discover_tests()` 是连接两者的桥梁之一

如果只运行 `./sample_test`，那是在**直接使用 GoogleTest**；如果运行 `ctest`，那是在**让 CTest 统一调度 GoogleTest 生成的测试程序**。

一句话总结：

> `GoogleTest` 负责写测试，`CTest` 负责管测试；`CTest` 能管理 `GoogleTest`，也能管理其他测试框架甚至普通脚本。

### 6. 安装和打包

#### 6.1 安装配置

CMake 里的 `install(...)` 语句，本质上是在**描述“项目安装后应该长什么样”**。它不是立即执行安装，而是在配置阶段为构建系统写下安装规则：

- 哪些可执行文件要被安装
- 哪些库文件要被安装
- 头文件、配置文件、资源文件应该放到哪里
- 导出哪些 CMake target，方便别的项目 `find_package()` 或 `target_link_libraries()` 使用

换句话说，平时在 CMake 脚本里看到很多 `install(...)`，并不是“多余步骤”，而是在回答这样一个问题：

> 当这个项目准备分发给别人使用时，应该把哪些产物拷贝到目标机器的哪些目录下？

因此，`install()` 解决的是“**安装布局**”问题，而不是“怎么编译”问题。编译阶段先产生产物；安装阶段再把这些产物整理成一个适合用户消费的目录结构。以下是对常用 `install` 指令的总结：

```cmake
## 安装可执行文件
install(TARGETS myapp
    RUNTIME DESTINATION bin
)

## 安装库文件
install(TARGETS mylib
    EXPORT mylibTargets                   # 为导出生成 targets 文件
    LIBRARY DESTINATION lib               # 指定生成目标的动态库移动到${CMAKE_INSTALL_PREFIX}/lib下，默认{$CMAKE_INSTALL_PREFIX}就是当前路径
    ARCHIVE DESTINATION lib               # 同上，不过是静态库
    RUNTIME DESTINATION bin               # 同上，不过是可执行文件
)

# 因为不同平台下生成目标得到的产物不同：
# Linux SHARED → one .so → 安装到 LIBRARY。
# Windows SHARED → .dll (RUNTIME) + .lib(import, ARCHIVE)。
# 因此即使明确当前是linux平台，且mylib是动态库，但考虑到跨平台需要，也会把ARCHIVE, RUNTIME等写上。

## 安装头文件
install(DIRECTORY include/
    DESTINATION include
    FILES_MATCHING PATTERN "*.h"
)

## 安装配置文件
install(FILES config.conf
    DESTINATION etc
)

## 设置安装前缀
set(CMAKE_INSTALL_PREFIX "/usr/local" CACHE PATH "Install prefix")
```

这些规则写好后，真正执行安装时通常有两种方式：

```bash
# 方式一：使用 CMake 统一接口
cmake --install build

# 指定安装前缀
cmake --install build --prefix /opt/myapp
```

或者使用构建系统生成的 `install` 目标，例如：

```bash
cmake --build build --target install
```

这时 `install()` 的价值就体现出来了：它让“构建产物”变成“可交付产物”。例如：

- 开发者机器里生成的 `myapp`、`libmylib.a`、`libmylib.so`
- 安装后会被整理到 `bin/`、`lib/`、`include/`、`share/` 等目录

这也是为什么很多库项目即使只是一个 C++ 库，也会认真写 `install(TARGETS ...)`、`install(DIRECTORY ...)`、`install(FILES ...)`：因为只有这样，别人才方便把它“装进系统”或“打包出去”。

再看上面的例子：

- `install(TARGETS myapp ...)`：安装可执行文件
- `install(TARGETS mylib ...)`：安装库，并可配合 `EXPORT` 导出 target
- `install(DIRECTORY include/ ...)`：安装公开头文件
- `install(FILES config.conf ...)`：安装配置文件
- `CMAKE_INSTALL_PREFIX`：控制安装根目录，默认常见值是 `/usr/local` 或用户指定路径

其中关于 `LIBRARY / ARCHIVE / RUNTIME`，本质上是在适配不同平台和不同产物类型：

- `RUNTIME`：可执行文件，或 Windows 下的 `.dll`
- `LIBRARY`：Unix/Linux 下的共享库，如 `.so`
- `ARCHIVE`：静态库，如 `.a/.lib`，以及 Windows 下导入库 `.lib`

所以很多 CMake 脚本虽然明知当前平台是 Linux，也仍然把 `RUNTIME`、`LIBRARY`、`ARCHIVE` 都写上，是为了让安装规则更完整、更跨平台。

#### 6.2 CPack 打包

如果说 `install()` 解决的是“安装到哪里”，那么 `CPack` 解决的就是“**把这些安装结果做成什么样的分发包**”。

这也是 `install` 和 `package` 经常一起出现的原因：

- `install()` 定义安装规则
- `CPack` 往往基于这些安装规则，把安装树收集起来，再生成可分发包

所以从工程角度看，比较自然的链路是：

> `add_executable()/add_library()` 生成产物 → `install()` 描述安装布局 → `CPack` 依据安装布局生成分发包

对于一个 C++ 程序，如果要对外分发，常见做法通常有两类：

1. **安装程序（installer/package）**
    - Windows：`NSIS`、`WIX`、`.msi`、安装向导式 `.exe`
    - Linux：`DEB`、`RPM`
    - macOS：`.pkg`、有时也会用 `.dmg`
2. **解压即用的压缩包（archive）**
    - `ZIP`
    - `TGZ` / `tar.gz`

这两类分发方式的区别，核心不在“里面是不是同一套文件”，而在于**是否要做系统级安装动作**。

**安装程序**通常具备这些特征：

- 有安装向导或系统包管理入口
- 可以选择安装目录
- 可以创建开始菜单、桌面快捷方式、注册表项
- 可以处理权限、依赖、卸载信息、版本升级
- 更适合“正式产品交付”或“需要集成进系统”的软件

**压缩包 / 解压方式**通常具备这些特征：

- 用户解压后即可运行或自行拷贝到目标目录
- 一般不修改系统设置
- 通常没有标准卸载流程，删除目录即可
- 更适合绿色软件、便携工具、内部工具、SDK、命令行程序

所以什么时候用哪个，可以这样理解：

- **面向普通最终用户的软件**：优先提供安装程序，体验更完整
- **面向开发者的 SDK / 库 / 命令行工具**：通常同时提供压缩包，简单直接
- **需要注册系统服务、写 PATH、写注册表、做卸载/升级管理**：更适合安装程序
- **追求便携、免安装、拷贝即用**：更适合压缩包

很多成熟项目实际上会**两种都提供**：

- 一个 `.deb/.rpm/.msi/.exe` 供普通用户安装
- 一个 `.zip/.tar.gz` 供高级用户、CI、便携部署或手工分发

`CPack` 的价值就在这里：它允许你基于同一套 CMake 工程，生成多种不同风格的分发包。它支持多种打包格式，如 `ZIP`、`TGZ`、`DEB`、`RPM`、`NSIS` 等，适用于不同操作系统和发行方式。

```cmake
# CPack #配置
set(CPACK_PACKAGE_NAME "MyProject")
set(CPACK_PACKAGE_VERSION "1.0.0")
set(CPACK_PACKAGE_DESCRIPTION "My awesome project")
set(CPACK_PACKAGE_CONTACT "author@example.com")

## 包格式
set(CPACK_GENERATOR "TGZ;ZIP")
if(WIN32)
    set(CPACK_GENERATOR "NSIS;ZIP")
elseif(UNIX)
    set(CPACK_GENERATOR "DEB;RPM;TGZ")
endif()

include(CPack)
```

常见理解误区是：`cpack` 会不会直接把源码打包？通常不是这里讨论的重点。对日常 C++ 项目分发来说，`CPack` 更常见的用途是：**把已经构建好的、并且通过 `install()` 描述清楚布局的产物打成包**。所以通常流程是：

```bash
# 生成#安装包
cmake --build build
cd build
cpack
```

在这个流程里：

- `cmake --build build`：先把程序/库真正编译出来
- `cpack`：再根据 `CPack` 配置和安装规则生成分发包

如果你只想验证安装布局，也可以先执行：

```bash
cmake --install build --prefix ./stage
```

这样会把最终安装结果先落到一个临时目录 `stage/`，你可以直观看到用户最终会拿到什么目录结构。这个思路在调试安装规则、制作 SDK 包、检查发布内容时非常常见。

一句话总结本节：

> `install()` 负责定义“装到哪里、给谁用”；`CPack` 负责定义“怎么把这些安装结果做成安装包或压缩包去分发”。

### 7. graphviz

```cmake

cmake -S . -B build --graphviz=build/targets.dot
dot -Tpng build/targets.dot -o build/targets.png
```

该命令会在配置阶段生成一个 Graphviz (.dot) 文件，描述项目中各个 CMake 目标（targets）及其依赖关系。生成的 dot 文件可以用 Graphviz 工具渲染成图片，方便可视化查看目标之间的依赖关系。

- foo.dot：整个项目的目标依赖图（全局视图）。
- foo.dot.<target>：以某个目标为中心，显示该目标依赖的其它目标（target 的出边/上游）。
- foo.dot.<target>.dependers：显示依赖该目标的其它目标（即谁依赖它，反向/下游视图）。

.dot 是纯文本格式，可以用 Graphviz 工具（如 dot、neato、sfdp 等）渲染成各种图片格式（png、svg 等）。


### 98. quiz

#### Q1: CMake 是否大小写敏感？

CMake 命令不区分大小写，但变量名和函数名区分大小写。

#### Q2: 函数和宏的区别？

- **函数**: 有独立作用域，参数通过变量传递，可以有返回值
- **宏**: 文本替换，无独立作用域，参数直接替换

#### Q3: 如何处理变量作用域？

- 根目录变量：全局可见
- 子目录变量：仅在当前及子目录可见
- 函数内变量：仅在函数内可见，使用 `PARENT_SCOPE` 传递到上级

---

### 99. appendix

#### 1. 常用CMake变量-cheat-sheet

- **源文件和目录相关**

| 变量                          | 说明                                              |
| ----------------------------- | ------------------------------------------------- |
| `${CMAKE_CURRENT_SOURCE_DIR}` | 当前处理的 CMakeLists.txt 文件所在的源文件目录    |
| `${CMAKE_CURRENT_BINARY_DIR}` | 当前 CMakeLists.txt 文件对应的构建目录            |
| `${CMAKE_SOURCE_DIR}`         | 整个项目最顶层的源文件目录                        |
| `${CMAKE_BINARY_DIR}`         | 整个项目的构建根目录                              |
| `${PROJECT_SOURCE_DIR}`       | 最近的定义 `project()` 的 CMakeLists.txt 所在目录 |
| `${PROJECT_BINARY_DIR}`       | 当前项目的构建目录                                |

- **查找路径相关**

| 变量                      | 说明                                      |
| ------------------------- | ----------------------------------------- |
| `${CMAKE_PREFIX_PATH}`    | 告诉 CMake 去哪里查找外部项目、库或工具链 |
| `${CMAKE_LIBRARY_PATH}`   | 指定 CMake 查找库文件的路径               |
| `${CMAKE_FIND_ROOT_PATH}` | 跨平台交叉编译时的搜索根路径              |

- **编译选项相关**

| 变量                  | 说明                                                 |
| --------------------- | ---------------------------------------------------- |
| `${CMAKE_C_FLAGS}`    | C 语言编译器的编译选项                               |
| `${CMAKE_CXX_FLAGS}`  | C++ 语言编译器的编译选项                             |
| `${CMAKE_BUILD_TYPE}` | 构建类型：Debug、Release、RelWithDebInfo、MinSizeRel |

- **目标属性相关**

| 变量                      | 说明                     |
| ------------------------- | ------------------------ |
| `${PROJECT_NAME}`         | 当前项目的名称           |
| `${CMAKE_INSTALL_PREFIX}` | 用于指定项目安装的根目录 |

p.s.: 当执行 `make install` 命令时，生成的可执行文件、库文件、头文件等会按照设定的安装规则安装到这个指定的目录及其子目录下，例如 `set(CMAKE_INSTALL_PREFIX /usr/local)` ，那么最终的安装产物就会放置到 `/usr/local` 对应的合适位置（可执行文件到 `bin` 目录、库文件到 `lib` 目录等）



#### 2. CMake 脚本语法

##### 2.1 变量操作

```cmake
# 设置变#量
set(VAR_NAME "value")
set(VAR_NAME ${OTHER_VAR})
set(VAR_NAME "value1;value2;value3")  # 列表

## 环境变量
set(ENV{VAR_NAME} "value")

## 缓存变量
set(VAR_NAME "value" CACHE STRING "Description")

## 使用变量
message(STATUS "Value: ${VAR_NAME}")
```

##### 2.2 条件控制

```cmake
# 条件语#句
if(CONDITION)
    # 条件为真时执行
elseif(OTHER_CONDITION)
    # 其他条件
else()
    # 默认情况
endif()

## 常用条件
if(WIN32)          # Windows 平台
if(UNIX)           # Unix 平台
if(DEFINED VAR)    # 变量已定义
if(EXISTS path)    # 路径存在
if(VAR STREQUAL "value")  # 字符串相等
```

##### 2.3 循环控制

```cmake
# foreac#h 循环
set(SOURCES main.cpp utils.cpp)
foreach(source IN LISTS SOURCES)
    message(STATUS "Source: ${source}")
endforeach()

## 范围循环
foreach(i RANGE 1 10)
    message(STATUS "Number: ${i}")
endforeach()

## while 循环
set(i 0)
while(i LESS 5)
    message(STATUS "i = ${i}")
    math(EXPR i "${i} + 1")
endwhile()
```

##### 2.4 函数和宏

```cmake
# 函数定#义
function(my_function arg1 arg2)
    message(STATUS "arg1: ${arg1}, arg2: ${arg2}")
    # 函数有独立作用域
    set(result "function result" PARENT_SCOPE)
endfunction()

## 宏定义
macro(my_macro arg1 arg2)
    message(STATUS "arg1: ${arg1}, arg2: ${arg2}")
    # 宏是文本替换，无独立作用域
    set(result "macro result")
endmacro()

## 调用
my_function("hello" "world")
my_macro("hello" "world")
```

##### 2.5 文件操作

```cmake
# 文件搜#索
file(GLOB SOURCES "src/*.cpp")
file(GLOB_RECURSE ALL_SOURCES "src/*.cpp" "include/*.h")

## 文件操作
file(READ "input.txt" content)
file(WRITE "output.txt" "content")
file(COPY "source/" DESTINATION "dest/")

## 路径操作
get_filename_component(filename "/path/to/file.txt" NAME)
get_filename_component(dir "/path/to/file.txt" DIRECTORY)
```

##### 2.6 其他

下面是一些常用的“打印 / 调试 / 输出”相关的 CMake 语法与技巧，方便在编写 CMakeLists.txt 或模块时快速查看变量与运行信息。

1. message() —— 通用打印命令

```cmake
# 打印不同级别的信息
message(STATUS "配置状态：${CMAKE_BUILD_TYPE}")
message(WARNING "这是一条警告")
message(SEND_ERROR "这是一个错误（不会中断配置，仅标记错误）")
# 致命错误会终止配置过程
# message(FATAL_ERROR "致命错误，停止配置")
```

2. 打印变量或列表内容（常用调试片段）

```cmake
# 打印单个变量
set(MY_VAR "hello")
message(STATUS "MY_VAR = ${MY_VAR}")

# 打印所有缓存变量或所有普通变量
get_cmake_property(_variableNames VARIABLES)
foreach(_name IN LISTS _variableNames)
  message(VERBOSE "${_name}=${${_name}}")
endforeach()
```

3. 执行外部命令并获取输出

```cmake
# 同步执行外部命令并捕获输出
execute_process(COMMAND uname -a
                OUTPUT_VARIABLE UNAME_OUT
                OUTPUT_STRIP_TRAILING_WHITESPACE)
message(STATUS "uname: ${UNAME_OUT}")
```

#### 3. 构建目录结构说明

| 文件/目录               | 说明                                       |
| ----------------------- | ------------------------------------------ |
| `Makefile`              | 主构建入口，调用此文件触发整个构建流程     |
| `CMakeCache.txt`        | 缓存文件，记录变量值和配置选项             |
| `CMakeFiles/`           | 内部使用的中间文件，如依赖信息、目标描述等 |
| `cmake_install.cmake`   | 安装脚本，用于 `make install`              |
| `<target>.dir/`         | 每个目标的中间文件（编译依赖、flags 等）   |
| `compile_commands.json` | 编译命令数据库，用于 IDE 和工具支持        |

#### 4. 参考资源

- [CMake 官方文档](https://cmake.org/documentation/)
- [Modern CMake 最佳实践](https://cliutils.gitlab.io/modern-cmake/)
- [CMake Examples](https://github.com/ttroy50/cmake-examples)
