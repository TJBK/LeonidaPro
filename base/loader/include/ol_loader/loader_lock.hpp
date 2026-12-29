#pragma once

#include <chrono>
#include <string>

#include "ol_loader/claim.hpp"

namespace ol::loader {

/* A loader that waits for the game is easy to send twice, and two of them must not work on the game at once. The one that
 * does has this until its process ends. A second one can wait for that, to put its menu in the place of the first one's. */
class LoaderLock {
  public:
    enum class Turn : uint8_t {
        Alone,  /* until this is gone */
        Second, /* another loader is running, and only this one may wait for it */
        Busy,   /* others are running, and one of them waits already */
    };

    /* `oldLock` is the file that older versions lock with flock(). */
    LoaderLock(const std::string &folder, const std::string &oldLock);
    ~LoaderLock();

    LoaderLock(const LoaderLock &) = delete;
    LoaderLock &operator=(const LoaderLock &) = delete;

    Turn begin();

    /* Waits for the other loader to end, unless this one is alone already. Without that, nothing of the game may be changed. */
    bool waitUntilAlone(std::chrono::milliseconds patience);

  private:
    [[nodiscard]] bool take();

    Claim next_; /* before the other one, so that only one waits for it */
    Claim loader_;
    int oldFile_;
    bool isAlone_ = false;
};

} // namespace ol::loader
