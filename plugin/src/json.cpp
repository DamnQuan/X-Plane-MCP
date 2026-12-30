#include "json.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace xpmcp {
namespace json {
namespace {

constexpr int kMaxDepth = 64;

struct Parser {
    const char* p;
    const char* end;
    std::string err;

    bool fail(const char* msg) {
        if (err.empty()) err = msg;
        return false;
    }

    void skipWs() {
        while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) ++p;
    }

    bool expect(char c) {
        skipWs();
        if (p < end && *p == c) { ++p; return true; }
        return fail("expected token");
    }

    bool literal(const char* s) {
        const size_t n = std::strlen(s);
        if (end - p >= static_cast<long>(n) && std::memcmp(p, s, n) == 0) { p += n; return true; }
        return false;
    }

    bool parseString(std::string& out) {
        if (!expect('"')) return false;
        out.clear();
        while (p < end) {
            const char c = *p++;
            if (c == '"') return true;
            if (c != '\\') {
                out.push_back(c);
                continue;
            }
            if (p >= end) return fail("truncated escape");
            const char e = *p++;
            switch (e) {
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'b': out.push_back('\b'); break;
                case 'f': out.push_back('\f'); break;
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case 'u': {
                    unsigned cp = 0;
                    if (!parseHex4(cp)) return false;
                    if (cp >= 0xD800 && cp <= 0xDBFF) {
                        // High surrogate: require a matching low surrogate.
                        if (end - p < 2 || p[0] != '\\' || p[1] != 'u') return fail("bad surrogate pair");
                        p += 2;
                        unsigned lo = 0;
                        if (!parseHex4(lo)) return false;
                        if (lo < 0xDC00 || lo > 0xDFFF) return fail("bad surrogate pair");
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
                        return fail("lone low surrogate");
                    }
                    appendUtf8(out, cp);
                    break;
                }
                default: return fail("bad escape");
            }
        }
        return fail("unterminated string");
    }

    static void appendUtf8(std::string& out, unsigned cp) {
        if (cp < 0x80) {
            out.push_back(static_cast<char>(cp));
        } else if (cp < 0x800) {
            out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp < 0x10000) {
            out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }

    bool parseHex4(unsigned& out) {
        out = 0;
        for (int i = 0; i < 4; ++i) {
            if (p >= end) return fail("truncated \\u escape");
            char c = *p++;
            unsigned v;
            if (c >= '0' && c <= '9') v = static_cast<unsigned>(c - '0');
            else if (c >= 'a' && c <= 'f') v = static_cast<unsigned>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v = static_cast<unsigned>(c - 'A' + 10);
            else return fail("bad hex in \\u escape");
            out = (out << 4) | v;
        }
        return true;
    }

    bool parseNumber(double& out) {
        skipWs();
        const char* start = p;
        if (p < end && (*p == '-' || *p == '+')) ++p;
        while (p < end && ((*p >= '0' && *p <= '9') || *p == '.' || *p == 'e' || *p == 'E' ||
                           *p == '-' || *p == '+')) ++p;
        if (p == start) return fail("expected number");
        // strtod is locale-sensitive for the decimal point; the protocol always
        // uses '.', and X-Plane does not switch the C locale for the plugin.
        char buf[64];
        const size_t len = static_cast<size_t>(p - start);
        if (len >= sizeof(buf)) return fail("number too long");
        std::memcpy(buf, start, len);
        buf[len] = '\0';
        char* tail = nullptr;
        out = std::strtod(buf, &tail);
        if (tail != buf + len) return fail("malformed number");
        return true;
    }

    bool parseValue(Value& out, int depth) {
        if (depth > kMaxDepth) return fail("nesting too deep");
        skipWs();
        if (p >= end) return fail("unexpected end of input");
        switch (*p) {
            case '{': {
                ++p;
                out = Value::makeObject();
                skipWs();
                if (p < end && *p == '}') { ++p; return true; }
                while (true) {
                    skipWs();
                    std::string key;
                    if (!parseString(key)) return false;
                    if (!expect(':')) return false;
                    Value v;
                    if (!parseValue(v, depth + 1)) return false;
                    out.members.emplace_back(std::move(key), std::move(v));
                    skipWs();
                    if (p < end && *p == ',') { ++p; continue; }
                    if (!expect('}')) return false;
                    return true;
                }
            }
            case '[': {
                ++p;
                out = Value::makeArray();
                skipWs();
                if (p < end && *p == ']') { ++p; return true; }
                while (true) {
                    Value v;
                    if (!parseValue(v, depth + 1)) return false;
                    out.array.push_back(std::move(v));
                    skipWs();
                    if (p < end && *p == ',') { ++p; continue; }
                    if (!expect(']')) return false;
                    return true;
                }
            }
            case '"': {
                std::string s;
                if (!parseString(s)) return false;
                out = Value::makeString(std::move(s));
                return true;
            }
            case 't': if (!literal("true")) return fail("bad literal");
                      out = Value::makeBool(true); return true;
            case 'f': if (!literal("false")) return fail("bad literal");
                      out = Value::makeBool(false); return true;
            case 'n': if (!literal("null")) return fail("bad literal");
                      out = Value(); return true;
            default: {
                double d;
                if (!parseNumber(d)) return false;
                out = Value::makeNumber(d);
                return true;
            }
        }
    }
};

void dumpString(const std::string& s, std::string& out) {
    out.push_back('"');
    for (const char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (static_cast<unsigned char>(c) < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned>(c));
                    out += buf;
                } else {
                    out.push_back(c);
                }
        }
    }
    out.push_back('"');
}

void dumpNumber(double v, std::string& out) {
    if (!std::isfinite(v)) { out += "0"; return; }
    char buf[40];
    if (v == static_cast<long long>(v) && std::fabs(v) < 1e15) {
        std::snprintf(buf, sizeof(buf), "%lld", static_cast<long long>(v));
    } else {
        std::snprintf(buf, sizeof(buf), "%.17g", v);
    }
    out += buf;
}

void dumpValue(const Value& v, std::string& out) {
    switch (v.type) {
        case Type::Null: out += "null"; break;
        case Type::Bool: out += v.boolean ? "true" : "false"; break;
        case Type::Number: dumpNumber(v.number, out); break;
        case Type::String: dumpString(v.string, out); break;
        case Type::Array: {
            out.push_back('[');
            bool first = true;
            for (const Value& e : v.array) {
                if (!first) out.push_back(',');
                first = false;
                dumpValue(e, out);
            }
            out.push_back(']');
            break;
        }
        case Type::Object: {
            out.push_back('{');
            bool first = true;
            for (const auto& kv : v.members) {
                if (!first) out.push_back(',');
                first = false;
                dumpString(kv.first, out);
                out.push_back(':');
                dumpValue(kv.second, out);
            }
            out.push_back('}');
            break;
        }
    }
}

} // namespace

Value Value::makeNumber(double v) { Value x; x.type = Type::Number; x.number = v; return x; }
Value Value::makeInt(long long v) { return makeNumber(static_cast<double>(v)); }
Value Value::makeString(std::string v) { Value x; x.type = Type::String; x.string = std::move(v); return x; }
Value Value::makeBool(bool v) { Value x; x.type = Type::Bool; x.boolean = v; return x; }
Value Value::makeObject() { Value x; x.type = Type::Object; return x; }
Value Value::makeArray() { Value x; x.type = Type::Array; return x; }

const Value* Value::find(const std::string& key) const {
    for (const auto& kv : members)
        if (kv.first == key) return &kv.second;
    return nullptr;
}

const Value& Value::at(const std::string& key) const {
    static const Value nullValue;
    const Value* v = find(key);
    return v ? *v : nullValue;
}

void Value::set(const std::string& key, Value v) {
    for (auto& kv : members) {
        if (kv.first == key) { kv.second = std::move(v); return; }
    }
    members.emplace_back(key, std::move(v));
}

void Value::push(Value v) { array.push_back(std::move(v)); }

double Value::numOr(double def) const { return type == Type::Number ? number : def; }
long long Value::intOr(long long def) const {
    return type == Type::Number ? static_cast<long long>(number) : def;
}
bool Value::boolOr(bool def) const { return type == Type::Bool ? boolean : def; }
std::string Value::strOr(const std::string& def) const { return type == Type::String ? string : def; }

Value parse(const std::string& text, std::string* error) {
    Parser ps{text.data(), text.data() + text.size(), {}};
    Value out;
    if (!ps.parseValue(out, 0)) {
        if (error) *error = ps.err.empty() ? "parse failed" : ps.err;
        return Value();
    }
    ps.skipWs();
    if (ps.p != ps.end) {
        if (error) *error = "trailing characters";
        return Value();
    }
    if (error) error->clear();
    return out;
}

std::string dump(const Value& v) {
    std::string out;
    dumpValue(v, out);
    return out;
}

} // namespace json
} // namespace xpmcp
