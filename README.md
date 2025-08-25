# PTX Address Range Analyzer

一个用于分析PTX程序中ld和st指令显存地址范围的静态分析工具。

## 项目概述

本项目实现了一个PTX静态分析器，能够：
- 分析PTX程序的ld和st指令会读写显存的地址范围
- 复用PTX-EMU的antlr代码进行词法分析和语法分析
- 计算整个kernel的所有线程涉及的ld/st读写显存地址的并集
- 支持含参表达式，参数包括kernel参数中的地址、gridSize和blockSize
- 既能输出符号表达式，也能在给定运行时参数时计算具体数值

## 项目结构

```
ptx-addr-analyzer/
├── antlr/                  # ANTLR语法文件
│   ├── ptxLexer.g4
│   └── ptxParser.g4
├── include/                # 头文件
│   ├── address_range.h     # 地址范围数据结构
│   └── ptx_analyzer.h      # PTX分析器接口
├── src/                    # 源代码
│   ├── main.cpp           # 主程序
│   └── ptx_analyzer.cpp   # PTX分析器实现
├── test/                   # 测试文件
│   ├── vector_add.cu      # 测试用的CUDA程序
│   └── vector_add.ptx     # 编译生成的PTX代码
├── Makefile               # 构建文件
└── README.md              # 本文件
```

## 核心功能

### 1. 地址表达式系统
- **ConstantExpression**: 常量表达式
- **ParameterExpression**: 参数表达式（kernel参数、gridSize、blockSize等）
- **BinaryExpression**: 二元运算表达式（加、减、乘、除）

### 2. 地址范围分析
- **AddressRange**: 表示地址范围 [start, end)
- **AddressRangeSet**: 地址范围集合，支持符号和数值两种输出格式
- **MemoryAccess**: 内存访问信息（Load/Store类型、地址、大小等）

### 3. PTX指令分析
- 解析kernel参数
- 追踪寄存器值传播
- 分析线程索引计算
- 识别内存访问指令
- 计算地址范围

## 编译和使用

### 编译
```bash
cd ptx-addr-analyzer
make
```

### 使用方法

#### 基本用法（仅符号分析）
```bash
./bin/ptx-addr-analyzer <ptx_file>
```

#### 带运行时参数（符号+数值分析）
```bash
./bin/ptx-addr-analyzer <ptx_file> [param_name=value ...]
```

### 示例

#### 1. 编译测试程序
```bash
cd test
nvcc -ptx vector_add.cu -o vector_add.ptx
```

#### 2. 符号分析
```bash
./bin/ptx-addr-analyzer test/vector_add.ptx
```

#### 3. 带运行时参数的完整分析
```bash
./bin/ptx-addr-analyzer test/vector_add.ptx \
    _Z9vectorAddPfS_S_i_param_0=0x1000000 \
    _Z9vectorAddPfS_S_i_param_1=0x2000000 \
    _Z9vectorAddPfS_S_i_param_2=0x3000000 \
    gridDim.x=4 \
    blockDim.x=256
```

## 分析结果示例

### Vector Add程序分析结果

对于简单的vector add程序：
```cuda
__global__ void vectorAdd(float* a, float* b, float* c, int n) {
    int idx = blockIdx.x * blockDim.x + threadIdx.x;
    if (idx < n) {
        c[idx] = a[idx] + b[idx];
    }
}
```

#### 符号表达式结果：
```
Address Range Set:
  [(_Z9vectorAddPfS_S_i_param_1 + (((blockIdx.x * blockDim.x) + threadIdx.x) * 4)), 
   ((_Z9vectorAddPfS_S_i_param_1 + (((blockIdx.x * blockDim.x) + threadIdx.x) * 4)) + 4)) 
   - Load access from: ld.global.f32 %f1, [%rd8];
   
  [(_Z9vectorAddPfS_S_i_param_0 + (((blockIdx.x * blockDim.x) + threadIdx.x) * 4)), 
   ((_Z9vectorAddPfS_S_i_param_0 + (((blockIdx.x * blockDim.x) + threadIdx.x) * 4)) + 4)) 
   - Load access from: ld.global.f32 %f2, [%rd6];
   
  [(_Z9vectorAddPfS_S_i_param_2 + (((blockIdx.x * blockDim.x) + threadIdx.x) * 4)), 
   ((_Z9vectorAddPfS_S_i_param_2 + (((blockIdx.x * blockDim.x) + threadIdx.x) * 4)) + 4)) 
   - Store access from: st.global.f32 [%rd10], %f3;
```

#### 整个kernel的预期地址范围：
- **Array A**: [base_a, base_a + gridDim.x * blockDim.x * 4)
- **Array B**: [base_b, base_b + gridDim.x * blockDim.x * 4)  
- **Array C**: [base_c, base_c + gridDim.x * blockDim.x * 4)

其中：
- base_a, base_b, base_c 是kernel参数（指针地址）
- gridDim.x * blockDim.x 是总线程数
- 4 是float类型的字节大小

#### 具体数值结果（gridDim.x=4, blockDim.x=256）：
- 总线程数：1024
- 每个数组总字节数：4096
- **Array A**: [0x1000000, 0x1001000)
- **Array B**: [0x2000000, 0x2001000)
- **Array C**: [0x3000000, 0x3001000)

## 技术特点

1. **符号化分析**: 支持含参数的符号表达式，不依赖具体数值
2. **多遍分析**: 通过多次遍历处理寄存器值的依赖关系
3. **完整追踪**: 从kernel参数到最终内存访问地址的完整计算链
4. **灵活输出**: 既支持符号表达式也支持具体数值计算
5. **可扩展性**: 基于PTX-EMU的antlr语法，易于扩展支持更多指令

## 限制和假设

1. 目前主要针对简单的内存访问模式（如vector add）
2. 假设地址计算是线性的，不处理复杂的间接寻址
3. 不处理条件分支对地址范围的影响
4. 假设所有线程都会执行内存访问指令