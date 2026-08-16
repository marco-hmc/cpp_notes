#!/usr/bin/env bash
# 安装 Google Benchmark：优先 apt，失败则源码编译安装
# （源码编译流程参照 3_handbook_parallel_programming/pre-install.sh）
# 用法：bash pre-install.sh（需要 sudo 权限，会提示输入密码）
set -euo pipefail

if sudo apt install -y libbenchmark-dev; then
    echo "OK: apt 安装 libbenchmark-dev 完成"
else
    echo "apt 安装失败，改为源码编译安装..."
    mkdir -p tmp/benchmark-src
    cd tmp/benchmark-src
    if [ ! -d benchmark ]; then
        git clone https://github.com/google/benchmark.git
    fi
    if [ ! -d benchmark/googletest ]; then
        git clone https://github.com/google/googletest.git benchmark/googletest
    fi
    cmake -DCMAKE_BUILD_TYPE=Release -DBENCHMARK_ENABLE_GTEST_TESTS=OFF \
        -S benchmark -B benchmark/build
    cmake --build benchmark/build -j"$(nproc)"
    sudo cmake --install benchmark/build
    sudo ldconfig  # 更新共享库缓存
fi

# 验证
if ls /usr/lib/x86_64-linux-gnu/cmake/benchmark/benchmarkConfig.cmake \
    /usr/local/lib/cmake/benchmark/benchmarkConfig.cmake >/dev/null 2>&1; then
    echo "OK: benchmarkConfig.cmake 已就位，可执行 cmake 配置"
else
    echo "WARN: 未找到 benchmarkConfig.cmake，请检查安装"
fi
