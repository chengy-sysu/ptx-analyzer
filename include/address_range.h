#ifndef ADDRESS_RANGE_H
#define ADDRESS_RANGE_H

#include <string>
#include <vector>
#include <map>
#include <memory>

// 地址表达式的基类
class AddressExpression {
public:
    virtual ~AddressExpression() = default;
    virtual std::string toString() const = 0;
    virtual std::shared_ptr<AddressExpression> clone() const = 0;
};

// 常量表达式
class ConstantExpression : public AddressExpression {
private:
    long long value;
public:
    ConstantExpression(long long val) : value(val) {}
    std::string toString() const override {
        return std::to_string(value);
    }
    std::shared_ptr<AddressExpression> clone() const override {
        return std::make_shared<ConstantExpression>(value);
    }
    long long getValue() const { return value; }
};

// 参数表达式 (kernel参数、gridSize、blockSize等)
class ParameterExpression : public AddressExpression {
private:
    std::string paramName;
public:
    ParameterExpression(const std::string& name) : paramName(name) {}
    std::string toString() const override {
        return paramName;
    }
    std::shared_ptr<AddressExpression> clone() const override {
        return std::make_shared<ParameterExpression>(paramName);
    }
    const std::string& getName() const { return paramName; }
};

// 二元运算表达式
class BinaryExpression : public AddressExpression {
public:
    enum Operator { ADD, SUB, MUL, DIV };
private:
    std::shared_ptr<AddressExpression> left;
    std::shared_ptr<AddressExpression> right;
    Operator op;
public:
    BinaryExpression(std::shared_ptr<AddressExpression> l, 
                    std::shared_ptr<AddressExpression> r, 
                    Operator operation) 
        : left(l), right(r), op(operation) {}
    
    std::string toString() const override {
        std::string opStr;
        switch(op) {
            case ADD: opStr = " + "; break;
            case SUB: opStr = " - "; break;
            case MUL: opStr = " * "; break;
            case DIV: opStr = " / "; break;
        }
        return "(" + left->toString() + opStr + right->toString() + ")";
    }
    
    std::shared_ptr<AddressExpression> clone() const override {
        return std::make_shared<BinaryExpression>(left->clone(), right->clone(), op);
    }
    
    std::shared_ptr<AddressExpression> getLeft() const { return left; }
    std::shared_ptr<AddressExpression> getRight() const { return right; }
    Operator getOperator() const { return op; }
};

// 地址范围：[start, end)
class AddressRange {
private:
    std::shared_ptr<AddressExpression> startAddr;
    std::shared_ptr<AddressExpression> endAddr;
    std::string description; // 描述这个范围的来源
    
public:
    AddressRange(std::shared_ptr<AddressExpression> start,
                std::shared_ptr<AddressExpression> end,
                const std::string& desc = "")
        : startAddr(start), endAddr(end), description(desc) {}
    
    std::string toString() const {
        return "[" + startAddr->toString() + ", " + endAddr->toString() + ") - " + description;
    }
    
    std::shared_ptr<AddressExpression> getStart() const { return startAddr; }
    std::shared_ptr<AddressExpression> getEnd() const { return endAddr; }
    const std::string& getDescription() const { return description; }
};

// 前向声明
long long evaluateExpression(std::shared_ptr<AddressExpression> expr, 
                            const std::map<std::string, long long>& paramValues);

// 地址范围集合
class AddressRangeSet {
private:
    std::vector<AddressRange> ranges;
    
public:
    void addRange(const AddressRange& range) {
        ranges.push_back(range);
    }
    
    const std::vector<AddressRange>& getRanges() const {
        return ranges;
    }
    
    std::string toString() const {
        std::string result = "Address Range Set:\n";
        for (const auto& range : ranges) {
            result += "  " + range.toString() + "\n";
        }
        return result;
    }
    
    // 计算具体数值范围
    std::string toStringWithValues(const std::map<std::string, long long>& paramValues) const {
        std::string result = "Address Range Set (with concrete values):\n";
        for (const auto& range : ranges) {
            long long startVal = evaluateExpression(range.getStart(), paramValues);
            long long endVal = evaluateExpression(range.getEnd(), paramValues);
            result += "  [0x" + std::to_string(startVal) + ", 0x" + std::to_string(endVal) + 
                     ") - " + range.getDescription() + "\n";
            result += "    Symbolic: " + range.toString() + "\n";
        }
        return result;
    }
    
    size_t size() const { return ranges.size(); }
};

// 内存访问信息
struct MemoryAccess {
    enum Type { LOAD, STORE };
    Type type;
    std::shared_ptr<AddressExpression> address;
    int elementSize; // 访问的数据大小（字节）
    std::string instruction; // 原始PTX指令
    
    MemoryAccess(Type t, std::shared_ptr<AddressExpression> addr, 
                int size, const std::string& instr)
        : type(t), address(addr), elementSize(size), instruction(instr) {}
};

#endif // ADDRESS_RANGE_H