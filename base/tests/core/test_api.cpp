#include "check.hpp"
#include "fake_natives.hpp"
#include "game.hpp"
#include "menu.hpp"

#include "core/api_box.hpp"
#include "core/host.hpp"
#include "core/notice.hpp"
#include "core/picture_data.hpp"
#include "core/row_id.hpp"
#include "core/shared.hpp"
#include "core/texture_abi.hpp"

#include <string>
#include <vector>

using namespace ol;

namespace {

ApiBox &box() {
    return test::game.host.shared->api;
}

struct Answer {
    uint32_t status;
    std::string text;

    [[nodiscard]] bool has(const std::string &part) const { return text.find(part) != std::string::npos; }
};

ApiBox::Request request(ApiBox::Call call, const char *path = "", const char *row = "") {
    ApiBox::Request request = {.call = call};
    copyText(request.path, path);
    copyText(request.row, row);
    return request;
}

/* The loader's part. The answer is there after one frame. */
Answer ask(const ApiBox::Request &request) {
    box().request = request;
    box().request.number = box().asked + 1;
    box().asked = box().asked + 1;
    test::frame();
    CHECK_EQUAL(uint32_t{box().answered}, uint32_t{box().asked});
    return {.status = box().status, .text = {box().answer, box().length}};
}

Answer pressButton(const char *name) {
    ApiBox::Request press = request(ApiBox::Call::Button);
    copyText(press.button, name);
    return ask(press);
}

Answer set(const char *path, const char *row, double value, ApiBox::Value kind = ApiBox::Value::Number) {
    ApiBox::Request change = request(ApiBox::Call::Set, path, row);
    change.value = value;
    change.kind = kind;
    return ask(change);
}

/* All events since the last time, such as `value {"path":...}`. */
std::string events() {
    std::string all;
    while (box().eventsRead != box().eventsWritten) {
        const ApiBox::Event &event = box().events[box().eventsRead % ApiBox::eventCount];
        all += std::string(event.name) + " " + event.json + "\n";
        box().eventsRead = box().eventsRead + 1;
    }
    return all;
}

/* In the game, with a program that listens. */
void startListening() {
    test::start();
    box().listeners = 1;
    test::frames(10);
    events();
}

std::string idOf(const Page &page, int32_t row) {
    char id[rowIdCapacity];
    TextWriter out(id);
    writeRowId(out, page, page.items[row]);
    return id;
}

} // namespace

TEST(namesRowsAfterTheirLabel) {
    const Item items[] = {
        Info("God mode", nullptr),      Info("Health & body", nullptr),
        Info("Dirt (%)", nullptr),      Info("Warn below (%, 0 = never)", nullptr),
        Info("'65 Buccaneer", nullptr), Info("Pied-de-biche à côté", nullptr),
        Info("(none)", nullptr),        Info("Smile :(", nullptr),
    };
    const Page page = {.items = items};
    const char *const expected[] = {"god_mode",     "health_body",          "dirt", "warn_below",
                                    "65_buccaneer", "pied_de_biche_a_cote", "none", "smile"};
    for (int32_t i = 0; i < count(expected); i++) {
        CHECK_EQUAL(idOf(page, i), expected[i]);
        CHECK(findRowById(page, expected[i]) == &page.items[i]);
    }
    CHECK(findRowById(page, "other") == nullptr);
    CHECK(findRowById(page, "") == nullptr);
}

TEST(tellsRowsWithTheSameLabelApart) {
    const Item items[] = {
        Section("Reset"),
        Info("Reset", nullptr),
        Info("Reset (all)", nullptr),
        Info("Reset", nullptr).id("reset_rear"),
        Info("Umhängetasche", nullptr).id("Shoulder bag"),
        Info("日本", nullptr),
    };
    const Page page = {.items = items};
    CHECK_EQUAL(idOf(page, 1), "reset");
    CHECK_EQUAL(idOf(page, 2), "reset_2");
    CHECK_EQUAL(idOf(page, 3), "reset_rear");
    CHECK_EQUAL(idOf(page, 4), "shoulder_bag");
    CHECK(idOf(page, 5).starts_with("x0x"));
    CHECK(findRowById(page, "reset") == &page.items[1]);
    const Item guards[] = {Info("Guard", nullptr), Info("Guard", nullptr), Info("Guard 2", nullptr)};
    CHECK_EQUAL(idOf({.items = guards}, 1), "guard_2");
    CHECK_EQUAL(idOf({.items = guards}, 2), "guard_2_2");
    CHECK(findRowById(page, "reset_2") == &page.items[2]);
}

TEST(showsAnyPage) {
    test::start();
    const Answer first = ask(request(ApiBox::Call::Page));
    CHECK_EQUAL(first.status, 200U);
    CHECK(first.has(R"("title":"Main Page")"));
    CHECK(first.has(R"({"id":"inner","kind":"page","label":"Inner","path":"inner"})"));
    const Answer inner = ask(request(ApiBox::Call::Page, "inner"));
    CHECK_EQUAL(inner.text, R"({"path":"inner","title":"Inner Page","rows":[)"
                            R"({"id":"flag","kind":"toggle","label":"Flag","value":true},)"
                            R"({"id":"speed","kind":"number","label":"Speed","value":3,"min":0,"max":10,"step":1,)"
                            R"("decimals":0,"unit":"x"}]})");
    CHECK(ask(request(ApiBox::Call::Page, "pictures")).has(R"({"kind":"section","label":"Cars"})"));
    CHECK(ask(request(ApiBox::Call::Page, "wheel")).has(R"("names":["R3 + D-pad Left")"));
}

/* What a page tells whoever opens it is not for a player who does not see it. */
TEST(keepsTheMessagesOfAPageThatIsOnlyRead) {
    startListening();
    test::onPictures = [] { showNotice("No pictures yet"); };
    ask(request(ApiBox::Call::Page, "pictures"));
    CHECK_EQUAL(currentNotice(), "An external app is connected");
    CHECK_EQUAL(events(), "");
    test::openMenu();
    ask(request(ApiBox::Call::Open, "pictures"));
    CHECK_EQUAL(currentNotice(), "No pictures yet");
    test::onPictures = nullptr;
}

TEST(namesThePicturesOfARow) {
    test::start();
    const Answer page = ask(request(ApiBox::Call::Page, "pictures"));
    CHECK(page.has(R"({"id":"car_a","kind":"info","label":"Car A","picture":"0xa1",)"));
    CHECK(!page.has(R"("label":"No car","picture")"));
}

TEST(sendsAPictureOnceItIsLoaded) {
    constexpr uint64_t name = 0xA1;
    static const std::vector<uint8_t> data(0x1000, 7);
    static const detail::GameTexture texture = {.data = reinterpret_cast<uint64_t>(data.data()),
                                                .width = 64,
                                                .height = 32,
                                                .depth = 1,
                                                .format = 98,
                                                .tiles = 5};
    test::start();
    fake::textures[name] = &texture;
    box().request = {.number = 1, .call = ApiBox::Call::Picture, .picture = name};
    box().asked = 1;
    test::frames(3);
    CHECK_EQUAL(uint32_t{box().answered}, 0U);
    fake::loadedTextures.insert(name);
    test::frame();
    CHECK_EQUAL(uint32_t{box().answered}, 1U);
    CHECK_EQUAL(box().status, 200U);
    CHECK_EQUAL(box().length, sizeof(PictureData) + data.size());
    const auto &picture = *reinterpret_cast<const PictureData *>(box().answer);
    CHECK_EQUAL(picture.width, 64U);
    CHECK(picture.format == PictureData::Format::Bc7);
    CHECK_EQUAL(box().answer[box().length - 1], 7);
    CHECK_EQUAL(fake::drawTextureCalls.back().args[10].i, 0); /* the player does not see it */
    test::frames(10);
    CHECK_EQUAL(fake::textureReleases, 1);
}

TEST(refusesAPictureThatTheGameDoesNotHave) {
    test::start();
    fake::missingTextures.insert(0xA1);
    ApiBox::Request picture = request(ApiBox::Call::Picture);
    picture.picture = 0xA1;
    const Answer answer = ask(picture);
    CHECK_EQUAL(answer.status, 404U);
    CHECK(answer.has("picture_gone"));
}

TEST(refusesAPageThatIsNotThere) {
    test::start();
    for (const char *path : {"other", "inner/flag", "inner/other", "/inner", "inner//flag"}) {
        const Answer answer = ask(request(ApiBox::Call::Page, path));
        CHECK_EQUAL(answer.status, 404U);
        CHECK(answer.has(R"({"ok":false,"error":"page_gone")"));
    }
}

TEST(setsAValue) {
    test::start();
    const Answer answer = set("inner", "speed", 7);
    CHECK_EQUAL(test::speed, 7);
    CHECK_EQUAL(answer.text, R"({"ok":true,"message":"","row":{"id":"speed","kind":"number","label":"Speed",)"
                             R"("value":7,"min":0,"max":10,"step":1,"decimals":0,"unit":"x"}})");
    set("inner", "speed", 99);
    CHECK_EQUAL(test::speed, 10);
    set("inner", "flag", 0, ApiBox::Value::Switch);
    CHECK(!test::flag);
    set("wheel", "hold_to_open", 2);
    CHECK(ask(request(ApiBox::Call::Page, "wheel")).has(R"("value":2)"));
}

TEST(refusesAValueThatDoesNotFitTheRow) {
    test::start();
    CHECK_EQUAL(set("inner", "flag", 1).status, 400U);
    CHECK_EQUAL(set("inner", "speed", 1, ApiBox::Value::Switch).status, 400U);
    CHECK_EQUAL(set("wheel", "hold_to_open", 4).status, 400U);
    CHECK_EQUAL(set("wheel", "hold_to_open", -1).status, 400U);
    CHECK_EQUAL(set("", "inner", 1).status, 400U);
    CHECK(set("inner", "other", 1).has("row_gone"));
    CHECK(test::flag);
    CHECK_EQUAL(test::speed, 3);
}

TEST(pressesARow) {
    test::start();
    CHECK(ask(request(ApiBox::Call::Press, "inner", "flag")).has(R"("value":false)"));
    CHECK(!test::flag);
    CHECK_EQUAL(ask(request(ApiBox::Call::Press, "inner", "speed")).status, 400U);
    CHECK_EQUAL(ask(request(ApiBox::Call::Press, "", "inner")).status, 400U);
}

TEST(opensTheMenuOnAPageAndClosesIt) {
    test::start();
    CHECK(ask(request(ApiBox::Call::Menu)).has(R"("open":false)"));
    CHECK_EQUAL(ask(request(ApiBox::Call::Open, "inner")).text, R"({"ok":true})");
    CHECK(test::shows("Inner Page"));
    const Answer menu = ask(request(ApiBox::Call::Menu));
    CHECK(menu.has(R"({"inGame":true,"open":true,"layout":"classic","selected":"flag","buttons":[{"button":"up"},)"));
    CHECK(menu.has(R"({"button":"circle","does":"Back"})"));
    CHECK(menu.has(R"("path":"inner","title":"Inner Page","rows":[)"));
    CHECK(ask(request(ApiBox::Call::Open, "other")).has("page_gone"));
    ask(request(ApiBox::Call::Close));
    CHECK(!test::shows("Inner Page"));
    ask(request(ApiBox::Call::Open));
    CHECK(test::shows("Inner Page")); /* where it was, like with the buttons */
}

TEST(savesWhatWasChangedWhenItClosesTheMenu) {
    test::start();
    ask(request(ApiBox::Call::Open, "inner"));
    pressButton("cross");
    test::frame();
    ask(request(ApiBox::Call::Close));
    CHECK(test::game.saved.find("flag=0") != std::string::npos);
}

TEST(pressesTheButtonsOfTheMenu) {
    test::start();
    CHECK(pressButton("down").has("not_now"));
    ask(request(ApiBox::Call::Open));
    CHECK_EQUAL(pressButton("down").status, 200U);
    CHECK(ask(request(ApiBox::Call::Menu)).has(R"("selected":"scale")"));
    CHECK_EQUAL(pressButton("up").status, 200U);
    pressButton("cross");
    CHECK(ask(request(ApiBox::Call::Menu)).has(R"("path":"inner")"));
    CHECK(pressButton("r1").has("not_now")); /* only with categories */
    CHECK(pressButton("select").has("bad_request"));
    pressButton("circle");
    pressButton("circle");
    CHECK(ask(request(ApiBox::Call::Menu)).has(R"("open":false)"));
}

TEST(goesThroughTheCategories) {
    test::start("menu_style=1\n");
    ask(request(ApiBox::Call::Open));
    test::frame();
    CHECK(ask(request(ApiBox::Call::Menu)).has(R"("path":"inner")"));
    pressButton("r1");
    const Answer menu = ask(request(ApiBox::Call::Menu));
    CHECK(menu.has(R"("layout":"categories")"));
    CHECK(menu.has(R"("path":"pictures")"));
}

TEST(tellsWhenThePlayerIsNotInTheGame) {
    test::start();
    test::game.player = nullptr;
    test::frames(3);
    CHECK(ask(request(ApiBox::Call::Menu)).has(R"("inGame":false)"));
    CHECK(ask(request(ApiBox::Call::Page)).has("not_in_game"));
    CHECK(set("inner", "speed", 5).has("not_in_game"));
    CHECK_EQUAL(test::speed, 3);
}

TEST(aWithdrawnRequestIsNotDone) {
    test::start();
    box().request = request(ApiBox::Call::Press, "inner", "flag");
    box().asked = 1;
    test::frame();
    CHECK(test::flag);
}

TEST(sendsNoEventsWithoutListeners) {
    test::start();
    test::openMenu();
    test::speed = 5;
    test::frames(10);
    CHECK_EQUAL(events(), "");
}

TEST(sendsWhatThePlayerDoesInTheMenu) {
    startListening();
    test::openMenu();
    CHECK_EQUAL(events(), "menu \n");
    test::press(buttons::padDown);
    CHECK(events().starts_with(R"(selected {"selected":"scale","buttons":[)"));
    test::press(buttons::padUp);
    test::press(buttons::cross);
    events();
    test::press(buttons::cross);
    test::frames(6);
    CHECK_EQUAL(events(), "value {\"path\":\"inner\",\"row\":\"flag\",\"label\":\"Flag\",\"value\":false}\n");
    test::press(test::openCombo);
    CHECK_EQUAL(events(), "menu \n");
}

TEST(sendsValuesThatChangeWhileTheMenuIsClosed) {
    startListening();
    test::speed = 8;
    test::frames(6);
    CHECK_EQUAL(events(), "value {\"path\":\"inner\",\"row\":\"speed\",\"label\":\"Speed\",\"value\":8}\n");
    test::frames(12);
    CHECK_EQUAL(events(), "");
}

/* A loader that is behind gets everything later. */
TEST(keepsValuesUntilThereIsRoom) {
    startListening();
    box().eventsWritten = ApiBox::eventCount;
    box().eventsRead = 0;
    test::speed = 8;
    test::frames(6);
    box().eventsRead = uint32_t{box().eventsWritten};
    test::frames(6);
    CHECK_EQUAL(events(), "value {\"path\":\"inner\",\"row\":\"speed\",\"label\":\"Speed\",\"value\":8}\n");
}

TEST(sendsMessagesWithoutTheCodesOfTheGame) {
    startListening();
    showHelp("~b~Hello~s~ you~n~Costs 5 ~ or so");
    test::frame();
    CHECK_EQUAL(events(), "message {\"text\":\"Hello you Costs 5 ~ or so\"}\n");
    showHelp("~b~Hello~s~ you~n~Costs 5 ~ or so");
    test::frame();
    CHECK_EQUAL(events(), "");
}

/* --- Rows that the player added somewhere ----------------------------------------------------- */

namespace {

ApiBox::Request inList(ApiBox::Call call, const char *list, const char *path = "", const char *row = "",
                       const char *button = "") {
    ApiBox::Request change = request(call, path, row);
    copyText(change.list, list);
    copyText(change.button, button);
    return change;
}

class Shortcuts {
  public:
    explicit Shortcuts(const char *settings = "") {
        test::useShortcuts(true);
        test::start(settings);
    }
    Shortcuts(const Shortcuts &) = delete;
    Shortcuts &operator=(const Shortcuts &) = delete;
    ~Shortcuts() { test::useShortcuts(false); }
};

} // namespace

TEST(listsWhatThePlayerAdded) {
    using Call = ApiBox::Call;
    {
        const Shortcuts shortcuts("quick_access=inner/flag|inner/gone\nhotkey_r1_l1=garage/fast/comet\n");
        const Answer all = ask(request(Call::Shortcuts));
        CHECK_EQUAL(all.status, 200U);
        CHECK(all.has(R"({"quick_access":[{"path":"inner","row":"flag","kind":"toggle","label":"Flag","value":true},)"
                      R"({"path":"inner","row":"gone","gone":true}],"wheel":[],"hotkeys":[{"button":"up"},)"));
        CHECK(all.has(
            R"({"button":"l1","path":"garage/fast","row":"comet","kind":"action","label":"Comet"},{"button":"l2"},)"));
        CHECK(all.has(R"("pins":[]})"));
    }
    test::start();
    CHECK_EQUAL(ask(request(Call::Shortcuts)).text, "{}"); /* a menu without them */
    CHECK_EQUAL(ask(inList(Call::Add, "wheel", "inner", "flag")).status, 400U);
}

TEST(changesWhatThePlayerAdded) {
    using Call = ApiBox::Call;
    const Shortcuts shortcuts;
    for (const char *list : {"quick_access", "wheel", "pins"}) {
        CHECK_EQUAL(ask(inList(Call::Add, list, "inner", "flag")).status, 200U);
        ApiBox::Request first = inList(Call::Add, list, "garage/slow", "truck");
        first.hasPlace = 1;
        const std::string both = std::string("\"") + list + R"(":[{"path":"garage/slow","row":"truck",)";
        CHECK(ask(first).has(both));
        first.place = 50; /* the last one */
        CHECK(ask(first).has(std::string("\"") + list + R"(":[{"path":"inner","row":"flag",)"));
        CHECK_EQUAL(ask(inList(Call::Remove, list, "inner", "flag")).status, 200U);
        CHECK_EQUAL(ask(inList(Call::Remove, list, "inner", "flag")).status, 404U);
    }
    CHECK_EQUAL(ask(inList(Call::Add, "hotkeys", "inner", "flag", "square")).status, 200U);
    CHECK(
        ask(inList(Call::Add, "hotkeys", "garage", "fast", "square")).has(R"("square","path":"garage","row":"fast")"));
    CHECK_EQUAL(ask(inList(Call::Remove, "hotkeys", "", "", "square")).status, 200U);
    CHECK_EQUAL(ask(inList(Call::Remove, "hotkeys", "", "", "square")).status, 404U);

    CHECK_EQUAL(ask(inList(Call::Add, "hotkeys", "inner", "flag", "r3")).status, 400U);
    CHECK_EQUAL(ask(inList(Call::Add, "friends", "inner", "flag")).status, 400U);
    CHECK_EQUAL(ask(inList(Call::Add, "wheel", "inner", "gone")).status, 404U);
    CHECK(ask(inList(Call::Add, "wheel", "inner", "speed")).has("not_addable"));
    CHECK_EQUAL(ask(inList(Call::Add, "quick_access", "inner", "speed")).status, 200U);
    CHECK(ask(inList(Call::Add, "quick_access", "nearby", "flag")).has("not_addable"));
}

TEST(theTvFollowsWhatAProgramAdds) {
    using Call = ApiBox::Call;
    const Shortcuts shortcuts;
    test::openMenu();
    CHECK(test::choose("Garage"));
    CHECK(test::choose("Slow (2)"));
    ask(inList(Call::Add, "pins", "garage/slow", "truck"));
    test::frame();
    CHECK(test::shows(">Pinned<"));
    ask(inList(Call::Add, "wheel", "harbor/small", "canoe"));
    test::car = 0;
    test::press(buttons::cross);
    CHECK_EQUAL(test::car, 21U); /* the cursor is where it was */
}

TEST(pressesARowOfQuickAccess) {
    const Shortcuts shortcuts("quick_access=garage/fast/comet\n");
    test::car = 0;
    CHECK_EQUAL(ask(request(ApiBox::Call::Press, "quick_access", "comet")).status, 200U);
    CHECK_EQUAL(test::car, 12U);
}

TEST(tellsWhichListChanged) {
    const Shortcuts shortcuts;
    box().listeners = 1;
    test::frames(10);
    events();
    ask(inList(ApiBox::Call::Add, "wheel", "inner", "flag"));
    test::frame();
    CHECK_EQUAL(events(), "shortcuts {\"list\":\"wheel\"}\n");
}
