---
layout: post
title: CMake 那些事儿（四）：构建提速技巧全解
categories: cpp
related_posts: True
tags: cpp cmake 性能优化 构建
toc:
  sidebar: right
---

## CMake 那些事儿（四）：构建提速技巧全解

在现代 C++ 工程中，所谓“编译慢”，往往不是单一问题，而是多个环节叠加的结果：CMake 配置生成慢、头文件展开过多、单个翻译单元过重、链接耗时高、增量构建命中率差，甚至构建系统本身没有把机器资源用满。

因此，优化构建速度不能靠“听说某个选项很快”去碰运气，而应该遵循一条清晰路线：

1. **先测量，再判断瓶颈在哪里**；
2. **区分全量构建和增量构建**；
3. **针对瓶颈选工具，而不是一次性把所有优化全开**；
4. **在开发态与发布态使用不同策略**。

本文会围绕这条路线，系统说明在 CMake 工程里，编译慢应该如何分析，以及常见问题该如何解决。

### 1. 先搞清楚：到底是哪里慢

很多时候，“编译慢”这个说法过于笼统。一个典型的 C++/CMake 构建流程通常包含以下几个阶段：

- **CMake 配置/生成阶段**：扫描 `CMakeLists.txt`、生成 Ninja/Makefile/IDE 工程。
- **预处理阶段**：展开宏、递归处理 `#include`。
- **编译阶段**：语法分析、模板实例化、优化、生成目标文件。
- **链接阶段**：符号解析、重定位、产出可执行文件或库。
- **后处理阶段**：复制资源、运行代码生成器、执行自定义命令等。

真正的第一步不是“开始优化”，而是明确下面这几个问题：

- 慢的是 **配置**，还是 **构建**？
- 慢的是 **首次全量构建**，还是 **改一行代码后的增量构建**？
- 慢的是 **大量小文件**，还是 **少量特别重的翻译单元**？
- 慢的是 **编译**，还是 **链接**？

这几个问题不分清，后面的优化基本都会跑偏。

#### 1.1 全量构建与增量构建要分开看

两类时间应该分别统计：

- **全量构建时间**：删除构建目录后，从零开始构建。
- **增量构建时间**：只修改一个常见 `.cpp` 或公共头文件后重新构建。

因为很多优化手段对两者的收益并不相同：

- `ccache` / `sccache` 对增量构建和重复构建帮助非常大；
- PCH 对全量和增量通常都有收益；
- Unity Build 对全量构建收益明显，但可能让增量构建变差；
- LTO 往往会让链接更慢，更适合发布构建而不是日常开发。

#### 1.2 先建立基线数据

在开始调优前，建议至少记录 3 组数据：

```bash
# 1) 配置时间
time cmake -S . -B build -G Ninja

# 2) 全量构建时间
time cmake --build build --parallel

# 3) 增量构建时间
touch src/foo.cpp
time cmake --build build --parallel
```

如果团队里多人都在抱怨“构建慢”，建议把这 3 个指标固定下来，后续每次优化都用同一套方法复测，否则很难判断到底有没有真正改善。

### 2. 如何分析：定位慢点的实用方法

优化构建速度最怕“凭感觉”。下面这些方法基本可以覆盖大多数 CMake 工程。

#### 2.1 先看 CMake 配置/生成阶段是否有问题

如果你每次执行 `cmake -S . -B build` 都很慢，问题通常不在 C++ 编译器，而在 CMake 脚本本身，例如：

- `file(GLOB_RECURSE ...)` 扫描范围过大；
- `execute_process()` 频繁调用外部命令；
- `find_package()` 链路太长；
- 配置阶段做了大量代码生成或文件遍历。

可以直接对 CMake 配置阶段做 profiling：

```bash
cmake -S . -B build -G Ninja \
  --profiling-format=google-trace \
  --profiling-output=cmake-profile.json
```

生成的 `cmake-profile.json` 可以用 Chrome Trace 或 Perfetto 打开，查看到底是哪个脚本、哪个命令最耗时。

#### 2.2 用 Ninja 看总体构建行为

如果构建系统已经使用 Ninja，可以先拿到整体视角：

```bash
cmake -S . -B build -G Ninja
cmake --build build --parallel --verbose > build.log 2>&1

# 查看 Ninja 统计信息
ninja -C build -d stats
```

这里重点看：

- 并行度是否足够；
- 是否存在大量串行步骤；
- 是否有异常频繁的重新扫描或重新执行；
- 单次构建里最耗时的目标是否集中在少数几个 target。

#### 2.3 找出最重的翻译单元

在 C++ 项目里，编译慢最常见的根因依然是：**某些 `.cpp` 文件吃掉了绝大部分时间**。这通常是因为它们：

- 包含了过多头文件；
- 引入了重量级模板库；
- 做了复杂的模板实例化；
- 打开了高优化等级。

对 Clang 来说，`-ftime-trace` 是非常有效的分析手段：

```bash
cmake -S . -B build -G Ninja \
  -DCMAKE_C_COMPILER=clang \
  -DCMAKE_CXX_COMPILER=clang++ \
  -DCMAKE_CXX_FLAGS="-ftime-trace"

cmake --build build --parallel
```

构建完成后，每个重编译的源文件旁边都会生成一个 `*.json` 时间追踪文件。配合 `ClangBuildAnalyzer` 可以快速汇总：

```bash
ClangBuildAnalyzer --all build capture_file
ClangBuildAnalyzer --analyze capture_file
```

当你发现某个翻译单元特别慢时，不要急着上 PCH 或 Unity Build，先看看它到底包含了什么、实例化了什么模板，这往往才是问题根源。

#### 2.4 查头文件依赖是否失控

如果一个小改动导致几十上百个 `.cpp` 被重新编译，通常说明头文件依赖扩散太严重。常见症状包括：

- 一个基础头文件被“全项目包含”；
- 头文件里直接包含大而重的第三方库；
- 本可以前置声明，却直接 `#include`；
- 公共头文件频繁变动，导致大面积失效重编。

可以使用 `include-what-you-use` 辅助分析：

```cmake
find_program(IWYU_EXECUTABLE NAMES include-what-you-use iwyu)
if(IWYU_EXECUTABLE)
    set_target_properties(my_target PROPERTIES
        CXX_INCLUDE_WHAT_YOU_USE ${IWYU_EXECUTABLE}
    )
endif()
```

`IWYU` 不一定能直接给出最终答案，但它很适合帮助你判断：当前头文件是否引入了太多不必要依赖。

### 4. 解决方案一：先把构建系统本身用对

#### 4.1 优先使用 Ninja

对于大多数 CMake 项目，Ninja 都是开发态的优先选择：

- 依赖处理高效；
- 增量构建开销更低；
- 并行调度更好；
- 和 CMake 配合成熟。

```bash
cmake -S . -B build -G Ninja
cmake --build build --parallel
```

如果没有特殊原因，开发环境建议默认使用 Ninja，而不是 Unix Makefiles。

#### 4.2 正确使用并行构建

并行构建是收益最大、成本最低的优化之一，但最好通过构建命令或 Presets 控制，而不是把并行度硬编码进 `CMakeLists.txt`。

```bash
# Linux
cmake --build build --parallel $(nproc)

# Windows
cmake --build build --parallel %NUMBER_OF_PROCESSORS%
```

也可以通过环境变量统一控制：

```bash
export CMAKE_BUILD_PARALLEL_LEVEL=$(nproc)
```

需要注意：并行度不是越大越好。对于模板重、吃内存的工程，盲目拉满线程可能导致频繁换页，反而更慢。

### 5. 解决方案二：让重复构建少做无用功

#### 5.1 使用 ccache

如果开发过程中经常切分支、重复编译、CI 反复拉起，那么 `ccache` 通常是收益非常高的方案。

```bash
# Ubuntu / Debian
sudo apt install ccache

# macOS
brew install ccache

export CCACHE_DIR="$HOME/.ccache"
export CCACHE_MAXSIZE="10G"
```

在 CMake 中集成：

```cmake
find_program(CCACHE_EXECUTABLE ccache)
if(CCACHE_EXECUTABLE)
    message(STATUS "Using ccache: ${CCACHE_EXECUTABLE}")
    set(CMAKE_C_COMPILER_LAUNCHER ${CCACHE_EXECUTABLE})
    set(CMAKE_CXX_COMPILER_LAUNCHER ${CCACHE_EXECUTABLE})
endif()
```

查看效果：

```bash
ccache --show-stats
```

如果命中率长期很低，说明问题不在“重复编译”，而在“每次改动都触发了过多重新编译”。这时应该回头检查头文件依赖，而不是继续调 `ccache` 参数。

#### 5.2 使用 sccache

如果团队需要共享缓存，或者 CI 机器是短生命周期实例，`sccache` 会比 `ccache` 更合适。

```cmake
set(CMAKE_C_COMPILER_LAUNCHER sccache)
set(CMAKE_CXX_COMPILER_LAUNCHER sccache)
```

它可以把缓存放到远端存储，对多机环境尤其有效。

### 6. 解决方案三：减少头文件和模板带来的编译成本

这是 C++ 工程里最核心的一类优化。多数“编译慢”问题，最终都会落到这里。

#### 6.1 优先做头文件减负

原则很简单：**不要让每个翻译单元都重复解析不必要的内容。**

优先检查这些点：

- 头文件中能否用前置声明代替 `#include`；
- 公共接口头里是否塞进了实现细节；
- 是否把重量级第三方库暴露到了广泛依赖的头文件中；
- 模板实现是否被过度放进高频公共头。

一个经常有效的动作是：把“稳定但重量大”的依赖下沉到 `.cpp`，而不是暴露在 `.h` 里。

#### 6.2 使用 PCH 减少重复解析

当项目里很多源文件都会包含相同而稳定的头文件时，PCH 很适合使用。

```cmake
option(USE_PCH "Use precompiled headers" ON)

if(USE_PCH AND CMAKE_VERSION VERSION_GREATER_EQUAL "3.16")
    target_precompile_headers(my_target PRIVATE
        <vector>
        <string>
        <memory>
        <algorithm>
        <unordered_map>
    )
endif()
```

如果想用单独文件管理：

```cmake
target_precompile_headers(my_target PRIVATE pch.h)
```

示例：

```cpp
// pch.h
#pragma once

#include <algorithm>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include <fmt/format.h>
```

PCH 的使用建议：

- 放 **稳定、常用、很少修改** 的头；
- 不要把频繁改动的项目头塞进去；
- 最好按 target 维度配置，而不是全局乱用；
- 引入后要重新测量，因为某些小项目收益并不明显。

#### 6.3 用前置声明和 PIMPL 限制头文件传播

如果某个公共类的头文件经常修改，并导致大面积重编，可以考虑使用 PIMPL。它的核心价值不是“让单次编译绝对更快”，而是**缩小改动传播范围**。

```cpp
// widget.h
#include <memory>

class Widget {
public:
    Widget();
    ~Widget();
    Widget(Widget&& other) noexcept;
    Widget& operator=(Widget&& other) noexcept;

    void do_something();

private:
    class Impl;
    std::unique_ptr<Impl> pImpl;
};

// widget.cpp
#include "widget.h"
#include "heavy_dependencies.h"

class Widget::Impl {
public:
    void do_something_impl() {
        // 实际实现
    }

private:
    HeavyDependency1 dep1;
    HeavyDependency2 dep2;
};

Widget::Widget() : pImpl(std::make_unique<Impl>()) {}
Widget::~Widget() = default;
Widget::Widget(Widget&& other) noexcept = default;
Widget& Widget::operator=(Widget&& other) noexcept = default;

void Widget::do_something() {
    pImpl->do_something_impl();
}
```

适用场景：

- 接口稳定、实现经常变化；
- 头文件后面挂着很多重依赖；
- 改动实现细节时，不希望整个项目跟着重编。

### 7. 解决方案四：当文件很多时，考虑 Unity Build

#### 7.1 什么时候适合 Unity Build

Unity Build 的核心思路是：把多个 `.cpp` 合并成更少的编译单元，减少编译器启动、重复解析和模板实例化开销。

它特别适合：

- 源文件数量很多；
- 每个源文件本身不重，但总数很大；
- 全量构建时间很长；
- 开发阶段更关注构建吞吐，而不是最细粒度的隔离。

```cmake
set_target_properties(my_target PROPERTIES
    UNITY_BUILD ON
    UNITY_BUILD_BATCH_SIZE 16
)
```

如果某些文件不适合参与 Unity Build，可以单独排除：

```cmake
set_source_files_properties(problematic.cpp PROPERTIES
    SKIP_UNITY_BUILD_INCLUSION ON
)
```

#### 7.2 Unity Build 的代价

Unity Build 并不是“必开项”，它的副作用必须提前接受：

- 更容易暴露命名冲突；
- 依赖隔离变弱，隐藏问题可能提前浮现；
- 单个文件改动可能触发更大范围重编；
- 调试体验有时会变差。

所以更推荐把它作为：

- 大型项目的 **可选开发模式**；
- CI 或特定 profile 的 **加速手段**；
- 在明确收益明显时才启用的策略。

### 8. 解决方案五：链接慢，就单独优化链接

链接慢和编译慢是两类问题，处理方式不同。

#### 8.1 更换更快的链接器

```cmake
target_link_options(my_target PRIVATE
    $<$<CXX_COMPILER_ID:Clang>:-fuse-ld=lld>
    $<$<CXX_COMPILER_ID:GNU>:-fuse-ld=gold>
)
```

很多大项目在切到 `lld` 后，链接时间会明显下降。

#### 8.2 日常开发不要默认开 LTO

LTO 能提升最终产物性能，但经常会显著增加链接时间，因此更适合 Release 或专门的性能构建，不适合日常迭代默认开启。

```cmake
option(ENABLE_IPO "Enable IPO/LTO in release builds" ON)

if(ENABLE_IPO)
    set_property(TARGET my_target PROPERTY
        INTERPROCEDURAL_OPTIMIZATION_RELEASE ON
    )
endif()
```

这里的关键点是：**只在 Release 开，不要在 Debug 开。**

#### 8.3 控制调试信息体积

有些项目 Debug 包特别大，实际上慢在调试信息的生成和链接写出。

```cmake
if(CMAKE_BUILD_TYPE STREQUAL "Release")
    target_compile_options(my_target PRIVATE
        $<$<CXX_COMPILER_ID:GNU>:-g1>
        $<$<CXX_COMPILER_ID:Clang>:-g1>
    )
endif()
```

如果是 Linux 平台，还可以把符号分离，避免每次链接都背着巨大的调试信息。

### 9. 解决方案六：从 CMake 工程结构上减少无谓重编

构建慢很多时候不是编译器的问题，而是 CMake 工程组织方式导致的。

#### 9.1 控制 target 粒度

如果一个 target 过于庞大，任何小改动都可能触发大范围重编。合理拆分模块，能显著改善增量构建体验。

但也不能拆得过碎，因为 target 太多又会增加管理和链接成本。经验上应按“稳定边界”和“依赖方向”拆分，而不是按目录机械拆分。

#### 9.2 用 OBJECT 库复用编译结果

当多个最终目标共享同一批源文件时，`OBJECT` 库可以减少重复编译：

```cmake
add_library(common_objects OBJECT
    common1.cpp
    common2.cpp
)

add_executable(app1 main1.cpp $<TARGET_OBJECTS:common_objects>)
add_executable(app2 main2.cpp $<TARGET_OBJECTS:common_objects>)
```

这类方式尤其适合多个小工具程序共享底层实现的场景。

#### 9.3 避免“全局设置”造成依赖扩散

相比全局 `include_directories()`、`add_definitions()`、`add_compile_options()`，更推荐使用 target 级别接口：

```cmake
target_include_directories(my_target
    PRIVATE src
    PUBLIC include
)

target_compile_definitions(my_target PRIVATE MY_FEATURE=1)
target_compile_options(my_target PRIVATE -Wall -Wextra)
```

这样做的意义不仅是“现代 CMake 风格更好”，更重要的是：**影响范围更可控，减少无意中触发的全局重编。**

### 10. 总结

CMake 工程里的“编译慢”，本质上是一个分层问题，不能只盯着某个开关：

- **先分清慢在配置、编译还是链接**；
- **先分清全量慢还是增量慢**；
- **先用测量工具找到热点，再选择优化手段**。

如果你接手一个“编译很慢”的 CMake 项目，可以按下面顺序推进，基本不会错：

1.  第一步：先测量

    - 记录配置时间；
    - 记录全量构建时间；
    - 记录增量构建时间；
    - 记录最耗时的 target 和源文件。

2.  第二步：先做低风险高收益项

    - 切到 Ninja；
    - 开并行构建；
    - 接入 `ccache` / `sccache`；
    - 避免开发态默认开启 LTO。

3.  第三步：解决头文件传播问题

    - 精简 `#include`；
    - 能前置声明就前置声明；
    - 公共接口里隐藏重依赖；
    - 必要时引入 PIMPL。

4.  第四步：对热点 target 做专项优化

    - 稳定公共头很多：尝试 PCH；
    - 文件数过多：尝试 Unity Build；
    - 链接慢：更换链接器、控制符号和调试信息。

5.  第五步：重测，不要靠感觉宣布成功
    - 全量构建是否变快；
    - 增量构建是否变快；
    - CI 是否也受益；
    - 调试体验和错误定位是否变差。

只有数据回归向好，优化才算成立。如果确实是需要一个数据指导的话，以下是一份来自 AI 的数据：

| 优化技术    | 首次构建 | 增量构建 | 适用场景           | 注意事项                                 |
| ----------- | -------- | -------- | ------------------ | ---------------------------------------- |
| 并行构建    | 30-70% ↓ | 30-70% ↓ | 所有项目           | CPU 核心数限制                           |
| ccache      | 0%       | 80-95% ↓ | 频繁重构建         | 需要预热                                 |
| PCH         | 20-40% ↓ | 20-40% ↓ | 大量头文件         | 可能增加内存使用                         |
| Unity Build | 40-60% ↓ | 可能 ↑   | 小文件众多         | 调试困难                                 |
| Ninja       | 10-20% ↓ | 20-30% ↓ | 复杂依赖           | 学习成本                                 |
| LTO         | 可能 ↑   | 可能 ↑   | Release 构建       | 显著增加链接时间                         |
| PIMPL       | 0-10% ↓  | 20-60% ↓ | 大型项目、头依赖重 | 运行时有间接调用与堆分配开销，应测量热点 |

这是实践里经常被忽略的一点：**不要试图用一套配置同时满足“开发快”和“发布快”**。而为了使用多配置，因此一般都需要，使用 `CMakePresets.json`，这类策略会更容易落地和复用。更合理的做法是分场景：

- **开发态**：Ninja、并行构建、缓存、必要时 PCH，关闭 LTO，优先增量构建速度；
- **CI 验证态**：尽量接近开发态，但增加静态检查；
- **发布态**：允许更慢的链接，开启 LTO/IPO，做最终产物优化。

真正有效的构建提速，不是“把所有技巧都打开”，而是建立一套可测量、可复现、可持续维护的工程实践。只有这样，构建速度才不会随着项目变大再次失控。


### 99. reference
- [美团编译优化](https://tech.meituan.com/2020/12/10/apache-kylin-practice-in-meituan.html)