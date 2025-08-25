#include "ptx_analyzer.h"
#include <iostream>
#include <map>
#include <sstream>

void printUsage(const char* progName) {
    std::cout << "Usage: " << progName << " <ptx_file> [runtime_params]" << std::endl;
    std::cout << "Runtime parameters format: param_name=value [param_name=value ...]" << std::endl;
    std::cout << "Example: " << progName << " test.ptx base_a=0x1000000 base_b=0x2000000 base_c=0x3000000 gridDim.x=4 blockDim.x=256" << std::endl;
}

std::map<std::string, long long> parseRuntimeParams(int argc, char* argv[], int startIdx) {
    std::map<std::string, long long> params;
    
    for (int i = startIdx; i < argc; i++) {
        std::string arg = argv[i];
        size_t eqPos = arg.find('=');
        if (eqPos != std::string::npos) {
            std::string name = arg.substr(0, eqPos);
            std::string valueStr = arg.substr(eqPos + 1);
            
            long long value;
            if (valueStr.substr(0, 2) == "0x" || valueStr.substr(0, 2) == "0X") {
                // 十六进制
                value = std::stoll(valueStr, nullptr, 16);
            } else {
                // 十进制
                value = std::stoll(valueStr);
            }
            params[name] = value;
        }
    }
    
    return params;
}

int main(int argc, char* argv[]) {
    if (argc < 2) {
        printUsage(argv[0]);
        return 1;
    }
    
    std::string ptxFile = argv[1];
    std::map<std::string, long long> runtimeParams = parseRuntimeParams(argc, argv, 2);
    
    std::cout << "=== PTX Address Range Analyzer ===" << std::endl;
    std::cout << "Analyzing file: " << ptxFile << std::endl;
    
    if (!runtimeParams.empty()) {
        std::cout << "Runtime parameters:" << std::endl;
        for (const auto& param : runtimeParams) {
            std::cout << "  " << param.first << " = 0x" << std::hex << param.second << std::dec << std::endl;
        }
    }
    std::cout << std::endl;
    
    PTXAnalyzer analyzer;
    
    // 分析PTX文件
    AddressRangeSet rangeSet = analyzer.analyze(ptxFile);
    
    // 打印分析信息
    analyzer.printAnalysisInfo();
    
    std::cout << "\n=== Address Range Analysis Results ===" << std::endl;
    
    // 打印符号表达式结果
    std::cout << rangeSet.toString() << std::endl;
    
    // 如果有运行时参数，也打印数值结果
    if (!runtimeParams.empty()) {
        std::cout << rangeSet.toStringWithValues(runtimeParams) << std::endl;
    }
    
    // 对于vector add程序的具体分析
    std::cout << "=== Vector Add Specific Analysis ===" << std::endl;
    std::cout << "For the vector add kernel:" << std::endl;
    std::cout << "- Each thread processes one element" << std::endl;
    std::cout << "- Thread global index: blockIdx.x * blockDim.x + threadIdx.x" << std::endl;
    std::cout << "- Memory access pattern:" << std::endl;
    std::cout << "  * Array A: base_a + (blockIdx.x * blockDim.x + threadIdx.x) * 4" << std::endl;
    std::cout << "  * Array B: base_b + (blockIdx.x * blockDim.x + threadIdx.x) * 4" << std::endl;
    std::cout << "  * Array C: base_c + (blockIdx.x * blockDim.x + threadIdx.x) * 4" << std::endl;
    std::cout << std::endl;
    
    std::cout << "Expected address ranges for entire kernel execution:" << std::endl;
    std::cout << "- Array A: [base_a, base_a + gridDim.x * blockDim.x * 4)" << std::endl;
    std::cout << "- Array B: [base_b, base_b + gridDim.x * blockDim.x * 4)" << std::endl;
    std::cout << "- Array C: [base_c, base_c + gridDim.x * blockDim.x * 4)" << std::endl;
    std::cout << std::endl;
    
    // 如果有运行时参数，计算具体的地址范围
    if (runtimeParams.find("gridDim.x") != runtimeParams.end() &&
        runtimeParams.find("blockDim.x") != runtimeParams.end()) {
        
        long long gridDim = runtimeParams["gridDim.x"];
        long long blockDim = runtimeParams["blockDim.x"];
        long long totalThreads = gridDim * blockDim;
        long long totalBytes = totalThreads * 4; // 4 bytes per float
        
        std::cout << "=== Kernel Address Range Summary ===" << std::endl;
        std::cout << "Thread configuration:" << std::endl;
        std::cout << "- gridDim.x = " << gridDim << ", blockDim.x = " << blockDim << std::endl;
        std::cout << "- Total threads: " << totalThreads << std::endl;
        std::cout << "- Thread index range: [0, " << (totalThreads - 1) << "]" << std::endl;
        std::cout << "- Total bytes per array: " << totalBytes << " (0x" << std::hex << totalBytes << std::dec << ")" << std::endl;
        std::cout << std::endl;
        
        // 查找kernel参数的具体值
        auto param0 = runtimeParams.find("_Z9vectorAddPfS_S_i_param_0");
        auto param1 = runtimeParams.find("_Z9vectorAddPfS_S_i_param_1");
        auto param2 = runtimeParams.find("_Z9vectorAddPfS_S_i_param_2");
        
        if (param0 != runtimeParams.end() && param1 != runtimeParams.end() && param2 != runtimeParams.end()) {
            std::cout << "Concrete kernel-wide address ranges:" << std::endl;
            std::cout << "- Array A: [0x" << std::hex << param0->second << ", 0x" << (param0->second + totalBytes) << ")" << std::dec;
            std::cout << " - " << totalBytes << " bytes" << std::endl;
            std::cout << "- Array B: [0x" << std::hex << param1->second << ", 0x" << (param1->second + totalBytes) << ")" << std::dec;
            std::cout << " - " << totalBytes << " bytes" << std::endl;
            std::cout << "- Array C: [0x" << std::hex << param2->second << ", 0x" << (param2->second + totalBytes) << ")" << std::dec;
            std::cout << " - " << totalBytes << " bytes" << std::endl;
        }
    }
    
    std::cout << "\nWhere:" << std::endl;
    std::cout << "- base_a, base_b, base_c are the kernel parameters (pointer addresses)" << std::endl;
    std::cout << "- gridDim.x * blockDim.x is the total number of threads" << std::endl;
    std::cout << "- 4 is the size of float in bytes" << std::endl;
    
    return 0;
}