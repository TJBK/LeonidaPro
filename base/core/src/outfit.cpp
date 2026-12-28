#include "ol/outfit.hpp"
#include "core/outfit_abi.hpp"

namespace ol {

namespace {

using detail::GameOutfit;
using UnusedOptions = detail::OutfitLoadOptions;

using FindOutfit = GameOutfit(uint64_t model, uint32_t variant);

} // namespace

/* The game answers with another variant when there is no such one. */
bool Outfit::exists(uint64_t model, uint32_t variant) {
    auto *const find = addresses::outfitFind.function<FindOutfit>();
    return find && static_cast<uint32_t>(find(model, variant).id) == variant;
}

Outfit Outfit::startLoading(uint64_t model, uint32_t variant) {
    auto *const find = addresses::outfitFind.function<FindOutfit>();
    if (!find || addresses::outfitLoad.get() == 0) {
        return {};
    }
    const GameOutfit found = find(model, variant);
    if (found.id == 0) {
        return {};
    }
    const Outfit outfit = {.id = found.id, .variant = found.variant};
    outfit.load();
    return outfit;
}

void Outfit::load() const {
    alignas(16) static uint8_t result[0x40];
    using Load = void(const GameOutfit *, int32_t, void *, UnusedOptions);
    if (auto *const load = addresses::outfitLoad.function<Load>()) {
        const GameOutfit outfit = {.id = id, .variant = variant};
        load(&outfit, 0, result, {});
    }
}

bool Outfit::isLoaded() const {
    return natives::outfitLoaded.call<bool>(id, variant);
}

void Outfit::release() const {
    if (auto *const release = addresses::outfitRelease.function<void(const GameOutfit *)>()) {
        const GameOutfit outfit = {.id = id, .variant = variant};
        release(&outfit);
    }
}

} // namespace ol
