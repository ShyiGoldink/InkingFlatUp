#pragma once

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

// JSON 解析工具：零异常、带行列号、重复键报错，只依赖标准库
namespace inking_json {

// 一个值在源文本里的位置，1 起，0 表示没有来源
struct SourceLocation {
    int line = 0;
    int column = 0;
};

// 解析出来的 JSON 值，一个类型装六种形态
struct Value {
    enum class Kind { Null, Bool, Number, String, Array, Object };

    Kind kind = Kind::Null;
    SourceLocation where{};
    // 来源文件，跨文件合并时填
    std::string file;
    bool boolean = false;
    double number = 0.0;
    std::string text;
    // 数组元素
    std::vector<Value> items;
    // 对象字段，保序，查字段线性扫
    std::vector<std::pair<std::string, Value>> fields;

    bool IsNull() const noexcept { return kind == Kind::Null; }
    bool IsBool() const noexcept { return kind == Kind::Bool; }
    bool IsNumber() const noexcept { return kind == Kind::Number; }
    bool IsString() const noexcept { return kind == Kind::String; }
    bool IsArray() const noexcept { return kind == Kind::Array; }
    bool IsObject() const noexcept { return kind == Kind::Object; }

    // 对象里找字段，没有返回 nullptr
    const Value* Find(const std::string& key) const;
    // 数组里取第 index 项，越界返回 nullptr
    const Value* At(std::size_t index) const;
    // 类型名，报错文案用
    const char* KindName() const;
};

// 解析结果，失败时 error 带行列号
struct Result {
    bool ok = false;
    Value value;
    std::string error;
};

// 解析一段 JSON 文本，严格模式，开头的 UTF-8 BOM 会去掉
Result Parse(const std::string& text);

// 取字符串，不存在或类型不对给 fallback
std::string ReadString(const Value& object, const std::string& key,
                       const std::string& fallback);

// 取数字，不存在或类型不对给 fallback
double ReadNumber(const Value& object, const std::string& key, double fallback);

// 取布尔，不存在或类型不对给 fallback
bool ReadBool(const Value& object, const std::string& key, bool fallback);

// JSON 字符串转义，引号、反斜杠与控制字符转义，中文原样输出
std::string Escape(const std::string& text);

}  // namespace inking_json
