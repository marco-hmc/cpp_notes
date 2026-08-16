conan install . --build=missing -s build_type=Debug

## cmake 那些事儿

Here is a personal C++ Make project template. This template uses GoogleTest for unit testing and Benchmark for performance testing. There are cmake-related documents in docs, which help cmake learn and understand. English Version is not provided yet.

This project template has not been extensively tested on multiple platforms. If you encounter any problems during use, please raise an issue.

---

## 如何开始构建

前置条件

- CMake（建议 3.16+）
- C++17 编译器：GCC/Clang/MSVC
- Git
- 可选：Ninja（更快的构建）

通用步骤

1. 准备源码

- 克隆或下载本仓库源码（例如：git clone <your-repo-url>）

2. 配置与构建

- Linux/macOS
  - cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
  - cmake --build build -j
- Windows（MSVC）
  - cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DCMAKE_BUILD_TYPE=Release
  - cmake --build build --config Release
- Windows（MinGW/Ninja）
  - cmake -S . -B build -G "Ninja" -DCMAKE_BUILD_TYPE=Release
  - cmake --build build -j

3. 运行单元测试

- 单配置生成器（Makefiles/Ninja 等）
  - ctest --test-dir build --output-on-failure
- 多配置生成器（Visual Studio/Xcode）
  - ctest --test-dir build -C Release --output-on-failure

4. 运行 Benchmark

- 在 build 目录中查找包含 benchmark/bench 命名的可执行文件并运行，例如：
  - Linux/macOS: ./build/benchmarks/your_benchmark
  - Windows: .\build\benchmarks\your_benchmark.exe
- 常用参数：--benchmark_min_time=0.5s --benchmark_filter=<regex>

可选

- 安装产物：cmake --install build --prefix out
- 选择构建类型：-DCMAKE_BUILD_TYPE=Debug/RelWithDebInfo/Release

备注

- 首次配置会通过 CMake 自动下载并构建 GoogleTest 与 Google Benchmark（需联网）。
- 若网络受限，请配置代理或预先缓存依赖。
- VS Code 用户可安装 CMake Tools 插件，使用“配置/构建/测试”按钮完成上述流程。
