#include "ol/model.hpp"

#include "ol/script.hpp"

namespace ol {

/* The game keeps a request for the script that made it. Without one, it forgets it again at once, and then only models
 * that something else needs too are loaded. */
void requestModel(uint64_t model) {
    const ScriptScope script;
    natives::modelRequest.call(model, 0);
}

bool isModelLoaded(uint64_t model) {
    return natives::modelLoaded.call<bool>(model);
}

void releaseModel(uint64_t model) {
    const ScriptScope script;
    natives::modelRelease.call(model, 0);
}

} // namespace ol
