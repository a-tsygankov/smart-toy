// A small JSON reader and string escaper, enough for LLM chat APIs.
//
// No exceptions, no dependencies: parse() returns false on malformed input.
// Numbers are kept as double; strings are UTF-8 (\uXXXX and surrogate pairs
// are decoded).
#pragma once

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace toy::brain::json {

class Value {
public:
    enum class Type { Null, Bool, Number, String, Array, Object };

    Type type() const { return type_; }
    bool isNull() const { return type_ == Type::Null; }
    bool isString() const { return type_ == Type::String; }
    bool isNumber() const { return type_ == Type::Number; }
    bool isBool() const { return type_ == Type::Bool; }
    bool isArray() const { return type_ == Type::Array; }
    bool isObject() const { return type_ == Type::Object; }

    const std::string& str() const { return str_; }
    double num() const { return num_; }
    bool boolean() const { return bool_; }
    const std::vector<Value>& items() const { return items_; }
    const std::map<std::string, Value>& fields() const { return fields_; }

    // Member of an object, or a shared null value if missing / not an object.
    const Value& operator[](const std::string& key) const;
    // Element of an array, or null.
    const Value& at(size_t i) const;

    // Convenience: string member or fallback.
    std::string getString(const std::string& key, const std::string& fallback = "") const;

    static Value makeNull() { return Value(); }
    static Value makeBool(bool b);
    static Value makeNumber(double d);
    static Value makeString(std::string s);
    static Value makeArray(std::vector<Value> v);
    static Value makeObject(std::map<std::string, Value> m);

private:
    Type type_ = Type::Null;
    bool bool_ = false;
    double num_ = 0;
    std::string str_;
    std::vector<Value> items_;
    std::map<std::string, Value> fields_;
};

bool parse(const std::string& text, Value& out);

// The first complete {...} object in text (LLMs sometimes wrap JSON in prose
// or ``` fences). Returns false if there is none that parses.
bool parseFirstObject(const std::string& text, Value& out);

// The value as JSON text, members in alphabetical order.
std::string write(const Value& v);

// "a\"b" -> "\"a\\\"b\"" (with the quotes).
std::string quote(const std::string& s);

}  // namespace toy::brain::json
