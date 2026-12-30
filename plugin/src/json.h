#pragma once
// Minimal JSON value + parser + serializer. RFC 8259 subset: objects, arrays,
// strings (with \u escapes and surrogate pairs), numbers, booleans, null.
#include <string>
#include <utility>
#include <vector>

namespace xpmcp {
namespace json {

enum class Type { Null, Bool, Number, String, Array, Object };

class Value {
public:
    Type type = Type::Null;
    bool boolean = false;
    double number = 0.0;
    std::string string;
    std::vector<Value> array;
    std::vector<std::pair<std::string, Value>> members;

    static Value makeNumber(double v);
    static Value makeInt(long long v);
    static Value makeString(std::string v);
    static Value makeBool(bool v);
    static Value makeObject();
    static Value makeArray();

    bool isNull() const { return type == Type::Null; }
    bool isBool() const { return type == Type::Bool; }
    bool isNumber() const { return type == Type::Number; }
    bool isString() const { return type == Type::String; }
    bool isArray() const { return type == Type::Array; }
    bool isObject() const { return type == Type::Object; }

    // Returns nullptr when the key is absent.
    const Value* find(const std::string& key) const;
    // Returns a Null value when the key is absent.
    const Value& at(const std::string& key) const;
    void set(const std::string& key, Value v);
    void push(Value v);

    double numOr(double def) const;
    long long intOr(long long def) const;
    bool boolOr(bool def) const;
    std::string strOr(const std::string& def) const;
};

// On failure returns a Null value and fills *error (when non-null).
Value parse(const std::string& text, std::string* error = nullptr);
// Compact serialization. Non-finite numbers serialize as 0.
std::string dump(const Value& v);

} // namespace json
} // namespace xpmcp
