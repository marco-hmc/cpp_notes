---
layout: post
title: CMake 那些事儿（二）：第三方库管理和集成
categories: cpp
related_posts: true
tags: [cpp, cmake]
toc:
  sidebar: right
---

## CMake 那些事儿（二）：第三方库管理和集成

在 C++ 项目开发中，第三方库的引入几乎是绕不开的话题。表面上看，这只是“把一个库连进来”，但真正落到工程里，往往会变成下面几个问题：

- 依赖**从哪里来**：系统预装、源码内置、构建时自动下载，还是交给包管理器？
- CMake **如何识别和消费**这些依赖：是 `find_package()`，还是 `add_subdirectory()`，还是导入目标？
- 团队协作和 CI 中，如何保证**版本一致、构建可复现、环境可迁移**？

因此，CMake 中“第三方库管理”本质上是在解决两件事：

1. **依赖获取**：第三方库如何进入当前工程。
2. **依赖消费**：当前工程如何把这个库安全、规范地接入自己的 target。

本文会沿着这条主线，把 CMake 工程中常见的几种第三方库管理方式讲清楚，并说明它们分别适合什么场景。

### 1. 第三方库集成方法概览

先给出一个总览：从 CMake 的视角看，管理第三方库并没有唯一标准答案，不同项目规模、团队环境、网络条件和交付方式，往往会导向不同方案。

#### 1.1 五种主要方式

| 方式 | 核心思路 | 适用场景 | 优势 | 劣势 |
| --- | --- | --- | --- | --- |
| **系统安装 + `find_package()`** | 库先安装到系统或指定前缀，再由 CMake 查找 | 系统库、公司统一环境、CI 镜像 | 简单直接，符合现代 CMake 习惯 | 依赖环境一致性，跨机迁移较麻烦 |
| **源码集成 + `add_subdirectory()`** | 把第三方源码直接纳入工程一起构建 | 小型库、需要打补丁、内部组件 | 自包含、可控性强 | 仓库变大，升级维护成本高 |
| **自动下载 + `FetchContent`** | 配置阶段自动拉取源码并纳入构建图 | 现代 CMake 项目、示例工程、CI | 自动化强，版本可固定 | 首次构建依赖网络，配置时间较长 |
| **外部工程 + `ExternalProject`** | 把依赖当成外部项目独立下载和构建 | 复杂依赖、非标准构建流程 | 隔离性强，适合复杂场景 | 使用复杂，调试成本高 |
| **包管理器 + CMake** | 由 vcpkg / Conan 准备依赖，CMake 负责消费 | 中大型项目、跨平台、多依赖 | 版本管理系统化，团队协作更稳 | 需要额外工具链和学习成本 |

可以先记住一个最重要的原则：

> `find_package()` 更像“消费依赖”的统一入口；`add_subdirectory()`、`FetchContent`、`ExternalProject`、vcpkg、Conan 解决的是“依赖从哪里来、怎么准备好”。

经验上可以这样选：

- **小型项目**：优先 `find_package()` 或 `FetchContent`
- **中型项目**：可考虑 `git submodule`、`FetchContent`、`vcpkg`
- **大型项目**：更适合包管理器，如 `Conan` / `vcpkg`
- **企业项目**：往往会结合内部镜像、二进制缓存或私有包仓库统一管理依赖

#### 1.2 选择建议

```cmake
## 推荐的决策流程
if(库已安装 AND 环境可控)
    # 使用 find_package()
elseif(希望源码跟项目一起管理 OR 需要修改第三方源码)
    # 使用 add_subdirectory() / git submodule
elseif(希望自动拉依赖 AND 依赖本身支持 CMake)
    # 使用 FetchContent
elseif(依赖构建流程复杂 OR 希望与主工程完全隔离)
    # 使用 ExternalProject
else()
    # 考虑包管理器 (Conan/vcpkg)
endif()
```

### 2. 第一种：系统路径查找-find_package

这是最符合 CMake 原生设计思路的方式：**第三方库先存在于系统或某个安装前缀中，CMake 只负责查找并接入它。**

#### 2.1 基本用法

```cmake
## 基本语法
find_package(<PackageName> [version] [EXACT] [QUIET] [REQUIRED]
             [COMPONENTS] [components...]
             [OPTIONAL_COMPONENTS] [components...]
             [NO_POLICY_SCOPE])

## 常见用法示例
find_package(Boost 1.70 REQUIRED COMPONENTS system filesystem thread)
find_package(OpenCV 4.0 EXACT REQUIRED)
find_package(Threads REQUIRED)
```

- **是什么**：`find_package()` 用来查找“已经准备好的依赖包”，并把它们以变量或导入目标的形式暴露给当前工程。
- **查哪里**：由 CMake 的搜索路径决定，例如 `CMAKE_PREFIX_PATH`、`CMAKE_MODULE_PATH`、系统前缀（如 `/usr`、`/usr/local`）、Windows 注册表，以及包安装时带上的 `lib/cmake/<Pkg>` 等目录。
- **找什么**：优先查找 `<PackageName>Config.cmake`（Config 模式），找不到时才可能退回 `Find<PackageName>.cmake`（Module 模式，具体取决于调用方式和环境）。

- **Module 模式 vs Config 模式**：
    - **Module 模式**：依赖 CMake 自带或项目自定义的 `FindXXX.cmake`；通常导出变量，历史包袱较重。
    - **Config 模式**：由包自身安装时导出 `<Pkg>Config.cmake`；通常直接提供导入目标，如 `fmt::fmt`、`Boost::filesystem`，这是现代 CMake 更推荐的方式。

一句话概括：

> `find_package()` 不负责下载库，它只负责在“库已经存在”的前提下，把它规范地接入当前工程。

```cmake
find_package(<PackageName> [version] [EXACT] [QUIET] [REQUIRED]
             [COMPONENTS comp1 comp2 ...]
             [OPTIONAL_COMPONENTS ...]
             [NO_DEFAULT_PATH])
```

- `REQUIRED`：未找到则直接让配置失败。
- `QUIET`：减少查找时的输出信息。
- `EXACT`：版本必须完全匹配。
- `COMPONENTS`：请求包中的特定组件，常见于 Boost、Qt 这类“一个包里含多个模块”的库。
- `OPTIONAL_COMPONENTS`：可选组件，找不到不会失败。
- `NO_DEFAULT_PATH / PATHS / HINTS`：控制搜索路径。
- `Foo_DIR`：显式指定 `<PackageName>Config.cmake` 所在目录。
- `CMAKE_PREFIX_PATH`：给 CMake 增加额外搜索前缀，是工程里最常见的定位第三方库方式之一。

```cmake
## ❌ 传统方式（不推荐）
find_package(Boost MODULE REQUIRED COMPONENTS system filesystem)
target_include_directories(myapp PRIVATE ${Boost_INCLUDE_DIRS})
target_link_libraries(myapp PRIVATE ${Boost_LIBRARIES})

## ✅ 现代方式（推荐）
find_package(Boost CONFIG REQUIRED COMPONENTS system filesystem)
target_link_libraries(myapp PRIVATE
    Boost::system
    Boost::filesystem
)
```

现代 CMake 推荐直接链接导入目标，而不要自己手工拼接头文件目录和库路径。因为导入目标会把：

- 头文件搜索路径
- 编译定义
- 编译选项
- 传递依赖

都封装起来，调用方只需要 `target_link_libraries()` 即可。

### 3. 第二种：源码集成方法

这类方式的核心思想是：**不依赖系统环境，而是把第三方源码直接纳入当前仓库或当前构建图中统一管理。**

#### 3.1 子目录集成

**适用场景**：库源码已在项目中，或使用 git submodule

```cmake
## 项目结构
## project/
## ├── CMakeLists.txt
## ├── src/
## ├── external/
## │   ├── fmt/
## │   └── spdlog/

## 主 CMakeLists.txt
add_subdirectory(external/fmt)
add_subdirectory(external/spdlog)

add_executable(myapp src/main.cpp)
target_link_libraries(myapp PRIVATE fmt::fmt spdlog::spdlog)
```

这里的关键在于：`add_subdirectory()` 并不是“链接一个库文件”，而是把第三方项目的 `CMakeLists.txt` 一起纳入当前构建流程。换句话说，第三方库在这个模式下，本质上就是当前工程的一个子工程。

它的优点是：

- 代码和版本都跟项目一起走，比较可控
- 不依赖系统是否预装库
- 很适合需要少量 patch 的第三方库

缺点是：

- 仓库体积会增大
- 第三方工程本身的构建选项可能影响主工程
- 升级依赖时要处理子模块或 vendor 源码同步问题

**Git Submodule 工作流**：

```bash
## 添加子模块
git submodule add https://github.com/fmtlib/fmt.git external/fmt

## 初始化和更新
git submodule update --init --recursive

## 更新到最新版本
git submodule update --remote
```

#### 3.2 接口库封装

为第三方库创建统一接口：

```cmake
## cmake/ThirdParty.cmake
function(add_third_party_library target_name source_dir)
    add_subdirectory(${source_dir} EXCLUDE_FROM_ALL)

    # 创建别名以保持一致性
    if(TARGET ${target_name})
        add_library(ThirdParty::${target_name} ALIAS ${target_name})
    endif()
endfunction()

## 使用
include(cmake/ThirdParty.cmake)
add_third_party_library(fmt external/fmt)
target_link_libraries(myapp PRIVATE ThirdParty::fmt)
```

这种封装方式的价值在于：即使不同第三方库的原始 target 命名风格不一致，也可以在自己的工程里统一成 `ThirdParty::xxx` 这样的接口，降低业务层对第三方实现细节的耦合。

### 4. 第三种：自动下载-FetchContent 和 ExternalProject

如果既不想要求开发者手动安装依赖，又不想把源码长期放进仓库，那么就可以考虑“构建时获取依赖”。这时最常见的就是 `FetchContent` 和 `ExternalProject`。

#### 4.1 FetchContent（推荐）

**CMake 3.11+ 推荐方式**，其本质可以理解为：**自动下载 + `add_subdirectory()`**。

```cmake
include(FetchContent)

## 声明依赖
FetchContent_Declare(
    fmt
    GIT_REPOSITORY https://github.com/fmtlib/fmt.git
    GIT_TAG 8.1.1
    GIT_SHALLOW TRUE  # 浅克隆，加速下载
)

FetchContent_Declare(
    nlohmann_json
    URL https://github.com/nlohmann/json/releases/download/v3.11.2/json.tar.xz
    URL_HASH SHA256=8c4b26bf4b422252e13f332bc5e388ec1ab5c155f135acb0b65fbf8e5c53e73b
)

## 使依赖可用
FetchContent_MakeAvailable(fmt nlohmann_json)

## 链接
add_executable(myapp src/main.cpp)
target_link_libraries(myapp PRIVATE fmt::fmt nlohmann_json::nlohmann_json)
```

`FetchContent` 的工作方式是：

1. 配置阶段下载依赖源码。
2. 把下载到的源码纳入当前构建图。
3. 最终像普通子目录一样提供 target 给主工程使用。

它特别适合：

- 示例项目
- 小到中等规模的依赖
- CI 中希望“拉代码就能构建”的项目

但也要注意：

- 首次配置依赖网络
- 如果依赖很多，配置阶段可能变慢
- 某些大型依赖或非标准工程不一定适合这样接入

#### 4.2 高级配置

```cmake
## 条件下载
if(NOT TARGET fmt::fmt)
    FetchContent_Declare(fmt
        GIT_REPOSITORY https://github.com/fmtlib/fmt.git
        GIT_TAG 8.1.1
    )
    FetchContent_MakeAvailable(fmt)
endif()

## 自定义配置选项
FetchContent_Declare(
    googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG v1.13.0
)

## 设置选项后再使可用
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)
```

如果项目希望优先使用系统已有依赖、找不到时再下载，也可以把 `find_package()` 和 `FetchContent` 组合起来使用，这是很多现代项目里常见的折中方案。

#### 4.3 ExternalProject（复杂场景）

`ExternalProject` 适合更复杂的场景：它不会像 `FetchContent` 一样把依赖直接纳入当前构建图，而是把第三方库当成一个**独立外部工程**去下载、配置、构建和安装。

**适用于**：需要特殊构建流程，或希望与主项目构建分离：

```cmake
include(ExternalProject)

## 自定义构建流程
ExternalProject_Add(
    libpng_external
    URL https://download.sourceforge.net/libpng/libpng-1.6.37.tar.xz
    URL_HASH SHA256=505e70834d35383537b6491e7ae8641f1a4bed1876dbfe361201fc80868d88ca

    # 构建配置
    CMAKE_ARGS
        -DCMAKE_INSTALL_PREFIX=${CMAKE_BINARY_DIR}/external
        -DCMAKE_BUILD_TYPE=${CMAKE_BUILD_TYPE}
        -DPNG_SHARED=OFF
        -DPNG_TESTS=OFF

    # 构建目录
    BUILD_BYPRODUCTS ${CMAKE_BINARY_DIR}/external/lib/libpng.a
)

## 创建导入目标
add_library(PNG::PNG STATIC IMPORTED)
set_target_properties(PNG::PNG PROPERTIES
    IMPORTED_LOCATION ${CMAKE_BINARY_DIR}/external/lib/libpng.a
    INTERFACE_INCLUDE_DIRECTORIES ${CMAKE_BINARY_DIR}/external/include
)

add_dependencies(PNG::PNG libpng_external)
```

因此可以这样区分：

- `FetchContent`：更像“把别人代码拉进来一起编”
- `ExternalProject`：更像“先把别人单独编好，再拿结果来用”

日常项目里，`FetchContent` 使用频率通常更高；`ExternalProject` 更适合复杂依赖、二进制产物管理、或需要强隔离的场景。

### 5. 第四种：包管理器-vcpkg / Conan

当前面几种方式都开始显得吃力时，往往意味着项目已经进入“依赖数量较多、版本需要统一、团队协作和 CI 要求更高”的阶段。这时就更适合引入专门的包管理器。

包管理器的核心职责是：

- 下载依赖
- 解析版本
- 处理二进制缓存
- 根据平台/编译器/构建类型准备对应产物

而 CMake 仍然负责用 `find_package()` 和导入目标把它们接入 target。

#### 5.1 vcpkg（常见于跨平台 CMake 项目）

`vcpkg` 和 CMake 的结合非常自然，常见方式是通过工具链文件接入。

```bash
# 安装依赖
vcpkg install fmt spdlog boost

# 使用 vcpkg 工具链配置工程
cmake -S . -B build \
    -DCMAKE_TOOLCHAIN_FILE=/path/to/vcpkg/scripts/buildsystems/vcpkg.cmake
```

然后在 CMakeLists.txt 里通常仍然这样写：

```cmake
find_package(fmt REQUIRED)
find_package(spdlog REQUIRED)

target_link_libraries(myapp PRIVATE fmt::fmt spdlog::spdlog)
```

也就是说，`vcpkg` 负责把包准备好，CMake 继续通过 `find_package()` 消费这些包。

#### 5.2 Conan：更强调依赖解析与构建配置

```bash
## 安装 Conan
pip install conan

## 创建默认配置
conan profile detect --force

## 查看配置
conan profile show default
```

`Conan` 更偏向完整依赖管理：不仅管理包本身，也管理 profile、选项、编译器、构建类型等构建维度。

#### 5.3 项目配置

**conanfile.txt**：

```ini
[requires]
fmt/9.1.0
spdlog/1.11.0
boost/1.82.0

[options]
boost:shared=False
spdlog:shared=False

[generators]
CMakeDeps
CMakeToolchain

[tool_requires]
cmake/[>=3.15]
```

**或使用 conanfile.py**（更灵活）：

```python
from conan import ConanFile
from conan.tools.cmake import cmake_layout

class MyProjectConan(ConanFile):
    settings = "os", "compiler", "build_type", "arch"
    generators = "CMakeDeps", "CMakeToolchain"

    def requirements(self):
        self.requires("fmt/9.1.0")
        self.requires("spdlog/1.11.0")
        if self.settings.os == "Linux":
            self.requires("boost/1.82.0")

    def configure(self):
        if self.settings.compiler == "gcc":
            self.options["boost"].shared = False

    def layout(self):
        cmake_layout(self)
```

#### 5.4 CMake 集成

```cmake
## CMakeLists.txt
cmake_minimum_required(VERSION 3.15)
project(MyProject)

## 查找 Conan 生成的文件
find_package(fmt REQUIRED)
find_package(spdlog REQUIRED)
find_package(Boost REQUIRED)

add_executable(myapp src/main.cpp)
target_link_libraries(myapp PRIVATE
    fmt::fmt
    spdlog::spdlog
    Boost::boost
)
```

#### 5.5 构建流程

```bash
## 安装依赖
conan install . --output-folder=build --build=missing

## 配置和构建
cd build
cmake .. -DCMAKE_TOOLCHAIN_FILE=conan_toolchain.cmake
cmake --build .
```

在这套模式里，依赖仍然不是通过“手写 include 路径和库路径”接入的，而是 Conan 先为 CMake 生成依赖描述文件，再由 `find_package()` 和导入 target 接入主工程。

#### 5.6 包管理器适合什么场景？

如果项目出现下面这些特征，就该认真考虑包管理器了：

- 第三方依赖数量多
- 需要跨平台统一版本
- 团队成员机器环境差异较大
- CI/CD 需要稳定复现依赖环境
- 需要缓存和复用预编译二进制产物

从经验上说：

- **vcpkg**：更适合“CMake 项目 + 跨平台 + 工具链式接入”
- **Conan**：更适合“依赖复杂 + 版本/配置组合多 + 需要更强依赖管理能力”

### 6. 总结：如何在 CMake 中选择第三方库方案

可以把整件事总结成一句话：

> CMake 本身主要负责“把依赖接进 target”，而第三方库管理方案解决的是“依赖从哪里来、如何保持一致”。

落到工程实践中，通常可以这样选：

- **库已经安装好**：优先 `find_package()`
- **想把源码带进仓库**：用 `add_subdirectory()` / `git submodule`
- **想自动拉源码并直接参与构建**：用 `FetchContent`
- **依赖特别复杂、希望隔离构建流程**：用 `ExternalProject`
- **依赖多、团队协作和 CI 要求高**：用 `vcpkg` 或 `Conan`

而无论采用哪种方式，最终都推荐回到现代 CMake 的统一写法：

- 优先使用导入目标
- 优先使用 `target_link_libraries()`
- 避免手工维护 `include_directories()` 和裸库路径

这样第三方库管理才能真正从“能编过去”提升到“工程上可维护、可迁移、可复现”。

### 99. appendix

#### 1. 参考资源

- [CMake 官方文档 - find_package](https://cmake.org/cmake/help/latest/command/find_package.html)
- [FetchContent 模块文档](https://cmake.org/cmake/help/latest/module/FetchContent.html)
- [Conan 官方文档](https://docs.conan.io/)
- [vcpkg 官方仓库](https://github.com/Microsoft/vcpkg)
