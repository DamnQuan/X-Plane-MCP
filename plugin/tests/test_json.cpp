// Unit tests for the JSON parser/serializer (SDK-independent).
#include <cassert>
#include <cmath>
#include <cstdio>
#include <string>

#include "json.h"

using namespace xpmcp::json;

static int g_failures = 0;

#define CHECK(cond)                                                                     \
    do {                                                                                \
        if (!(cond)) {                                                                  \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond);                  \
            ++g_failures;                                                               \
        }                                                                               \
    } while (0)

static void testParseEnvelope() {
    std::string err;
    Value v = parse("{\"v\":1,\"id\":\"abc\",\"type\":\"camera.orbit\",\"params\":{\"radius_m\":45}}", &err);
    CHECK(v.isObject());
    CHECK(v.at("v").intOr(0) == 1);
    CHECK(v.at("id").strOr("") == "abc");
    CHECK(v.at("type").strOr("") == "camera.orbit");
    CHECK(v.at("params").at("radius_m").numOr(0) == 45);
    CHECK(err.empty());
}

static void testParseErrors() {
    std::string err;
    CHECK(parse("{", &err).isNull() && !err.empty());
    CHECK(parse("{\"v\":1}", &err).isObject());               // fine
    CHECK(parse("{\"v\":1} x", &err).isNull());               // trailing chars
    CHECK(parse("{\"a\":[1,2,}", &err).isNull());
    CHECK(parse("\"unclosed", &err).isNull());
    CHECK(parse("[1,2,3]]", &err).isNull());
    // nesting depth limit
    std::string deep(100, '[');
    CHECK(parse(deep, &err).isNull());
}

static void testStrings() {
    std::string err;
    Value v = parse("\"\\u4e2d\\u6587 \\\"quoted\\\" \\n\\t\\\\\"", &err);
    CHECK(v.strOr("") == "\xE4\xB8\xAD\xE6\x96\x87 \"quoted\" \n\t\\");
    // surrogate pair: U+1F600
    Value p = parse("\"\\uD83D\\uDE00\"", &err);
    CHECK(p.strOr("") == "\xF0\x9F\x98\x80");
}

static void testRoundTrip() {
    Value o = Value::makeObject();
    o.set("n", Value::makeNumber(3.5));
    o.set("i", Value::makeInt(42));
    o.set("b", Value::makeBool(true));
    o.set("s", Value::makeString("a\"b\nc"));
    Value arr = Value::makeArray();
    arr.push(Value::makeNumber(1));
    arr.push(Value::makeNumber(2));
    o.set("arr", arr);

    const std::string text = dump(o);
    std::string err;
    Value back = parse(text, &err);
    CHECK(err.empty());
    CHECK(back.at("n").numOr(0) == 3.5);
    CHECK(back.at("i").intOr(0) == 42);
    CHECK(back.at("b").boolOr(false) == true);
    CHECK(back.at("s").strOr("") == "a\"b\nc");
    CHECK(back.at("arr").isArray() && back.at("arr").array.size() == 2);
}

static void testNonFinite() {
    Value v = Value::makeObject();
    v.set("x", Value::makeNumber(std::nan("")));
    v.set("y", Value::makeNumber(1.0 / 0.0));
    const std::string text = dump(v);
    CHECK(text.find("nan") == std::string::npos);
    CHECK(text.find("inf") == std::string::npos);
    std::string err;
    Value back = parse(text, &err);
    CHECK(err.empty());
    CHECK(back.at("x").numOr(-1) == 0);
}

static void testAtMissing() {
    Value v = Value::makeObject();
    v.set("a", Value::makeNumber(1));
    CHECK(v.at("missing").isNull());
    CHECK(v.at("missing").numOr(7) == 7);
    CHECK(v.find("missing") == nullptr);
    CHECK(v.find("a") != nullptr);
}

int main() {
    testParseEnvelope();
    testParseErrors();
    testStrings();
    testRoundTrip();
    testNonFinite();
    testAtMissing();
    if (g_failures == 0) {
        std::printf("test_json: all passed\n");
        return 0;
    }
    std::printf("test_json: %d failures\n", g_failures);
    return 1;
}
