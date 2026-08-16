## cmake 那些事儿

Here is a personal C++ Make project template. This template uses GoogleTest for unit testing and Benchmark for performance testing. There are cmake-related documents in docs, which help cmake learn and understand. English Version is not provided yet.

This project template has not been extensively tested on multiple platforms. If you encounter any problems during use, please raise an issue.

conan install . --build=missing -s build_type=Debug -of=.
cmake --preset linux-ninja
cmake --build --preset linux-ninja

### Windows + Ninja + Visual Studio

1. 先生成 Conan 依赖与工具链：

	conan.exe install . --build=missing -s build_type=Debug -nr -of=build/windows-ninja -c tools.cmake.cmaketoolchain:generator=Ninja -c tools.cmake.cmaketoolchain:user_presets= -c tools.build:compiler_executables={'c':'clang-cl.exe','cpp':'clang-cl.exe'}

2. 在 Visual Studio 中直接打开项目根目录。
3. 选择 `windows-ninja` 作为 Configure Preset。
4. 配置完成后直接生成并运行即可。

说明：

- `linux-ninja` 预设不需要修改，仍然使用原来的 Linux 路径与工具链。
- `windows-ninja` 会使用 `build/windows-ninja/build/Debug/generators` 下的 Conan 结果，避免覆盖 Linux 侧的生成结果。
- 当前这台 Windows 机器上的 `cl.exe` 生成的 `.obj` 无法被 `link.exe` 正常消费，所以 Windows 侧通过专用包装工具链强制使用 `clang-cl.exe` 的 MSVC 前端语义；这样仍可在 Visual Studio 的 CMake/Ninja 工作流中运行。