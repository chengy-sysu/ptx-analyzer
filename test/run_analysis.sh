#!/bin/bash

echo "=== PTX Address Range Analyzer Demo ==="
echo

# 编译分析器
echo "1. Building the analyzer..."
cd "$(dirname "$0")/.."
make clean && make
echo

# 编译测试程序
echo "2. Compiling test CUDA program..."
cd test
nvcc -ptx vector_add.cu -o vector_add.ptx
echo

# 运行符号分析
echo "3. Running symbolic analysis..."
echo "Command: ../bin/ptx-addr-analyzer vector_add.ptx"
echo "----------------------------------------"
../bin/ptx-addr-analyzer vector_add.ptx
echo

# 运行带参数的完整分析
echo "4. Running analysis with runtime parameters..."
echo "Command: ../bin/ptx-addr-analyzer vector_add.ptx gridDim.x=4 blockDim.x=256 ..."
echo "----------------------------------------"
../bin/ptx-addr-analyzer vector_add.ptx \
    gridDim.x=4 \
    blockDim.x=256 \
    _Z9vectorAddPfS_S_i_param_0=0x1000000 \
    _Z9vectorAddPfS_S_i_param_1=0x2000000 \
    _Z9vectorAddPfS_S_i_param_2=0x3000000

echo
echo "=== Analysis Complete ==="