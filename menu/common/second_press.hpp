#pragma once

#include "ol/ol.hpp"

/* For an action that cannot be undone, so its first press only asks. */
class SecondPress {
  public:
    /* True for a press that comes soon after another one. Shows the question for the others. */
    bool confirms(const char *question) {
        constexpr uint32_t patience = 150; /* frames */
        if (askedAt_ != 0 && askedIn_ == save_ && ol::pacedFrames() - askedAt_ <= patience) {
            askedAt_ = 0;
            return true;
        }
        askedAt_ = ol::pacedFrames();
        askedIn_ = save_;
        ol::showHelp(question);
        return false;
    }

    /* When another save may be loaded: a first press only counts for the one it was made in. */
    static void forgetAll() { save_++; }

  private:
    static inline uint32_t save_;
    uint32_t askedAt_ = 0;
    uint32_t askedIn_ = 0;
};
