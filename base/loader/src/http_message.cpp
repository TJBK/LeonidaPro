#include "ol_loader/http_message.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdlib>

namespace ol::loader {

namespace {

constexpr std::string_view lineEnd = "\r\n";
constexpr std::string_view headEnd = "\r\n\r\n";

std::string inSmallLetters(std::string_view text) {
    std::string small(text);
    std::ranges::transform(small, small.begin(), [](char letter) {
        return letter >= 'A' && letter <= 'Z' ? static_cast<char>(letter - 'A' + 'a') : letter;
    });
    return small;
}

std::string_view withoutSpaces(std::string_view text) {
    constexpr std::string_view spaces = " \t";
    const size_t first = text.find_first_not_of(spaces);
    return first == std::string_view::npos ? std::string_view()
                                           : text.substr(first, text.find_last_not_of(spaces) - first + 1);
}

/* The part before a character, which is then gone from the text together with it. */
std::string_view takeUntil(std::string_view &text, std::string_view end) {
    const size_t place = text.find(end);
    const std::string_view part = text.substr(0, place);
    text.remove_prefix(place == std::string_view::npos ? text.size() : place + end.size());
    return part;
}

std::optional<uint32_t> readHex(std::string_view text) {
    uint32_t number = 0;
    const char *const end = text.data() + text.size();
    const auto [stop, error] = std::from_chars(text.data(), end, number, 16);
    return error == std::errc() && stop == end && !text.empty() ? std::optional(number) : std::nullopt;
}

/* "a%20b" is "a b". */
std::string decode(std::string_view text) {
    std::string out;
    for (size_t i = 0; i < text.size(); i++) {
        const auto code = text[i] == '%' && i + 2 < text.size() ? readHex(text.substr(i + 1, 2)) : std::nullopt;
        if (code) {
            out += static_cast<char>(*code);
            i += 2;
        } else {
            out += text[i] == '+' ? ' ' : text[i];
        }
    }
    return out;
}

std::map<std::string, std::string> readQuery(std::string_view text) {
    std::map<std::string, std::string> query;
    while (!text.empty()) {
        std::string_view field = takeUntil(text, "&");
        const std::string_view name = takeUntil(field, "=");
        query[decode(name)] = decode(field);
    }
    return query;
}

/* What the line with this name says, which is in small letters. */
std::string_view findHeader(std::string_view lines, std::string_view name) {
    while (!lines.empty()) {
        std::string_view line = takeUntil(lines, lineEnd);
        if (inSmallLetters(takeUntil(line, ":")) == name) {
            return withoutSpaces(line);
        }
    }
    return {};
}

const char *nameOf(int32_t status) {
    switch (status) {
    case 200:
        return "OK";
    case 400:
        return "Bad Request";
    case 404:
        return "Not Found";
    case 405:
        return "Method Not Allowed";
    case 409:
        return "Conflict";
    case 503:
        return "Service Unavailable";
    default:
        return "Internal Server Error";
    }
}

class JsonReader {
  public:
    explicit JsonReader(std::string_view text) : text_(text) {}

    std::optional<JsonObject> object() {
        JsonObject found;
        if (!take('{')) {
            return std::nullopt;
        }
        bool isFirst = true;
        while (!take('}')) {
            if (!isFirst && !take(',')) {
                return std::nullopt;
            }
            isFirst = false;
            const auto name = string();
            const auto value = name && take(':') ? this->value() : std::nullopt;
            if (!value) {
                return std::nullopt;
            }
            found[*name] = *value;
        }
        skipSpaces();
        return text_.empty() ? std::optional(found) : std::nullopt;
    }

  private:
    void skipSpaces() { text_.remove_prefix(std::min(text_.find_first_not_of(" \t\r\n"), text_.size())); }

    bool take(char character) {
        skipSpaces();
        const bool isThere = text_.starts_with(character);
        text_.remove_prefix(isThere ? 1 : 0);
        return isThere;
    }

    bool takeWord(std::string_view word) {
        const bool isThere = text_.starts_with(word);
        text_.remove_prefix(isThere ? word.size() : 0);
        return isThere;
    }

    std::optional<JsonValue> value() {
        skipSpaces();
        if (text_.starts_with('"')) {
            const auto text = string();
            return text ? std::optional<JsonValue>(*text) : std::nullopt;
        }
        if (takeWord("true")) {
            return true;
        }
        if (takeWord("false")) {
            return false;
        }
        return number();
    }

    std::optional<JsonValue> number() {
        const std::string digits(text_.substr(0, text_.find_first_not_of("+-.0123456789eE")));
        char *stop = nullptr;
        const double number = std::strtod(digits.c_str(), &stop);
        if (digits.empty() || *stop != '\0' || !std::isfinite(number)) {
            return std::nullopt;
        }
        text_.remove_prefix(digits.size());
        return number;
    }

    std::optional<std::string> string() {
        if (!take('"')) {
            return std::nullopt;
        }
        std::string out;
        while (!text_.empty()) {
            const char letter = text_.front();
            text_.remove_prefix(1);
            if (letter == '"') {
                return out;
            }
            if (letter != '\\') {
                out += letter;
            } else if (!special(out)) {
                return std::nullopt;
            }
        }
        return std::nullopt;
    }

    /* What follows a backslash. */
    bool special(std::string &out) {
        constexpr std::string_view names = "\"\\/bfnrt";
        constexpr std::string_view meanings = "\"\\/\b\f\n\r\t";
        const char name = text_.empty() ? '\0' : text_.front();
        text_.remove_prefix(text_.empty() ? 0 : 1);
        if (const size_t place = names.find(name); place != std::string_view::npos) {
            out += meanings[place];
            return true;
        }
        auto code = name == 'u' ? codeUnit() : std::nullopt;
        if (code && *code >= 0xd800 && *code < 0xdc00 && takeWord("\\u")) {
            const auto second = codeUnit();
            code = second ? std::optional(0x10000 + ((*code - 0xd800) << 10U) + (*second & 0x3ffU)) : std::nullopt;
        }
        if (code) {
            appendLetter(out, *code);
        }
        return code.has_value();
    }

    std::optional<uint32_t> codeUnit() {
        const std::string_view digits = text_.substr(0, 4);
        text_.remove_prefix(digits.size());
        return digits.size() == 4 ? readHex(digits) : std::nullopt;
    }

    /* In UTF-8. */
    static void appendLetter(std::string &out, uint32_t code) {
        const auto more = [&](uint32_t shift) { out += static_cast<char>(0x80U | ((code >> shift) & 0x3fU)); };
        if (code < 0x80) {
            out += static_cast<char>(code);
        } else if (code < 0x800) {
            out += static_cast<char>(0xc0U | (code >> 6U));
            more(0);
        } else if (code < 0x10000) {
            out += static_cast<char>(0xe0U | (code >> 12U));
            more(6);
            more(0);
        } else {
            out += static_cast<char>(0xf0U | ((code >> 18U) & 0x7U));
            more(12);
            more(6);
            more(0);
        }
    }

    std::string_view text_;
};

} // namespace

std::optional<size_t> lengthOfRequest(std::string_view text) {
    const size_t head = text.find(headEnd);
    if (head == std::string_view::npos) {
        return std::nullopt;
    }
    const std::string_view digits = findHeader(text.substr(0, head), "content-length");
    size_t body = 0;
    std::from_chars(digits.data(), digits.data() + digits.size(), body);
    constexpr size_t mostBody = size_t{1} << 30U; /* so that the sum below cannot overflow */
    return head + headEnd.size() + std::min(body, mostBody);
}

std::optional<HttpRequest> parseRequest(std::string_view text) {
    std::string_view head = takeUntil(text, headEnd);
    std::string_view line = takeUntil(head, lineEnd);
    const std::string_view method = takeUntil(line, " ");
    std::string_view target = takeUntil(line, " ");
    if (method.empty() || !target.starts_with('/') || !line.starts_with("HTTP/1.")) {
        return std::nullopt;
    }
    HttpRequest request;
    request.method = method;
    request.path = takeUntil(target, "?");
    request.query = readQuery(target);
    request.body = text;
    return request;
}

/* The page of a trainer may come from anywhere, so every web page may ask and read the answers. */
std::string writeAnswer(const HttpAnswer &answer) {
    std::string text = "HTTP/1.1 " + std::to_string(answer.status) + " " + nameOf(answer.status) +
                       "\r\nCache-Control: " + (answer.staysSame ? "max-age=86400" : "no-store") +
                       "\r\nConnection: close"
                       "\r\nAccess-Control-Allow-Origin: *"
                       "\r\nAccess-Control-Allow-Headers: content-type"
                       "\r\nAccess-Control-Allow-Methods: GET, POST"
                       "\r\nAccess-Control-Allow-Private-Network: true"
                       "\r\nContent-Type: ";
    if (answer.isStream) {
        return text + "text/event-stream" + std::string(headEnd);
    }
    return text + answer.type + "\r\nContent-Length: " + std::to_string(answer.body.size()) + std::string(headEnd) +
           answer.body;
}

std::optional<JsonObject> parseJsonObject(std::string_view text) {
    return JsonReader(text).object();
}

std::string quoted(std::string_view text) {
    std::string out = "\"";
    for (const char letter : text) {
        if (letter == '"' || letter == '\\') {
            out += '\\';
        }
        out += static_cast<uint8_t>(letter) < ' ' ? ' ' : letter;
    }
    return out + '"';
}

} // namespace ol::loader
