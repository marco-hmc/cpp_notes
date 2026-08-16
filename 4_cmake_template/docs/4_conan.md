---
layout: post
title: CMake 那些事儿（五）：conan
categories: cpp
related_posts: true
tags: [cpp, cmake, todo]
toc:
  sidebar: right
---

## CMake 那些事儿（五）：Conan 快速指南

本教程面向需要使用 CMake + Conan 管理第三方依赖的 C/C++ 开发者，基于 Conan 2.x。重点不是把 Conan 当成“另一个下载库的工具”，而是讲清楚：**在 CMake 工程里，Conan 到底解决什么问题、如何接入、依赖下载到哪里、CMake 又是怎么找到这些库的。**

### 1. concepts

#### 1.1 为什么用 Conan

Conan 是 C/C++ 的包管理器与二进制分发工具。它解决了以下痛点：

- 跨平台/跨编译器的二进制兼容性与配置复杂度；
- 在 CI/本地之间保证依赖解析一致（可用锁文件复现）；
- 将第三方包以可配置的方式注入到 CMake 构建（通过 toolchain 与 deps 文件），减少手工查找/配置库的工作量。

主要能力可以概括为三件事：

- 用 recipe 描述“项目依赖什么包”；
- 把依赖下载到本地缓存；
- 生成 CMake 需要的 toolchain 和包配置文件，让 `find_package()` 能正常工作。

所以从 CMake 的视角看，Conan 的意义并不是替代 CMake，而是：**替你解决第三方依赖的获取、版本固定、二进制匹配和 CMake 集成问题。**

### 1.2 CMake 是怎么和 Conan 配合的

最简单的理解方式是：

1. 你在 `conanfile.txt` 或 `conanfile.py` 里声明依赖；
2. `conan install` 去解析依赖、下载包、生成构建辅助文件；
3. CMake 配置时加载 Conan 生成的 toolchain；
4. `find_package()` 再通过 Conan 生成的配置文件找到对应的库。

也就是说，Conan 负责“把依赖准备好”，CMake 负责“使用这些依赖完成构建”。

### 1.3 最短上手路径

1) 在项目根创建 `conanfile.txt`：

```ini
[requires]
fmt/10.2.1

[generators]
CMakeDeps CMakeToolchain
```

这里的两个 generator 很关键：

- `CMakeToolchain`：生成 `conan_toolchain.cmake`，让 CMake 在配置阶段带上 Conan 的工具链与变量；
- `CMakeDeps`：生成给 `find_package()` 使用的包配置文件。

如果你是第一次接触 Conan，可以先把 `conanfile.txt` 理解成：**这个项目的依赖清单 + Conan 生成规则**。

它不像 `CMakeLists.txt` 那样描述“怎么编译你的项目”，而是描述“这个项目依赖哪些第三方包，以及 Conan 需要生成哪些给 CMake 用的文件”。

### 2. `conanfile.txt` 常见参数

在入门场景里，`conanfile.txt` 往往不会很长，但里面每个字段都承担着明确职责。最常见的是下面几类。

```conf
; 表示**运行时/链接时需要的普通依赖**，也就是你的项目真正要链接、要包含头文件的第三方库。
; - 项目依赖 `fmt`、`spdlog`、`boost`；
; - Conan 会解析这些包及其传递依赖；
; - 后续 `find_package()` 和 `target_link_libraries()` 使用的就是这些依赖。

; 这一段最重要，因为它决定了“项目要用什么第三方库”。
[requires]
fmt/10.2.1
spdlog/1.14.1
boost/1.85.0

; 表示**构建时需要的工具依赖**，而不是最终程序运行时依赖的库。
; - 常见工具：cmake、ninja、protobuf、clang-format 等。
; - 这些工具用于构建流程或代码生成，不会被最终程序链接进二进制。

[tool_requires]
cmake/3.29.3
ninja/1.12.1
protobuf/5.27.0

; 表示**让 Conan 生成哪些集成文件**。
; - CMakeDeps：为 find_package() 生成包配置文件。
; - CMakeToolchain：生成 conan_toolchain.cmake 并注入 CMake 配置阶段。
; Conan 要怎样把依赖“交给” CMake
[generators]
CMakeDeps
CMakeToolchain

; 表示**给依赖包传递选项**，用于控制依赖本身如何构建。
; 例如是否header-only、静态/动态库、功能开关等。

[options]
fmt/*:header_only=True
spdlog/*:header_only=False
boost/*:shared=True

; 表示**Conan 生成文件和构建目录采用什么布局**。
; cmake_layout 是与 CMake 项目结构一致的推荐布局。
[layout]
cmake_layout

; 表示**只在测试阶段需要的依赖**。
; 这类依赖不会被产品代码链接，仅用于单元测试/集成测试。

[test_requires]
gtest/1.15.0
```

- `[requires]` 是“程序要用的库”；
- `[tool_requires]` 是“构建过程要用的工具”；
- `[options]` 而是第三方包的选项；
- `[layout]` 把生成文件和构建目录按 CMake 常见方式组织起来
- `[test_requires]` 适合放单元测试框架、测试辅助库等。

#### 2.1 一个稍完整的 `conanfile.txt` 示例

```ini
[requires]
fmt/10.2.1
spdlog/1.14.1

[tool_requires]
cmake/3.29.3
ninja/1.12.1

[test_requires]
gtest/1.15.0

[options]
fmt/*:header_only=True
spdlog/*:header_only=False

[generators]
CMakeDeps
CMakeToolchain

[layout]
cmake_layout
```

这个文件表达的意思是：

- 项目依赖 `fmt` 和 `spdlog`；
- 构建时还需要 `cmake`、`ninja` 这样的工具；
- 测试时需要 `gtest`；
- 某些第三方包的选项被显式固定；
- Conan 需要生成给 CMake 使用的依赖配置和 toolchain；
- 工程目录布局按 `cmake_layout` 组织。

2) 在 `CMakeLists.txt` 中使用：

```cmake
cmake_minimum_required(VERSION 3.20)
project(demo CXX)
add_executable(demo src/main.cpp)
find_package(fmt REQUIRED)
target_link_libraries(demo PRIVATE fmt::fmt)
```

3) 安装依赖并生成 CMake 工具链/配置：

```bash
conan install . --output-folder=build/Release -s build_type=Release --build=missing
```

这一步会做几件事：

- 读取 `conanfile.txt` 中声明的依赖；
- 从远程仓库或本地缓存解析并获取 `fmt`；
- 在本地 Conan 缓存中保存包；
- 在 `build/Release/generators` 下生成 `conan_toolchain.cmake` 以及 `fmt-config.cmake` 一类的 CMake 配置文件。

4) 配置并构建：

```bash
cmake -S . -B build/Release -DCMAKE_TOOLCHAIN_FILE=build/Release/generators/conan_toolchain.cmake
cmake --build build/Release -j
```

说明：上面工作流会在 `build/Release/generators` 下生成 `conan_toolchain.cmake` 与包信息文件，`find_package(fmt REQUIRED)` 最终就是通过这些生成文件找到 `fmt` 的。

### 3. Conan 下载的第三方库存在哪里？CMake 又是怎么找到的？

这是初学时最容易困惑的地方。

#### 3.1 第三方包下载到哪里

Conan 下载的包默认不会直接散落在你的项目目录里，而是放在 **Conan 本地缓存** 中。

可以用下面的命令查看 Conan Home：

```bash
conan config home
```

在 Conan 2 中，缓存通常位于用户目录下的 Conan Home 里面，例如：

- Linux / macOS：`~/.conan2`
- Windows：`%USERPROFILE%\.conan2`

其中会包含：

- recipe；
- 下载的源码；
- 构建产物；
- 已解析好的二进制包。

也就是说，**Conan 真正下载到本地的第三方库，通常都在 `.conan2` 缓存目录里，而不是项目的 `build` 目录。**

项目里的 `build/Release/generators` 更多只是“桥接层”——里面放的是给 CMake 使用的配置文件，而不是依赖包本体。

#### 3.2 CMake 是怎么找到这些库的

流程可以简单理解为：

1. `conan install` 先把包下载到本地缓存；
2. `CMakeDeps` 生成一批 CMake 包配置文件；
3. `CMakeToolchain` 生成 `conan_toolchain.cmake`；
4. CMake 配置时加载这个 toolchain；
5. 这个 toolchain 会把 Conan 生成的配置目录加入 CMake 的搜索路径；
6. `find_package(fmt REQUIRED)` 就能找到 Conan 生成的 `fmt` 配置文件；
7. 配置文件里再指向 Conan 缓存中的真实头文件、库文件和链接参数。

所以严格来说，CMake 并不是“直接扫描 Conan 缓存找到库”，而是：

- 先找到 Conan 生成的 CMake 配置文件；
- 再由这些配置文件告诉 CMake，真实的库和头文件在哪里。

这也是为什么 Conan 2 推荐使用 `CMakeDeps` + `CMakeToolchain` 的组合：它们把 Conan 和 CMake 的边界划分得很清楚。

### 4. Conan 服务器怎么部署？怎么使用公有服务器？

#### 4.1 私有 Conan 服务器怎么部署

如果只需要一个简洁结论：**最常见的做法是直接使用 JFrog Artifactory 作为 Conan 远程仓库。**

原因很简单：

- Conan 官方生态长期围绕 Artifactory 使用；
- 权限、仓库、代理、缓存、上传下载管理都比较完整；
- 企业里部署和接入 CI 都比较成熟。

从实践上看，常见方式有两种：

- 直接使用公司现有的 Artifactory；
- 自己部署一个 Artifactory 实例，然后创建 Conan 仓库。

对一般开发，理解到这个层次就够了：**Conan 客户端通过 `remote` 与服务器交互，上传包、下载包，本地开发机和 CI 都指向同一个远程仓库。**

#### 4.2 怎么使用公有服务器

最常见的公有源就是 Conan Center。

```bash
# 查看当前远程
conan remote list

# 添加远程
conan remote add conancenter https://center2.conan.io

# 然后就可以查询或安装公有包
conan list -r=conancenter "fmt/*"
conan install . -r=conancenter --output-folder=build/Release -s build_type=Release --build=missing

# 如果是企业内部私有源，则通常是：
conan remote add myremote https://your-artifactory.example.com/api/conan/conan
conan remote login myremote <user>
```

后续上传、下载、解析依赖时就可以指定对应 remote。

### 5. Conan 使用详解

#### 5.1 `conanfile.py` 与 `conanfile.txt` 的区别

如果说 `conanfile.txt` 适合“静态声明依赖”，那么 `conanfile.py` 更适合“带逻辑的依赖描述”。一般可以这样理解：
- `conanfile.txt`：简单、直观，适合入门和依赖较简单的项目；
- `conanfile.py`：更灵活，适合按平台/编译器做条件判断，或需要更完整打包流程的项目。

#### 5.2 包定义（conanfile.py）
使用 conanfile.py 定义包的构建逻辑和依赖关系：
```python
from conan import ConanFile
from conan.tools.cmake import cmake_layout
class MyProjectConan(ConanFile):
    name = "myproject"
    version = "0.1"
    settings = "os", "compiler", "build_type", "arch"
    generators = "CMakeDeps", "CMakeToolchain"

    def requirements(self):
        self.requires("fmt/10.2.1")
        if self.settings.os == "Linux":
            self.requires("boost/1.82.0")

    def layout(self):
        cmake_layout(self)
```

  相比 `conanfile.txt`，`conanfile.py` 更适合稍复杂的场景，因为你可以：

  - 按平台或编译器动态声明依赖；
  - 定义布局；
  - 加入打包、构建、测试逻辑。

  #### 5.3 常用命令速查（Conan 2）

- 配置与环境
  - conan profile detect --force 自动检测系统编译器，生成 profiles/default
  - conan profile list / show default 列出/查看 profiles
  - conan config home 查看 Conan Home 路径
  - conan config install <git|zip|dir> 从仓库/压缩包安装统一配置
- 依赖安装与本地构建
  - conan install . [options] 安装依赖并生成构建文件（toolchain、deps）
  - conan build . -of build/Release 使用 recipe 布局进行本地构建（如定义了 layout）
- 包开发与发布
  - conan new cmake_lib -d name=mylib -d version=0.1 -t 生成库模板（含测试包）
  - conan create . --name=mylib --version=0.1 --build=missing 本地创建并打包
  - conan upload 'mylib/\*' -r myremote --confirm 上传到远程（支持通配符）
  - conan download mylib/0.1 -r myremote 从远程下载到本地缓存
  - conan editable add . --name=mylib --version=0.1 可编辑模式进行本地开发
  - conan editable remove mylib/0.1 移除可编辑
- 查询与检查
  - conan list -r=conancenter 'fmt/\*' 在远程/本地列出可用包
  - conan inspect -r=conancenter fmt/10.2.1 查看 recipe 信息与可配置项
  - conan graph info . -s build_type=Release 查看依赖图与解析结果
- 远程仓库
  - conan remote list 列出远程
  - conan remote add myremote https://my.artifactory/api/conan/conan --insert=0 添加并置顶
  - conan remote login myremote <user> 登录（按提示输入密码/Token）
  - conan remote update myremote --url <new_url> 更新 URL
  - conan remote disable/enable myremote 启用/禁用
  - conan remote remove myremote 移除
- 缓存与清理
  - conan cache path 显示缓存与布局路径
  - conan cache clean '\*' 清理构建/源码/下载工件（也可指定 build/source/download）
  - conan remove 'fmt/\*' -c 从本地缓存移除匹配的包（-c 确认）
- 锁定（可选，团队可复现）
  - conan lock create . -pr:h=default -pr:b=default --lockfile-out=conan.lock
  - conan lock update conan.lock 更新锁文件
