#include "ol_loader/loader_lock.hpp"

#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>

namespace ol::loader {

LoaderLock::LoaderLock(const std::string &folder, const std::string &oldLock)
    : next_(folder, "next"), loader_(folder, "loader"), oldFile_(open(oldLock.c_str(), O_CREAT | O_RDWR | O_CLOEXEC, 0666)) {}

LoaderLock::~LoaderLock() {
    if (oldFile_ >= 0) {
        close(oldFile_);
    }
}

/* The old lock only says something when it is refused: then a loader of an older version is running. */
bool LoaderLock::take() {
    if (!loader_.take()) {
        return false;
    }
    if (oldFile_ >= 0 && flock(oldFile_, LOCK_EX | LOCK_NB) != 0) {
        loader_.release();
        return false;
    }
    return true;
}

LoaderLock::Turn LoaderLock::begin() {
    if (!next_.take()) {
        return Turn::Busy;
    }
    return waitUntilAlone({}) ? Turn::Alone : Turn::Second;
}

bool LoaderLock::waitUntilAlone(std::chrono::milliseconds patience) {
    using namespace std::chrono_literals;
    constexpr auto pause = 50ms;
    for (auto waited = 0ms; !isAlone_; waited += pause) {
        isAlone_ = take();
        if (!isAlone_ && waited >= patience) {
            return false;
        }
        if (!isAlone_) {
            usleep(std::chrono::microseconds(pause).count());
        }
    }
    next_.release(); /* a later one may wait for this one */
    return true;
}

} // namespace ol::loader
