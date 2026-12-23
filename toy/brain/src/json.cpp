#include "toy/brain/json.hpp"

#include <cstdint>
#include <cstdio>
#include <cstdlib>

namespace toy::brain::json {

namespace {
const Value& nullValue() {
    static const Value v;
    return v;
}

void appendUtf8(std::string& out, uint32_t cp) {
    if (cp < 0x80) {
        out += char(cp);
    } else if (cp < 0x800) {
        out += char(0xC0 | (cp >> 6));
        out += char(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        out += char(0xE0 | (cp >> 12));
        out += char(0x80 | ((cp >> 6) & 0x3F));
        out += char(0x80 | (cp & 0x3F));
    } else {
        out += char(0xF0 | (cp >> 18));
        out += char(0x80 | ((cp >> 12) & 0x3F));
        out += char(0x80 | ((cp >> 6) & 0x3F));
        out += char(0x80 | (cp & 0x3F));
    }
}

class Parser {
public:
    explicit Parser(const std::string& s) : s_(s) {}

    bool document(Value& out) {
        if (!value(out, 0)) return false;
        ws();
        return i_ == s_.size();
    }
    bool value(Value& out, int depth);
    size_t pos() const { return i_; }

private:
    void ws() {
        while (i_ < s_.size() && (s_[i_] == ' ' || s_[i_] == '\t' || s_[i_] == '\n' || s_[i_] == '\r')) ++i_;
    }
    bool lit(const char* word) {
        size_t n = 0;
        while (word[n]) ++n;
        if (s_.compare(i_, n, word) != 0) return false;
        i_ += n;
        return true;
    }
    bool hex4(uint32_t& v) {
        if (i_ + 4 > s_.size()) return false;
        v = 0;
        for (int k = 0; k < 4; ++k) {
            const char c = s_[i_++];
            v <<= 4;
            if (c >= '0' && c <= '9') v |= uint32_t(c - '0');
            else if (c >= 'a' && c <= 'f') v |= uint32_t(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v |= uint32_t(c - 'A' + 10);
            else return false;
        }
        return true;
    }
    bool string(std::string& out) {
        if (i_ >= s_.size() || s_[i_] != '"') return false;
        ++i_;
        while (i_ < s_.size()) {
            const char c = s_[i_++];
            if (c == '"') return true;
            if (c != '\\') {
                out += c;
                continue;
            }
            if (i_ >= s_.size()) return false;
            const char e = s_[i_++];
            switch (e) {
                case '"': out += '"'; break;
                case '\\': out += '\\'; break;
                case '/': out += '/'; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case 'n': out += '\n'; break;
                case 'r': out += '\r'; break;
                case 't': out += '\t'; break;
                case 'u': {
                    uint32_t cp = 0;
                    if (!hex4(cp)) return false;
                    if (cp >= 0xD800 && cp <= 0xDBFF && i_ + 6 <= s_.size() && s_[i_] == '\\' && s_[i_ + 1] == 'u') {
                        i_ += 2;
                        uint32_t lo = 0;
                        if (!hex4(lo)) return false;
                        if (lo >= 0xDC00 && lo <= 0xDFFF) cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    }
                    appendUtf8(out, cp);
                    break;
                }
                default: return false;
            }
        }
        return false;
    }

    const std::string& s_;
    size_t i_ = 0;
};

bool Parser::value(Value& out, int depth) {
    if (depth > 64) return false;
    ws();
    if (i_ >= s_.size()) return false;
    const char c = s_[i_];
    if (c == '{') {
        ++i_;
        std::map<std::string, Value> m;
        ws();
        if (i_ < s_.size() && s_[i_] == '}') {
            ++i_;
            out = Value::makeObject(std::move(m));
            return true;
        }
        for (;;) {
            ws();
            std::string key;
            if (!string(key)) return false;
            ws();
            if (i_ >= s_.size() || s_[i_] != ':') return false;
            ++i_;
            Value v;
            if (!value(v, depth + 1)) return false;
            m[key] = std::move(v);
            ws();
            if (i_ >= s_.size()) return false;
            if (s_[i_] == ',') {
                ++i_;
                continue;
            }
            if (s_[i_] == '}') {
                ++i_;
                out = Value::makeObject(std::move(m));
                return true;
            }
            return false;
        }
    }
    if (c == '[') {
        ++i_;
        std::vector<Value> a;
        ws();
        if (i_ < s_.size() && s_[i_] == ']') {
            ++i_;
            out = Value::makeArray(std::move(a));
            return true;
        }
        for (;;) {
            Value v;
            if (!value(v, depth + 1)) return false;
            a.push_back(std::move(v));
            ws();
            if (i_ >= s_.size()) return false;
            if (s_[i_] == ',') {
                ++i_;
                continue;
            }
            if (s_[i_] == ']') {
                ++i_;
                out = Value::makeArray(std::move(a));
                return true;
            }
            return false;
        }
    }
    if (c == '"') {
        std::string str;
        if (!string(str)) return false;
        out = Value::makeString(std::move(str));
        return true;
    }
    if (lit("true")) {
        out = Value::makeBool(true);
        return true;
    }
    if (lit("false")) {
        out = Value::makeBool(false);
        return true;
    }
    if (lit("null")) {
        out = Value::makeNull();
        return true;
    }
    if (c == '-' || (c >= '0' && c <= '9')) {
        const size_t start = i_;
        ++i_;
        while (i_ < s_.size()) {
            const char d = s_[i_];
            if ((d >= '0' && d <= '9') || d == '.' || d == 'e' || d == 'E' || d == '+' || d == '-') ++i_;
            else break;
        }
        const std::string num = s_.substr(start, i_ - start);
        char* end = nullptr;
        const double d = std::strtod(num.c_str(), &end);
        if (!end || *end != '\0') return false;
        out = Value::makeNumber(d);
        return true;
    }
    return false;
}
}  // namespace

const Value& Value::operator[](const std::string& key) const {
    if (type_ != Type::Object) return nullValue();
    auto it = fields_.find(key);
    return it == fields_.end() ? nullValue() : it->second;
}

const Value& Value::at(size_t i) const {
    if (type_ != Type::Array || i >= items_.size()) return nullValue();
    return items_[i];
}

std::string Value::getString(const std::string& key, const std::string& fallback) const {
    const Value& v = (*this)[key];
    return v.isString() ? v.str() : fallback;
}

Value Value::makeBool(bool b) {
    Value v;
    v.type_ = Type::Bool;
    v.bool_ = b;
    return v;
}
Value Value::makeNumber(double d) {
    Value v;
    v.type_ = Type::Number;
    v.num_ = d;
    return v;
}
Value Value::makeString(std::string s) {
    Value v;
    v.type_ = Type::String;
    v.str_ = std::move(s);
    return v;
}
Value Value::makeArray(std::vector<Value> a) {
    Value v;
    v.type_ = Type::Array;
    v.items_ = std::move(a);
    return v;
}
Value Value::makeObject(std::map<std::string, Value> m) {
    Value v;
    v.type_ = Type::Object;
    v.fields_ = std::move(m);
    return v;
}

bool parse(const std::string& text, Value& out) {
    Parser p(text);
    return p.document(out);
}

bool parseFirstObject(const std::string& text, Value& out) {
    for (size_t start = text.find('{'); start != std::string::npos; start = text.find('{', start + 1)) {
        // Find the matching brace, skipping strings.
        int depth = 0;
        bool inStr = false;
        for (size_t i = start; i < text.size(); ++i) {
            const char c = text[i];
            if (inStr) {
                if (c == '\\') ++i;
                else if (c == '"') inStr = false;
                continue;
            }
            if (c == '"') inStr = true;
            else if (c == '{') ++depth;
            else if (c == '}' && --depth == 0) {
                if (parse(text.substr(start, i - start + 1), out) && out.isObject()) return true;
                break;
            }
        }
    }
    return false;
}

std::string quote(const std::string& s) {
    std::string out = "\"";
    for (unsigned char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof buf, "\\u%04x", c);
                    out += buf;
                } else {
                    out += char(c);
                }
        }
    }
    out += '"';
    return out;
}

std::string write(const Value& v) {
    std::string out;
    switch (v.type()) {
        case Value::Type::Null: return "null";
        case Value::Type::Bool: return v.boolean() ? "true" : "false";
        case Value::Type::Number: {
            char buf[32];
            std::snprintf(buf, sizeof buf, "%.15g", v.num());
            return buf;
        }
        case Value::Type::String: return quote(v.str());
        case Value::Type::Array:
            for (const auto& i : v.items()) out += (out.empty() ? "" : ",") + write(i);
            return "[" + out + "]";
        case Value::Type::Object:
            for (const auto& [k, i] : v.fields()) out += (out.empty() ? "" : ",") + quote(k) + ":" + write(i);
            return "{" + out + "}";
    }
    return out;
}

}  // namespace toy::brain::json
