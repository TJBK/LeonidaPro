#include "check.hpp"

#include "ol_loader/http_message.hpp"

using namespace ol::loader;

TEST(readsWhatFollowsTheQuestionMark) {
    const auto request = parseRequest("GET /v1/page?path=self%2Fbody+shape&x=%zz&empty HTTP/1.1\r\nHost: a\r\n\r\n");
    CHECK(request.has_value());
    CHECK_EQUAL(request->method, "GET");
    CHECK_EQUAL(request->path, "/v1/page");
    CHECK_EQUAL(request->query.at("path"), "self/body shape");
    CHECK_EQUAL(request->query.at("x"), "%zz");
    CHECK_EQUAL(request->query.at("empty"), "");
}

TEST(readsAJsonObject) {
    const auto object = parseJsonObject(R"( {"a" : "x\"\\\n\u00e9\ud83d\ude00", "b":-1.5e1,"c":true , "d":false} )");
    CHECK(object.has_value());
    CHECK_EQUAL(std::get<std::string>(object->at("a")), "x\"\\\n\xc3\xa9\xf0\x9f\x98\x80");
    CHECK_EQUAL(std::get<double>(object->at("b")), -15.0);
    CHECK(std::get<bool>(object->at("c")));
    CHECK(!std::get<bool>(object->at("d")));
    CHECK(parseJsonObject("{}").has_value());
}

TEST(refusesOtherJson) {
    for (const char *text : {"", "{", "[]", "1", R"({"a"})", R"({"a":})", R"({"a":1,})", R"({"a":1 "b":2})",
                             R"({"a":[1]})", R"({"a":{}})", R"({"a":null})", R"({"a":1}x)", R"({"a":"x)",
                             R"({"a":"\q"})", R"({"a":"\u12"})", R"({"a":1e999})", R"({"a":--1})", R"({a:1})"}) {
        CHECK(!parseJsonObject(text).has_value());
    }
}

TEST(putsATextInJson) {
    CHECK_EQUAL(quoted("a \"b\" \\ \n"), R"("a \"b\" \\  ")");
}
