#include "ptx_analyzer.h"
#include <fstream>
#include <sstream>
#include <regex>
#include <iostream>
#include <algorithm>

// 实现表达式求值函数
long long evaluateExpression(std::shared_ptr<AddressExpression> expr, 
                            const std::map<std::string, long long>& paramValues) {
    if (auto constExpr = std::dynamic_pointer_cast<ConstantExpression>(expr)) {
        return constExpr->getValue();
    } else if (auto paramExpr = std::dynamic_pointer_cast<ParameterExpression>(expr)) {
        auto it = paramValues.find(paramExpr->getName());
        if (it != paramValues.end()) {
            return it->second;
        } else {
            std::cerr << "Warning: Parameter " << paramExpr->getName() << " not found in values" << std::endl;
            return 0;
        }
    } else if (auto binExpr = std::dynamic_pointer_cast<BinaryExpression>(expr)) {
        long long leftVal = evaluateExpression(binExpr->getLeft(), paramValues);
        long long rightVal = evaluateExpression(binExpr->getRight(), paramValues);
        
        switch (binExpr->getOperator()) {
            case BinaryExpression::ADD: return leftVal + rightVal;
            case BinaryExpression::SUB: return leftVal - rightVal;
            case BinaryExpression::MUL: return leftVal * rightVal;
            case BinaryExpression::DIV: return rightVal != 0 ? leftVal / rightVal : 0;
        }
    }
    return 0;
}

// 辅助函数实现
std::shared_ptr<AddressExpression> createConstant(long long value) {
    return std::make_shared<ConstantExpression>(value);
}

std::shared_ptr<AddressExpression> createParameter(const std::string& name) {
    return std::make_shared<ParameterExpression>(name);
}

std::shared_ptr<AddressExpression> createBinaryOp(
    std::shared_ptr<AddressExpression> left,
    std::shared_ptr<AddressExpression> right,
    BinaryExpression::Operator op) {
    return std::make_shared<BinaryExpression>(left, right, op);
}

// PTXAnalyzer实现
AddressRangeSet PTXAnalyzer::analyze(const std::string& ptxFilename) {
    AddressRangeSet rangeSet;
    
    if (!parsePTXFile(ptxFilename)) {
        std::cerr << "Failed to parse PTX file: " << ptxFilename << std::endl;
        return rangeSet;
    }
    
    // 分析寄存器值和线程索引
    analyzeRegisterValues();
    buildThreadIndexExpressions();
    
    // 分析内存访问
    auto memoryAccesses = analyzeMemoryAccesses();
    
    // 为每个内存访问计算地址范围
    for (const auto& access : memoryAccesses) {
        // 添加单线程地址范围
        AddressRange singleThreadRange = calculateAddressRange(access);
        rangeSet.addRange(singleThreadRange);
        
        // 添加整个kernel的地址范围
        AddressRange kernelRange = calculateKernelAddressRange(access);
        rangeSet.addRange(kernelRange);
    }
    
    return rangeSet;
}

bool PTXAnalyzer::parsePTXFile(const std::string& filename) {
    std::ifstream file(filename);
    if (!file.is_open()) {
        return false;
    }
    
    std::string content((std::istreambuf_iterator<char>(file)),
                       std::istreambuf_iterator<char>());
    file.close();
    
    parseKernelParameters(content);
    parseInstructions(content);
    
    return true;
}

void PTXAnalyzer::parseKernelParameters(const std::string& ptxContent) {
    // 解析kernel参数的正则表达式
    std::regex paramRegex(R"(\.param\s+(\.\w+)\s+(\w+))");
    std::sregex_iterator iter(ptxContent.begin(), ptxContent.end(), paramRegex);
    std::sregex_iterator end;
    
    for (; iter != end; ++iter) {
        std::string type = (*iter)[1].str();
        std::string name = (*iter)[2].str();
        bool isPointer = (type == ".u64"); // 假设u64类型是指针
        
        kernelParams.emplace_back(name, type, isPointer);
    }
}

void PTXAnalyzer::parseInstructions(const std::string& ptxContent) {
    std::istringstream stream(ptxContent);
    std::string line;
    
    while (std::getline(stream, line)) {
        // 去除前后空白
        line.erase(0, line.find_first_not_of(" \t"));
        line.erase(line.find_last_not_of(" \t") + 1);
        
        if (line.empty() || line[0] == '/' || line[0] == '.' || line[0] == '{' || line[0] == '}') {
            continue;
        }
        
        PTXInstructionType type = PTXInstructionType::OTHER;
        
        if (line.find("ld.global") != std::string::npos) {
            type = PTXInstructionType::LD_GLOBAL;
        } else if (line.find("st.global") != std::string::npos) {
            type = PTXInstructionType::ST_GLOBAL;
        } else if (line.find("ld.param") != std::string::npos) {
            type = PTXInstructionType::LD_PARAM;
        }
        
        PTXInstruction instr(type, line);
        
        // 解析操作数
        size_t tabPos = line.find('\t');
        if (tabPos != std::string::npos) {
            std::string operandPart = line.substr(tabPos + 1);
            // 去掉分号
            size_t semicolonPos = operandPart.find(';');
            if (semicolonPos != std::string::npos) {
                operandPart = operandPart.substr(0, semicolonPos);
            }
            
            std::istringstream opStream(operandPart);
            std::string operand;
            
            while (std::getline(opStream, operand, ',')) {
                operand.erase(0, operand.find_first_not_of(" \t"));
                operand.erase(operand.find_last_not_of(" \t") + 1);
                if (!operand.empty()) {
                    instr.operands.push_back(operand);
                }
            }
        }
        
        // 提取数据类型
        std::regex typeRegex(R"(\.(f32|f64|u32|u64|s32|s64|b32|b64))");
        std::smatch match;
        if (std::regex_search(line, match, typeRegex)) {
            instr.dataType = match[1].str();
        }
        
        instructions.push_back(instr);
    }
}

void PTXAnalyzer::analyzeRegisterValues() {
    // 分析寄存器值的传播
    // 这里实现简化版本，主要关注线程索引计算
    // 需要多次遍历以处理依赖关系
    
    for (int pass = 0; pass < 3; pass++) {  // 多次遍历处理依赖
        for (const auto& instr : instructions) {
        if (instr.rawInstruction.find("ld.param.u64") != std::string::npos) {
            // 加载kernel参数
            if (instr.operands.size() >= 2) {
                std::string paramName = instr.operands[1];
                // 去掉方括号
                if (paramName.front() == '[' && paramName.back() == ']') {
                    paramName = paramName.substr(1, paramName.length() - 2);
                }
                registerValues[instr.operands[0]] = createParameter(paramName);
            }
        } else if (instr.rawInstruction.find("ld.param.u32") != std::string::npos) {
            // 加载kernel参数 (u32)
            if (instr.operands.size() >= 2) {
                std::string paramName = instr.operands[1];
                // 去掉方括号
                if (paramName.front() == '[' && paramName.back() == ']') {
                    paramName = paramName.substr(1, paramName.length() - 2);
                }
                registerValues[instr.operands[0]] = createParameter(paramName);
            }
        } else if (instr.rawInstruction.find("mov.u32") != std::string::npos) {
            if (instr.rawInstruction.find("%ctaid.x") != std::string::npos) {
                // blockIdx.x
                if (instr.operands.size() >= 2) {
                    registerValues[instr.operands[0]] = createParameter("blockIdx.x");
                }
            } else if (instr.rawInstruction.find("%ntid.x") != std::string::npos) {
                // blockDim.x
                if (instr.operands.size() >= 2) {
                    registerValues[instr.operands[0]] = createParameter("blockDim.x");
                }
            } else if (instr.rawInstruction.find("%tid.x") != std::string::npos) {
                // threadIdx.x
                if (instr.operands.size() >= 2) {
                    registerValues[instr.operands[0]] = createParameter("threadIdx.x");
                }
            }
        } else if (instr.rawInstruction.find("mad.lo.s32") != std::string::npos) {
            // 计算线程全局索引: blockIdx.x * blockDim.x + threadIdx.x
            if (instr.operands.size() >= 4) {
                auto reg1 = registerValues.find(instr.operands[1]);
                auto reg2 = registerValues.find(instr.operands[2]);
                auto reg3 = registerValues.find(instr.operands[3]);
                
                if (reg1 != registerValues.end() && reg2 != registerValues.end() && reg3 != registerValues.end()) {
                    auto mul = createBinaryOp(reg1->second, reg2->second, BinaryExpression::MUL);
                    auto result = createBinaryOp(mul, reg3->second, BinaryExpression::ADD);
                    registerValues[instr.operands[0]] = result;
                }
            }
        } else if (instr.rawInstruction.find("mul.wide.s32") != std::string::npos) {
            // 计算偏移量: idx * sizeof(type)
            if (instr.operands.size() >= 3) {
                auto idx = registerValues.find(instr.operands[1]);
                if (idx != registerValues.end()) {
                    long long multiplier = std::stoll(instr.operands[2]);
                    auto offset = createBinaryOp(idx->second, createConstant(multiplier),
                                                BinaryExpression::MUL);
                    registerValues[instr.operands[0]] = offset;
                }
            }
        } else if (instr.rawInstruction.find("cvta.to.global.u64") != std::string::npos) {
            // 转换地址到全局地址空间
            if (instr.operands.size() >= 2) {
                auto base = registerValues.find(instr.operands[1]);
                if (base != registerValues.end()) {
                    registerValues[instr.operands[0]] = base->second;
                }
            }
        } else if (instr.rawInstruction.find("add.s64") != std::string::npos) {
            // 地址计算: base + offset
            if (instr.operands.size() >= 3) {
                auto base = registerValues.find(instr.operands[1]);
                auto offset = registerValues.find(instr.operands[2]);
                
                if (base != registerValues.end() && offset != registerValues.end()) {
                    auto addr = createBinaryOp(base->second, offset->second,
                                             BinaryExpression::ADD);
                    registerValues[instr.operands[0]] = addr;
                }
            }
        }
        }
    }
}

void PTXAnalyzer::buildThreadIndexExpressions() {
    threadInfo.blockIdx = createParameter("blockIdx.x");
    threadInfo.blockDim = createParameter("blockDim.x");
    threadInfo.gridDim = createParameter("gridDim.x");
    
    // threadIdx = blockIdx.x * blockDim.x + threadIdx.x
    auto mul = createBinaryOp(threadInfo.blockIdx, threadInfo.blockDim, BinaryExpression::MUL);
    threadInfo.threadIdx = createBinaryOp(mul, createParameter("threadIdx.x"), BinaryExpression::ADD);
}

std::vector<MemoryAccess> PTXAnalyzer::analyzeMemoryAccesses() {
    std::vector<MemoryAccess> accesses;
    
    for (const auto& instr : instructions) {
        if (instr.type == PTXInstructionType::LD_GLOBAL) {
            // ld.global.f32 %f1, [%rd8]
            if (instr.operands.size() >= 2) {
                auto addr = parseAddressFromOperand(instr.operands[1]);
                if (addr) {
                    int size = getDataTypeSize(instr.dataType);
                    accesses.emplace_back(MemoryAccess::LOAD, addr, size, instr.rawInstruction);
                }
            }
        } else if (instr.type == PTXInstructionType::ST_GLOBAL) {
            // st.global.f32 [%rd10], %f3
            if (instr.operands.size() >= 2) {
                auto addr = parseAddressFromOperand(instr.operands[0]);
                if (addr) {
                    int size = getDataTypeSize(instr.dataType);
                    accesses.emplace_back(MemoryAccess::STORE, addr, size, instr.rawInstruction);
                }
            }
        }
    }
    
    return accesses;
}

std::shared_ptr<AddressExpression> PTXAnalyzer::parseAddressFromOperand(const std::string& operand) {
    // 解析 [%rd8] 格式的操作数
    if (operand.front() == '[' && operand.back() == ']') {
        std::string regName = operand.substr(1, operand.length() - 2);
        auto it = registerValues.find(regName);
        if (it != registerValues.end()) {
            return it->second;
        }
    }
    return nullptr;
}

AddressRange PTXAnalyzer::calculateAddressRange(const MemoryAccess& access) {
    // 对于单个线程的地址范围
    auto startAddr = access.address;
    auto endAddr = createBinaryOp(access.address, createConstant(access.elementSize),
                                 BinaryExpression::ADD);
    
    std::string desc = (access.type == MemoryAccess::LOAD ? "Load" : "Store") + 
                      std::string(" access from: ") + access.instruction;
    
    return AddressRange(startAddr, endAddr, desc);
}

// 计算整个kernel的地址范围
AddressRange PTXAnalyzer::calculateKernelAddressRange(const MemoryAccess& access) {
    // 分析地址表达式，提取基地址和偏移量
    // 假设地址格式为: base + (blockIdx.x * blockDim.x + threadIdx.x) * elementSize
    
    std::shared_ptr<AddressExpression> baseAddr = nullptr;
    std::shared_ptr<AddressExpression> minOffset = createConstant(0);
    std::shared_ptr<AddressExpression> maxOffset = nullptr;
    
    // 尝试从地址表达式中提取基地址
    if (auto binExpr = std::dynamic_pointer_cast<BinaryExpression>(access.address)) {
        if (binExpr->getOperator() == BinaryExpression::ADD) {
            // 检查是否是 base + offset 的形式
            auto left = binExpr->getLeft();
            auto right = binExpr->getRight();
            
            // 检查左边是否是参数（基地址）
            if (std::dynamic_pointer_cast<ParameterExpression>(left)) {
                baseAddr = left;
                // 右边应该是偏移量，计算最大偏移量
                // offset = (blockIdx.x * blockDim.x + threadIdx.x) * elementSize
                // 最大值 = (gridDim.x - 1) * blockDim.x + (blockDim.x - 1) * elementSize
                //        = (gridDim.x * blockDim.x - 1) * elementSize
                auto totalThreads = createBinaryOp(
                    createParameter("gridDim.x"), 
                    createParameter("blockDim.x"), 
                    BinaryExpression::MUL
                );
                auto maxThreadIdx = createBinaryOp(
                    totalThreads,
                    createConstant(1),
                    BinaryExpression::SUB
                );
                maxOffset = createBinaryOp(
                    maxThreadIdx,
                    createConstant(access.elementSize),
                    BinaryExpression::MUL
                );
            }
        }
    }
    
    if (baseAddr && maxOffset) {
        // 整个kernel的地址范围: [baseAddr, baseAddr + maxOffset + elementSize)
        auto startAddr = baseAddr;
        auto endAddr = createBinaryOp(
            createBinaryOp(baseAddr, maxOffset, BinaryExpression::ADD),
            createConstant(access.elementSize),
            BinaryExpression::ADD
        );
        
        std::string desc = "Kernel-wide " + 
                          (access.type == MemoryAccess::LOAD ? std::string("Load") : std::string("Store")) + 
                          " range from: " + access.instruction;
        
        return AddressRange(startAddr, endAddr, desc);
    }
    
    // 如果无法分析，返回单线程范围
    return calculateAddressRange(access);
}

int PTXAnalyzer::getDataTypeSize(const std::string& dataType) {
    if (dataType == "f32" || dataType == "u32" || dataType == "s32" || dataType == "b32") {
        return 4;
    } else if (dataType == "f64" || dataType == "u64" || dataType == "s64" || dataType == "b64") {
        return 8;
    } else if (dataType == "u16" || dataType == "s16") {
        return 2;
    } else if (dataType == "u8" || dataType == "s8") {
        return 1;
    }
    return 4; // 默认4字节
}

void PTXAnalyzer::setRuntimeParameters(const std::map<std::string, long long>& params) {
    // 这里可以设置运行时参数，用于具体数值计算
    // 当前版本保持符号化表达式
}

void PTXAnalyzer::printAnalysisInfo() const {
    std::cout << "=== PTX Analysis Info ===" << std::endl;
    
    std::cout << "Kernel Parameters:" << std::endl;
    for (const auto& param : kernelParams) {
        std::cout << "  " << param.type << " " << param.name 
                  << (param.isPointer ? " (pointer)" : "") << std::endl;
    }
    
    std::cout << "\nMemory Access Instructions:" << std::endl;
    for (const auto& instr : instructions) {
        if (instr.type == PTXInstructionType::LD_GLOBAL || 
            instr.type == PTXInstructionType::ST_GLOBAL) {
            std::cout << "  " << instr.rawInstruction << std::endl;
        }
    }
    
    std::cout << "\nRegister Values:" << std::endl;
    for (const auto& pair : registerValues) {
        std::cout << "  " << pair.first << " = " << pair.second->toString() << std::endl;
    }
    
    std::cout << "\nAll Instructions:" << std::endl;
    for (const auto& instr : instructions) {
        std::cout << "  " << instr.rawInstruction << std::endl;
    }
}