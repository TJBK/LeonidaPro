#include "core/api_shortcuts.hpp"

#include "core/api_pages.hpp"
#include "core/pins.hpp"
#include "core/shortcuts.hpp"
#include "core/wheel.hpp"
#include "ol/hash.hpp"

namespace ol {

namespace {

using Request = ApiBox::Request;

struct NamedList {
    const char *name;
    const Feature &feature;
    RowPaths &(*paths)(); /* nullptr for the hotkeys, which have a button each */
    bool isUsedAtOnce;    /* it only takes rows that one press is enough for */
};

const NamedList lists[] = {
    {.name = "quick_access", .feature = quickAccessFeature, .paths = quickAccessPaths, .isUsedAtOnce = false},
    {.name = "wheel", .feature = quickWheelFeature, .paths = wheelPaths, .isUsedAtOnce = true},
    {.name = "hotkeys", .feature = hotkeysFeature, .paths = nullptr, .isUsedAtOnce = true},
    {.name = "pins", .feature = pinsFeature, .paths = pinnedPaths, .isUsedAtOnce = false},
};

const NamedList *listCalled(const char *name) {
    for (const NamedList &list : lists) {
        if (sameText(list.name, name) && isInMenu(list.feature)) {
            return &list;
        }
    }
    return nullptr;
}

int32_t hotkeyCalled(const char *name) {
    for (int32_t i = 0; i < hotkeyButtons.size(); i++) {
        if (sameText(hotkeyButtons[i].name, name)) {
            return i;
        }
    }
    return RowPaths::none;
}

void writeShortcut(JsonWriter &json, const RowPath &path) {
    json.field("path", static_cast<const char *>(path.parent().text));
    json.field("row", path.name());
    const OpenedRow found = openRow(path);
    if (!found) {
        json.field("gone", true);
        return;
    }
    json.field("kind", kindOf(*found.item));
    json.field("label", found.item->label());
    if (found.item->isAvailable()) {
        writeValue(json, *found.item);
    } else {
        json.field("available", false);
    }
}

void writeHotkeys(JsonWriter &json) {
    for (int32_t i = 0; i < hotkeyButtons.size(); i++) {
        json.object([&] {
            json.field("button", hotkeyButtons[i].name);
            if (const RowPath path = hotkeyPath(i)) {
                writeShortcut(json, path);
            }
        });
    }
}

RowPath rowOf(const Request &request) {
    return RowPath(request.path).with(request.row);
}

} // namespace

void writeShortcuts(JsonWriter &json) {
    for (const NamedList &list : lists) {
        if (!isInMenu(list.feature)) {
            continue;
        }
        json.list(list.name, [&] {
            if (!list.paths) {
                writeHotkeys(json);
                return;
            }
            const RowPaths &paths = list.paths();
            const int32_t size = paths.size();
            for (int32_t i = 0; i < size; i++) {
                json.object([&] { writeShortcut(json, paths.at(i)); });
            }
        });
    }
}

ShortcutResult addShortcut(const Request &request) {
    const NamedList *const list = listCalled(request.list);
    if (!list) {
        return ShortcutResult::UnknownList;
    }
    const RowPath path = rowOf(request);
    const OpenedRow row = openRow(path);
    if (!row) {
        return ShortcutResult::RowGone;
    }
    if (!row.on.isSteady || !(list->isUsedAtOnce ? isUsedAtOnce(*row.item) : isKindToAdd(*row.item))) {
        return ShortcutResult::NotAddable;
    }
    if (!list->paths) {
        const int32_t index = hotkeyCalled(request.button);
        if (index == RowPaths::none) {
            return ShortcutResult::UnknownButton;
        }
        setHotkey(index, path);
        return ShortcutResult::Done;
    }
    if (list->paths == wheelPaths && isWheelShown()) {
        return ShortcutResult::Busy;
    }
    RowPaths &paths = list->paths();
    if (paths.find(path) == RowPaths::none && !paths.add(path)) {
        return ShortcutResult::Full;
    }
    if (request.hasPlace != 0) {
        paths.move(paths.find(path), clamp(request.place, 0, paths.size() - 1));
    }
    return ShortcutResult::Done;
}

ShortcutResult removeShortcut(const Request &request) {
    const NamedList *const list = listCalled(request.list);
    if (!list) {
        return ShortcutResult::UnknownList;
    }
    if (!list->paths) {
        const bool hasButton = request.button[0] != '\0';
        const int32_t index = hasButton ? hotkeyCalled(request.button) : findHotkey(rowOf(request));
        if (index == RowPaths::none || !hotkeyPath(index)) {
            return hasButton && index == RowPaths::none ? ShortcutResult::UnknownButton : ShortcutResult::NotListed;
        }
        setHotkey(index, {});
        return ShortcutResult::Done;
    }
    if (list->paths == wheelPaths && isWheelShown()) {
        return ShortcutResult::Busy;
    }
    RowPaths &paths = list->paths();
    const int32_t place = paths.find(rowOf(request));
    if (place == RowPaths::none) {
        return ShortcutResult::NotListed;
    }
    paths.remove(place);
    return ShortcutResult::Done;
}

uint32_t ShortcutWatch::hashOf(int32_t list) {
    if (lists[list].paths) {
        return textKeyOf(lists[list].paths().text());
    }
    uint32_t hash = 0;
    for (int32_t i = 0; i < hotkeyButtons.size(); i++) {
        hash = (hash * 31) + textKeyOf(hotkeyPath(i).text);
    }
    return hash;
}

const char *ShortcutWatch::nameOf(int32_t list) {
    static_assert(listCount == count(lists), "every list is watched");
    return lists[list].name;
}

void ShortcutWatch::restart() {
    for (int32_t i = 0; i < listCount; i++) {
        seen_[i] = hashOf(i);
    }
}

} // namespace ol
