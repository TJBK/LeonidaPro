#include "ol_loader/update.hpp"

#include <pthread.h>

#include "ol/update.hpp"
#include "ol_loader/log.hpp"

namespace ol::loader {

/* What comes back is only read as a version number, so the worst that a wrong server can do is to name one that is not
 * there. What comes with installing it is said in install.hpp. */
WebAnswer askForVersion(const WebLibrary &web, const char *address) {
    constexpr size_t most = 63; /* a version is far shorter */
    const WebFile file = getFile(web, {.address = address, .most = most});
    if (file.problem) {
        return {.problem = file.problem, .error = file.error};
    }
    const std::string_view text = file.room.text();
    if (const int32_t version = versionNumber(text.data(), text.size()); version != 0) {
        return {.version = version};
    }
    return {.problem = "no version in the answer", .error = static_cast<int32_t>(text.size())};
}

bool isUpdateCheckOn(std::string_view settings) {
    constexpr std::string_view off = "update_check=0";
    for (size_t at = settings.find(off); at != std::string_view::npos; at = settings.find(off, at + 1)) {
        if (at == 0 || settings[at - 1] == '\n') {
            return false;
        }
    }
    return true;
}

void *UpdateCheck::run(void *self) {
    auto &check = *static_cast<UpdateCheck *>(self);
    check.answer_ = askForVersion(check.web_, check.address_.c_str());
    check.isDone_.store(true, std::memory_order_release);
    return nullptr;
}

bool UpdateCheck::start(const char *address) {
    constexpr size_t stackSize = size_t{1024} * 1024;
    address_ = address;
    if (!openWeb(web_, false)) {
        return false;
    }
    pthread_t thread = {};
    pthread_attr_t options;
    if (pthread_attr_init(&options) != 0) {
        return false;
    }
    pthread_attr_setstacksize(&options, stackSize);
    pthread_attr_setdetachstate(&options, PTHREAD_CREATE_DETACHED);
    const int error = pthread_create(&thread, &options, run, this);
    pthread_attr_destroy(&options);
    if (error != 0) {
        log("update: no thread for it, error ", error);
    }
    return error == 0;
}

std::optional<WebAnswer> UpdateCheck::poll() {
    if (!isDone_.load(std::memory_order_acquire)) {
        return std::nullopt;
    }
    isDone_.store(false, std::memory_order_relaxed);
    return answer_;
}

} // namespace ol::loader
