#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <variant>

namespace ol::loader {

/* What a program sent, as copies. */
struct HttpRequest {
    std::string method;
    std::string path;                         /* without what follows a question mark */
    std::map<std::string, std::string> query; /* which is in here */
    std::string body;
    uint32_t ticket = 0; /* for an answer that comes later */
};

struct HttpAnswer {
    int32_t status = 200;
    std::string body;
    std::string type = "application/json";
    bool staysSame = false; /* so the program may keep it and need not ask again */
    bool isStream = false;  /* it never ends, and gets what sendEvent sends */
};

/* How long a request is with its body, or nothing while its head is not complete. */
std::optional<size_t> lengthOfRequest(std::string_view text);

/* Nothing for a text that is no request. */
std::optional<HttpRequest> parseRequest(std::string_view text);

std::string writeAnswer(const HttpAnswer &answer);

/* The texts, numbers and switches of a JSON object. Nothing for any other text, or when there is more in it. */
using JsonValue = std::variant<std::string, double, bool>;
using JsonObject = std::map<std::string, JsonValue>;
std::optional<JsonObject> parseJsonObject(std::string_view text);

/* The text as it stands in JSON, with its quotes. */
std::string quoted(std::string_view text);

} // namespace ol::loader
