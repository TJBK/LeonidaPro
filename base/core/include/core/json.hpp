#pragma once

#include "ol/text.hpp"

namespace ol {

/*
 * Writes JSON, with the commas where they belong:
 *
 *     JsonWriter json(out);
 *     json.object([&] {
 *         json.field("label", "God mode");
 *         json.field("value", true);
 *         json.list("names", [&] { json.value("Fast"); });
 *     });
 */
class JsonWriter {
  public:
    explicit JsonWriter(TextWriter &out) : out_(out) {}

    void value(const char *text);
    void value(bool on) { start().append(on ? "true" : "false"); }
    void value(int32_t number) { start().append(number); }
    void value(float number, int32_t decimals);

    template <typename... Value> void field(const char *name, Value... value) {
        key(name);
        this->value(value...);
    }

    void none(const char *name) {
        key(name);
        start().append("null");
    }

    template <typename Write> void object(Write write) { wrap('{', '}', write); }
    template <typename Write> void object(const char *name, Write write) {
        key(name);
        object(write);
    }
    template <typename Write> void list(const char *name, Write write) {
        key(name);
        wrap('[', ']', write);
    }

  private:
    void key(const char *name);
    TextWriter &start();
    void quote(const char *text);

    template <typename Write> void wrap(char first, char last, Write write) {
        start().append(first);
        needsComma_ = false;
        write();
        out_.append(last);
        needsComma_ = true;
    }

    TextWriter &out_;
    bool needsComma_ = false;
};

} // namespace ol
