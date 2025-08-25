#ifndef PTX_ANALYZER_H
#define PTX_ANALYZER_H

#include "address_range.h"
#include <string>
#include <vector>
#include <map>
#include <memory>

// PTX指令类型
enum class PTXInstructionType {
    LD_GLOBAL,
    ST_GLOBAL,
    LD_PARAM,
    OTHER
};

// PTX指令信息
struct PTXInstruction {
    PTXInstructionType type;
    std::string rawInstruction;
    std::vector<std::string> operands;
    std::string dataType; // .f32, .u64等
    
    PTXInstruction(PTXInstructionType t, const std::string& raw)
        : type(t), rawInstruction(raw) {}
};

// 线程索引计算信息
struct ThreadIndexInfo {
    std::shared_ptr<AddressExpression> threadIdx; // blockIdx.x * blockDim.x + threadIdx.x
    std::shared_ptr<AddressExpression> blockIdx;  // blockIdx.x
    std::shared_ptr<AddressExpression> blockDim;  // blockDim.x
    std::shared_ptr<AddressExpression> gridDim;   // gridDim.x
};

// Kernel参数信息
struct KernelParameter {
    std::string name;
    std::string type; // .u64, .u32等
    bool isPointer;
    
    KernelParameter(const std::string& n, const std::string& t, bool ptr = false)
        : name(n), type(t), isPointer(ptr) {}
};

// PTX分析器主类
class PTXAnalyzer {
private:
    std::vector<PTXInstruction> instructions;
    std::vector<KernelParameter> kernelParams;
    std::map<std::string, std::shared_ptr<AddressExpression>> registerValues;
    ThreadIndexInfo threadInfo;
    
    // 解析PTX文件
    bool parsePTXFile(const std::string& filename);
    
    // 解析kernel参数
    void parseKernelParameters(const std::string& ptxContent);
    
    // 解析指令
    void parseInstructions(const std::string& ptxContent);
    
    // 分析寄存器值
    void analyzeRegisterValues();
    
    // 构建线程索引表达式
    void buildThreadIndexExpressions();
    
    // 分析内存访问指令
    std::vector<MemoryAccess> analyzeMemoryAccesses();
    
    // 从操作数解析地址表达式
    std::shared_ptr<AddressExpression> parseAddressFromOperand(const std::string& operand);
    
    // 计算地址范围
    AddressRange calculateAddressRange(const MemoryAccess& access);
    
    // 计算整个kernel的地址范围
    AddressRange calculateKernelAddressRange(const MemoryAccess& access);
    
    // 获取数据类型大小
    int getDataTypeSize(const std::string& dataType);
    
public:
    PTXAnalyzer() = default;
    
    // 分析PTX文件，返回地址范围集合
    AddressRangeSet analyze(const std::string& ptxFilename);
    
    // 设置运行时参数（gridSize, blockSize等）
    void setRuntimeParameters(const std::map<std::string, long long>& params);
    
    // 获取解析的指令
    const std::vector<PTXInstruction>& getInstructions() const { return instructions; }
    
    // 获取kernel参数
    const std::vector<KernelParameter>& getKernelParameters() const { return kernelParams; }
    
    // 打印分析信息
    void printAnalysisInfo() const;
};

// 辅助函数：创建表达式
std::shared_ptr<AddressExpression> createConstant(long long value);
std::shared_ptr<AddressExpression> createParameter(const std::string& name);
std::shared_ptr<AddressExpression> createBinaryOp(
    std::shared_ptr<AddressExpression> left,
    std::shared_ptr<AddressExpression> right,
    BinaryExpression::Operator op);

#endif // PTX_ANALYZER_H