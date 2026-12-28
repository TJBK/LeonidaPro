#include "core/shared.hpp"

namespace ol {

/* The loader reads the block at any moment, so each counter changes only after what it counts. */

void SharedBlock::log(const char *message) {
    if (magic != expectedMagic) {
        return;
    }
    /* Several threads write, so each takes a line of its own first. The loader looks far too seldom to be in the way.
     */
    const uint32_t line = __atomic_fetch_add(&logTail, 1, __ATOMIC_ACQ_REL);
    TextWriter(logLines[line % logLineCount]).append(message);
}

void SharedBlock::saveSettings(size_t (*write)(TextWriter &out)) {
    if (magic != expectedMagic) {
        return;
    }
    const uint32_t sequence = settingsSequence;
    __atomic_store_n(&settingsSequence, sequence + 1, __ATOMIC_SEQ_CST);
    TextWriter writer(settings);
    settingsLength = static_cast<uint32_t>(write(writer));
    __atomic_store_n(&settingsSequence, sequence + 2, __ATOMIC_RELEASE);
}

} // namespace ol
