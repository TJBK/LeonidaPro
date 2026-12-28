#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

/* Asks a web address for the newest version of the menu. */

namespace ol::loader {

/* The system's libraries for the web. Opened only for this, so that the menu also loads without them. */
struct WebLibrary {
    int32_t (*netInit)();
    int32_t (*poolCreate)(const char *name, int32_t size, int32_t flags);
    int32_t (*poolDestroy)(int32_t pool);
    int32_t (*sslInit)(size_t size);
    int32_t (*sslTerm)(int32_t ssl);
    int32_t (*httpInit)(int32_t pool, int32_t ssl, size_t size);
    int32_t (*httpTerm)(int32_t http);
    int32_t (*createTemplate)(int32_t http, const char *agent, int32_t version, int32_t usesProxy);
    int32_t (*deleteTemplate)(int32_t settings);
    int32_t (*setSslCallback)(int32_t settings, int32_t (*callback)(), void *data);
    int32_t (*setHeaderSize)(int32_t settings, size_t size);
    int32_t (*setResolveTimeout)(int32_t id, uint32_t microseconds);
    int32_t (*setConnectTimeout)(int32_t id, uint32_t microseconds);
    int32_t (*setSendTimeout)(int32_t id, uint32_t microseconds);
    int32_t (*setReceiveTimeout)(int32_t id, uint32_t microseconds);
    int32_t (*createConnection)(int32_t settings, const char *address, int32_t staysOpen);
    int32_t (*deleteConnection)(int32_t connection);
    int32_t (*createRequest)(int32_t connection, int32_t method, const char *address, uint64_t length);
    int32_t (*deleteRequest)(int32_t request);
    int32_t (*send)(int32_t request, const void *data, size_t size);
    int32_t (*status)(int32_t request, int32_t *status);
    int32_t (*read)(int32_t request, void *data, size_t size);
};

struct WebAnswer {
    int32_t version = 0;           /* as in ol/update.hpp, or 0 */
    const char *problem = nullptr; /* the step that failed */
    int32_t error = 0;             /* of the system, or the status of the web server */
};

/* Takes some seconds. Gives everything back that it took. */
WebAnswer askForVersion(const WebLibrary &web, const char *address);

/* Whether the player has not turned it off. */
bool isUpdateCheckOn(std::string_view settings);

class UpdateCheck {
  public:
    /* Call it on the thread that works with the game: opening libraries uses the same way into the system, which two
     * threads must not do at once. The rest runs beside it. Returns false when there will be no answer. */
    bool start(const char *address);

    /* The answer, once. */
    std::optional<WebAnswer> poll();

  private:
    static void *run(void *self);

    WebLibrary web_ = {};
    std::string address_;
    WebAnswer answer_;
    std::atomic<bool> isDone_ = false;
};

} // namespace ol::loader
