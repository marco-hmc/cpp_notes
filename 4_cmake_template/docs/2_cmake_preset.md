---
layout: post
title: CMake 那些事儿（三）：cmake Presets 介绍
categories: cpp
related_posts: true
tags: [cpp, cmake]
toc:
  sidebar: right
---

## CMake 那些事儿（三）：cmake Presets 介绍

CMake Presets（通常以 `CMakePresets.json` / `CMakeUserPresets.json` 存放）可以理解为：**把一个 CMake 项目“应该如何配置、如何构建、如何测试”这件事，正式写成一份统一的配置说明**。

它的价值不只是“少敲几条命令”，更重要的是把原本散落在 README、脚本、CI 配置、IDE 设置里的参数收拢起来，变成项目的一部分。这样团队成员、本地环境、CI 和 IDE 都能使用同一套入口，减少“我这里能编，你那里不能编”的情况。

自 CMake 3.19 起引入（早期为实验性），后续版本逐步完善，如今已经是管理多平台、多编译器、多构建变体时非常实用的机制。

举个场景，当一个项目需要支持多平台、多编译器（如 MSVC、GCC、Clang）和多配置（Debug/Release）时，命令行参数会变得非常冗长和复杂。比如：

```bash
# Ninja
cmake -S . -B build/debug -G "Ninja" -DCMAKE_BUILD_TYPE=Debug -DCMAKE_CXX_COMPILER=clang++
cmake --build build/debug --config Debug

# Visual Studio
cmake -S . -B build/windows -G "Visual Studio 17 2022" -A x64 -DCMAKE_BUILD_TYPE=Release
cmake --build build/windows --config Release
```

如果有了 Preset，就可以把这些参数预先定义好，命令行就变成：

```bash
cmake --preset debug_clang
cmake --build --preset debug_clang

cmake --preset windows_msvc
cmake --build --preset windows_msvc
```

表面上看，这只是把长命令换成了短命令；但它真正解决的是下面这些问题：

- 把工具链、生成器、缓存变量等集中声明并纳入版本控制；
- 保证本地开发、CI 与 IDE 使用一致的构建入口，减少人为错误；
- 支持继承与复用（`inherits`），便于维护不同变体；
- 更容易管理多平台、多编译器、多配置的构建矩阵。

换句话说，Preset 的核心意义在于：

- **把构建过程从“个人习惯”变成“团队约定”**；
- **把构建参数从“零散命令”变成“项目资产”**；
- **把本地、CI、IDE 的构建入口统一起来**。

如果没有 Preset，常见问题通常是：

- 命令行参数分散在脚本或 README 中，难以追踪与复用。
- 不同开发者或 CI 环境容易出现不一致的构建行为。
- IDE 使用的是一套参数，命令行和 CI 又是另一套参数。
- 增加一个新变体（例如 `asan-debug`、`clang-release`）时，需要同时修改多个地方。

### 1. 先理解：Preset 管的是什么

CMake Presets 主要覆盖三类事情：

- `configurePresets`：**怎么配置工程**；
- `buildPresets`：**怎么构建工程**；
- `testPresets`：**怎么运行测试**。

也就是把 CMake 工作流中的三个阶段都定义下来：

1. 用什么生成器；
2. 构建目录放哪里；
3. 传哪些 `-D` 变量；
4. 如何并行构建；
5. 运行哪些测试、以什么方式运行。

从这个角度看，Preset 本质上就是：**给构建流程起名字，并把每一种构建方式保存下来。**

### 2. 常见用法（命令）

```bash
# 列出所有预设
cmake --list-presets=all

# 使用配置预设
cmake --preset debug
cmake --preset release

# 使用构建预设
cmake --build --preset debug
cmake --build --preset release

# 使用测试预设
ctest --preset debug
ctest --preset coverage
```

最典型的使用方式其实很简单：

1. 在项目根目录写好 `CMakePresets.json`；
2. 用 `cmake --preset <name>` 完成配置；
3. 用 `cmake --build --preset <name>` 构建；
4. 如果有测试，再用 `ctest --preset <name>` 执行测试。

也就是说，日常开发中你不再需要记住一长串参数，只需要记住“我要用哪个 preset”。

### 3. 预设文件长什么样

CMakePresets.json 是 CMake 3.19+ 引入的配置文件，用于标准化项目的构建流程。通过预设（Preset），可以定义不同的构建选项、生成器、环境变量等，简化命令行操作，便于团队协作和 CI/CD 集成。

```json
{
  "version": 3,
  "cmakeMinimumRequired": {
    "major": 3,
    "minor": 20,
    "patch": 0
  },
  "configurePresets": [
    // 配置预设
  ],
  "buildPresets": [
    // 构建预设
  ],
  "testPresets": [
    // 测试预设
  ]
}
```

其基本结构如上，核心就是把 configure / build / test 三个阶段结构化地写进 JSON 里。以前这些参数零散地写在命令行里；现在则变成了有名字、可继承、可共享的配置。

#### 3.1 配置预设（Configure Presets）

配置预设定义了 CMake 配置阶段的参数：

```json
{
  "version": 3,
  // 基础预设，定义通用配置
  "configurePresets": [
    {
      // 预设名称
      "name": "default",
      // 可选显示名称
      "displayName": "Default Config",
      // 可选描述
      "description": "Default build using Ninja generator",
      // 生成器
      "generator": "Ninja",
      // 构建目录，支持变量替换
      "binaryDir": "${sourceDir}/build/${presetName}",
      // 可选的缓存变量，传递给 CMake 配置阶段
      "cacheVariables": {
        "CMAKE_BUILD_TYPE": "Debug",
        "CMAKE_CXX_STANDARD": "17",
        "CMAKE_EXPORT_COMPILE_COMMANDS": "ON"
      }
    },

    {
      "name": "release",
      "inherits": "default",
      "displayName": "Release Build",
      "cacheVariables": {
        "CMAKE_BUILD_TYPE": "Release",
        "CMAKE_INTERPROCEDURAL_OPTIMIZATION": "ON"
      }
    }
  ]
}
```

这里最关键的字段通常有：

- `name`：preset 名称；
- `generator`：使用哪种生成器；
- `binaryDir`：构建目录；
- `cacheVariables`：等价于命令行里的 `-DXXX=YYY`；
- `inherits`：复用已有 preset 的配置。

所以 configure preset 本质上就是把下面这类命令：

```bash
cmake -S . -B build/debug -G Ninja -DCMAKE_BUILD_TYPE=Debug
```

转换成一个带名字、能复用的配置项。

#### 3.2 构建预设（Build Presets）

构建预设定义了构建阶段的参数：

```json
{
  "buildPresets": [
    {
      // 预设名称
      "name": "default",
      // 关联的配置预设
      "configurePreset": "default",
      // 可选显示名称
      "displayName": "Default Build",
      // 并行构建的线程数，支持 auto 自动检测
      "jobs": 8,
      // 生成哪些目标，缺省为全部
      "targets": ["my_app", "my_lib"],
      // 构建前是否先清理，默认 false
      "cleanFirst": true
    }
  ]
}
```

build preset 主要解决的是“怎么编”这件事，例如：

- 它对应哪个 configure preset；
- 用多少并发；
- 构建哪些目标；
- 是否先清理再构建。

这让团队里每个人执行的构建动作也可以保持一致。

#### 3.3 测试预设（Test Presets）

测试预设定义了测试执行的参数：

```json
{
  "testPresets": [
    {
      "name": "default",
      "configurePreset": "default",
      "displayName": "Default Tests"
    },
    {
      "name": "unit-tests",
      "configurePreset": "default",
      "displayName": "Unit Tests Only",
      // 过滤器，指定只运行名称匹配 unit_* 的测试
      "filter": {
        "include": {
          "name": "unit_*"
        }
      },
      //
      "output": {
        "verbosity": "verbose"
      },
      // 并行执行配置
      "execution": {
        "jobs": 4,
        "timeout": 300
      }
    }
  ]
}
```

test preset 则把“怎么测”也标准化下来，比如过滤哪些测试、设置输出级别、并发数和超时时间。

#### 3.4 高级特性

##### 3.4.1 条件预设：

```json
{
  "name": "linux-clang",
  "condition": {
    "type": "allOf",
    "conditions": [
      {
        "type": "equals",
        "lhs": "${hostSystemName}",
        "rhs": "Linux"
      },
      {
        "type": "inList",
        "string": "${env.CXX}",
        "list": ["clang++", "/usr/bin/clang++"]
      }
    ]
  }
}
```

条件预设适合处理“只在特定平台或环境下可用”的构建方案。

##### 3.4.2 继承预设

`inherits` 用于复用已有 preset 的设置 —— 常见于把“通用配置”作为基准，再在子 preset 中做小范围覆盖。要点：

- 继承仅在同一 preset 类型内发生（configurePresets、buildPresets、testPresets 各自继承各自的 preset）。
- 对于“映射/键值”类型字段（如 `cacheVariables`、`environment`），会合并键；相同的键以子 preset 或在 `inherits` 列表中靠后的父 preset 值覆盖。
- 对于标量字段（如 `generator`、`binaryDir`、`toolchainFile`），子 preset 会直接覆盖父 preset 的值。
- `inherits` 可为字符串或数组；数组表示按给定顺序合并（从左到右，后者覆盖前者）。

示例 — 基础复用与覆盖：

```json
{
  "name": "base-debug",
  "cacheVariables": {
    "CMAKE_BUILD_TYPE": "Debug",
    "MY_FEATURE": "ON"
  }
},
{
  "name": "debug-clang",
  "inherits": "base-debug",
  "cacheVariables": {
    "CMAKE_CXX_COMPILER": "clang++",
    "MY_FEATURE": "OFF"   /* 覆盖 base-debug 中的 MY_FEATURE */
  }
}
```

示例 — 多重继承（合并规则）：

```json
{
  "name": "common",
  "cacheVariables": { "LOG_LEVEL": "info", "USE_SSE": "ON" }
},
{
  "name": "linux-tweaks",
  "cacheVariables": { "USE_SSE": "OFF", "PLATFORM": "linux" }
},
{
  "name": "debug-linux",
  "inherits": ["common", "linux-tweaks"],
  "cacheVariables": { "CMAKE_BUILD_TYPE": "Debug" }
}
```

`inherits` 是 Preset 很重要的能力。它让你先定义“共性”，再定义“差异”，从而避免大量重复配置。

##### 3.4.3 用户级预设

除了项目级的 `CMakePresets.json`，还可以创建用户级的 `CMakeUserPresets.json`：

```json
{
  "version": 3,
  "configurePresets": [
    {
      "name": "my-dev",
      "inherits": "debug",
      "displayName": "My Development Setup",
      "cacheVariables": {
        "CMAKE_PREFIX_PATH": "/home/user/local"
      },
      "environment": {
        "CUSTOM_DEV_PATH": "/home/user/tools"
      }
    }
  ]
}
```

通常可以这样理解两类文件的分工：

- `CMakePresets.json`：项目级配置，团队共享，应该提交到版本库；
- `CMakeUserPresets.json`：用户级配置，保存个人路径、私有工具链、本地实验项，通常不提交。

这样既能保证团队统一，又能保留个人环境差异。

### 4. 怎么用：一个最常见的落地方式

对于普通项目，一个非常实用的组织方式是：

1. 先定义一个公共的基础 preset；
2. 再派生出 `debug`、`release`；
3. 如果需要，再继续派生出 `clang-debug`、`gcc-debug`、`asan-debug` 等变体。

例如：

```json
{
  "version": 3,
  "configurePresets": [
    {
      "name": "base",
      "generator": "Ninja",
      "binaryDir": "${sourceDir}/build/${presetName}",
      "cacheVariables": {
        "CMAKE_CXX_STANDARD": "20",
        "CMAKE_EXPORT_COMPILE_COMMANDS": "ON"
      }
    },
    {
      "name": "debug",
      "inherits": "base",
      "cacheVariables": {
        "CMAKE_BUILD_TYPE": "Debug"
      }
    },
    {
      "name": "release",
      "inherits": "base",
      "cacheVariables": {
        "CMAKE_BUILD_TYPE": "Release"
      }
    }
  ],
  "buildPresets": [
    {
      "name": "debug",
      "configurePreset": "debug",
      "jobs": 8
    },
    {
      "name": "release",
      "configurePreset": "release",
      "jobs": 8
    }
  ]
}
```

使用时就很直接：

```bash
cmake --preset debug
cmake --build --preset debug

cmake --preset release
cmake --build --preset release
```

这就是 Preset 最直观的使用方式：**先定义好几种构建方案，再通过名字去选择它们。**

### 5. 小结

CMake Presets 的核心价值，不在于替代几条命令，而在于把“如何构建这个项目”正式沉淀下来：

- 有统一入口；
- 有明确命名；
- 可继承、可复用；
- 可被命令行、IDE、CI 共同消费；
- 可进入版本管理，成为工程的一部分。

一句话概括：**`CMakePresets.json` 不是单纯的命令缩写，而是把项目的构建规则配置化、标准化、团队化。**
