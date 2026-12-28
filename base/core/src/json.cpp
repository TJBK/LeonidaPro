#include "core/json.hpp"

namespace ol {

TextWriter &JsonWriter::start() {
    if (needsComma_) {
        out_.append(',');
    }
    needsComma_ = true;
    return out_;
}

void JsonWriter::quote(const char *text) {
    out_.append('"');
    for (; *text != '\0'; text++) {
        if (*text == '"' || *text == '\\') {
            out_.append('\\');
        }
        out_.append(static_cast<uint8_t>(*text) < ' ' ? ' ' : *text);
    }
    out_.append('"');
}

void JsonWriter::value(const char *text) {
    start();
    quote(text);
}

/* JSON has no word for what is not a number. */
void JsonWriter::value(float number, int32_t decimals) {
    if (!__builtin_isfinite(number)) {
        start().append("null");
    } else {
        start().appendFixed(number, decimals);
    }
}

void JsonWriter::key(const char *name) {
    start();
    quote(name);
    out_.append(':');
    needsComma_ = false;
}

} // namespace ol
