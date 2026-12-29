#pragma once

#include <atomic>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "ol_loader/web.hpp"

/* Asks a web address for the newest version of the menu. */

namespace ol::loader {

struct WebAnswer {
    int32_t version = 0;          /* as in ol/update.hpp, or 0 */
    const char *problem = nullptr; /* the step that failed */
    int32_t error = 0;            /* of the system, or the status of the web server */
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
