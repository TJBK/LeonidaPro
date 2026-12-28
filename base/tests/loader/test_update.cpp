#include "check.hpp"

#include "ol/update.hpp"
#include "ol_loader/update.hpp"

#include <algorithm>
#include <cstring>
#include <string>

using namespace ol;
using namespace ol::loader;

namespace {

/* The web as the console's library shows it. */
struct Web {
    std::string text = "1.41.0\n";
    int32_t status = 200;
    int32_t failsAt = 0; /* which call that can fail */
    int32_t calls = 0;
    int32_t open = 0; /* what was taken and not given back */
    size_t at = 0;
} web;

int32_t step(int32_t result) {
    return ++web.calls == web.failsAt ? -5 : result;
}

int32_t take() {
    const int32_t id = step(3);
    web.open += id >= 0 ? 1 : 0;
    return id;
}

int32_t giveBack(int32_t id) {
    CHECK_EQUAL(id, 3);
    web.open--;
    return 0;
}

constexpr WebLibrary library = {
    .netInit = [] { return step(0); },
    .poolCreate = [](const char *, int32_t, int32_t) { return take(); },
    .poolDestroy = giveBack,
    .sslInit = [](size_t) { return take(); },
    .sslTerm = giveBack,
    .httpInit = [](int32_t, int32_t, size_t) { return take(); },
    .httpTerm = giveBack,
    .createTemplate = [](int32_t, const char *, int32_t, int32_t) { return take(); },
    .deleteTemplate = giveBack,
    .setSslCallback = [](int32_t, int32_t (*callback)(), void *) { return step(callback()); },
    .setHeaderSize = [](int32_t, size_t) { return step(0); },
    .setResolveTimeout = [](int32_t, uint32_t) { return 0; },
    .setConnectTimeout = [](int32_t, uint32_t) { return 0; },
    .setSendTimeout = [](int32_t, uint32_t) { return 0; },
    .setReceiveTimeout = [](int32_t, uint32_t) { return 0; },
    .createConnection = [](int32_t, const char *, int32_t) { return take(); },
    .deleteConnection = giveBack,
    .createRequest = [](int32_t, int32_t, const char *, uint64_t) { return take(); },
    .deleteRequest = giveBack,
    .send = [](int32_t, const void *, size_t) { return step(0); },
    .status =
        [](int32_t, int32_t *status) {
            *status = web.status;
            return step(0);
        },
    .read =
        [](int32_t, void *data, size_t size) { /* in small parts */
                                               const size_t part =
                                                   std::min({size, web.text.size() - web.at, size_t{4}});
                                               std::memcpy(data, web.text.data() + web.at, part);
                                               web.at += part;
                                               return step(static_cast<int32_t>(part));
        },
};

WebAnswer ask(const Web &with) {
    web = with;
    const WebAnswer answer = askForVersion(library, "https://example.com/VERSION");
    CHECK_EQUAL(web.open, 0);
    return answer;
}

} // namespace

TEST(readsVersions) {
    static_assert(versionNumber("1.40.2") == 1'040'002);
    static_assert(versionNumber("1.9.0") < versionNumber("1.10.0"));
    static_assert(versionNumber("1.99.99") < versionNumber("2.0.0"));
    static_assert(versionNumber("1.40.0\r\n") == versionNumber("1.40.0"));
    static_assert(versionNumber("") == 0 && versionNumber("1.40") == 0 && versionNumber("1.40.") == 0);
    static_assert(versionNumber("1.40.0-beta") == 0 && versionNumber("1.40.0 1") == 0 && versionNumber("v1.40.0") == 0);
    static_assert(versionNumber("1.4000.0") == 0 && versionNumber("99999999999.0.0") == 0);
    char text[16];
    TextWriter out(text);
    appendVersion(out, 1'040'002);
    CHECK(std::string(text) == "1.40.2");
}

TEST(asksForTheNewestVersion) {
    CHECK_EQUAL(ask({}).version, 1'041'000);
    CHECK(ask({}).problem == nullptr);
    const WebAnswer missing = ask({.text = "404: Not Found", .status = 404});
    CHECK_EQUAL(missing.version, 0);
    CHECK_EQUAL(missing.error, 404);
    CHECK_EQUAL(ask({.text = "<html>"}).version, 0);
    CHECK_EQUAL(ask({.text = ""}).version, 0);
    CHECK_EQUAL(ask({.text = std::string(5000, ' ')}).version, 0);
}

TEST(givesEverythingBackWhenTheWebFails) {
    ask({});
    const int32_t calls = web.calls;
    CHECK(calls > 10);
    for (int32_t i = 1; i <= calls; i++) {
        const WebAnswer answer = ask({.failsAt = i});
        CHECK_EQUAL(answer.version, 0);
        CHECK_EQUAL(answer.error, -5);
        CHECK(answer.problem != nullptr);
    }
}

TEST(thePlayerCanTurnItOff) {
    CHECK(isUpdateCheckOn(""));
    CHECK(isUpdateCheckOn("menu_style=1\nupdate_check=1\n"));
    CHECK(isUpdateCheckOn("no_update_check=0\n"));
    CHECK(!isUpdateCheckOn("update_check=0"));
    CHECK(!isUpdateCheckOn("no_update_check=0\nupdate_check=0\n"));
}
