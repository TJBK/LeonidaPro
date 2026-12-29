#pragma once

#include "ol_loader/process.hpp"

#include <string>

/* What the fake process says about itself. */
struct FakeProcess {
    std::string title;
    std::string version; /* empty when it cannot be read */
    uint64_t base = 0;
    uint64_t codeEnd = 0;
    bool hidesCode = true;
    uint64_t start = 1000;
};
extern FakeProcess fakeProcess;
