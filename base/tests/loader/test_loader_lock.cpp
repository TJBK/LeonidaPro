#include "check.hpp"
#include "processes.hpp"

#include "ol_loader/loader_lock.hpp"
#include "ol_loader/process.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include <sys/file.h>
#include <sys/syscall.h>

using namespace ol::loader;
using namespace std::chrono_literals;
using Turn = LoaderLock::Turn;

bool isLockUseless;

extern "C" int flock(int file, int operation) {
    return isLockUseless ? 0 : static_cast<int>(syscall(SYS_flock, file, operation));
}

namespace {

struct Folder {
    std::string path = "/tmp/loaders-" + std::to_string(getpid());

    explicit Folder(bool isUseless = true) {
        isLockUseless = isUseless;
        std::filesystem::remove_all(path);
        std::filesystem::create_directory(path);
    }
    ~Folder() { std::filesystem::remove_all(path); }
    Folder(const Folder &) = delete;
    Folder &operator=(const Folder &) = delete;

    [[nodiscard]] std::string lock() const { return path + "/loader.lock"; }
    void put(const std::string &name, const std::string &text = "t") const { std::ofstream(path + "/" + name) << text; }
    [[nodiscard]] size_t count(const std::string &start) const {
        size_t found = 0;
        for (const auto &entry : std::filesystem::directory_iterator(path)) {
            found += entry.path().filename().string().starts_with(start) ? 1 : 0;
        }
        return found;
    }

    /* Another loader, which keeps the lock when it gets it. */
    [[nodiscard]] std::function<char()> loader(std::chrono::milliseconds patience = 0ms) const {
        return [this, patience] {
            auto *const lock = new LoaderLock(path, this->lock()); /* killed with it */
            const Turn turn = lock->begin();
            return turn != Turn::Busy && lock->waitUntilAlone(patience) ? 'a' : turn == Turn::Busy ? 'b' : 's';
        };
    }
    [[nodiscard]] Turn begin() const { return LoaderLock(path, lock()).begin(); }
};

} // namespace

TEST(onlyOneLoaderAtATime) {
    for (const bool isUseless : {false, true}) {
        const Folder folder(isUseless);
        OtherProcess first(folder.loader());
        CHECK_EQUAL(first.answer(), 'a');
        CHECK(folder.begin() == Turn::Second);
        OtherProcess second(folder.loader());
        CHECK_EQUAL(second.answer(), 's');
        second.end(); /* killed, so their files stay */
        first.end();
        CHECK_EQUAL(folder.count("loader-"), 1);
        CHECK(folder.begin() == Turn::Alone);
        CHECK_EQUAL(folder.count("loader-"), 0);
        CHECK_EQUAL(folder.count("next-"), 0);
    }
}

TEST(ofManyAtTheSameMomentExactlyOneIsAlone) {
    constexpr int32_t rounds = 40;
    constexpr int32_t count = 8;
    const Folder folder;
    int32_t wrong = 0;
    for (int32_t i = 0; i < rounds; i++) {
        std::vector<std::unique_ptr<OtherProcess>> all;
        for (int32_t k = 0; k < count; k++) {
            all.push_back(std::make_unique<OtherProcess>([&folder] {
                Claim *const claim = new Claim(folder.path, "loader");
                return claim->take() ? 'a' : 'b';
            }));
        }
        int32_t alone = 0;
        for (const auto &one : all) {
            alone += one->answer() == 'a' ? 1 : 0;
        }
        wrong += alone == 1 ? 0 : 1;
    }
    CHECK_EQUAL(wrong, 0);
}

TEST(ofTwoSentAtOnceNotBothStart) {
    constexpr int32_t rounds = 40;
    const Folder folder;
    int32_t wrong = 0;
    for (int32_t i = 0; i < rounds; i++) {
        OtherProcess first(folder.loader(50ms));
        OtherProcess second(folder.loader(50ms));
        const int32_t alone = (first.answer() == 'a' ? 1 : 0) + (second.answer() == 'a' ? 1 : 0);
        wrong += alone == 1 ? 0 : 1;
    }
    CHECK_EQUAL(wrong, 0);
}

TEST(waitsForALoaderWhoseGameJustClosed) {
    const Folder folder;
    OtherProcess first(folder.loader());
    first.answer();
    OtherProcess second(folder.loader(5s));
    usleep(150'000);
    first.end();
    CHECK_EQUAL(second.answer(), 'a');
}

TEST(onlyOneWaitsForTheFirst) {
    for (const bool isUseless : {false, true}) {
        const Folder folder(isUseless);
        OtherProcess first(folder.loader());
        CHECK_EQUAL(first.answer(), 'a');
        LoaderLock second(folder.path, folder.lock());
        CHECK(second.begin() == Turn::Second);
        CHECK(!second.waitUntilAlone(60ms));
        OtherProcess third(folder.loader());
        CHECK_EQUAL(third.answer(), 'b');
        first.end();
        OtherProcess fourth(folder.loader()); /* not before the one that waits */
        CHECK_EQUAL(fourth.answer(), 'b');
        CHECK(second.waitUntilAlone(0ms));
        OtherProcess fifth(folder.loader()); /* and now this one can be waited for */
        CHECK_EQUAL(fifth.answer(), 's');
    }
}

/* A process that got the number of a loader that was killed is another one. */
TEST(filesOfLoadersThatAreGoneAreWorthNothing) {
    const Folder folder;
    OtherProcess other([] { return 'x'; });
    other.answer();
    const uint64_t start = Process(other.id()).startedAt().value_or(0);
    CHECK(start != 0);
    const std::string name = "loader-" + std::to_string(other.id()) + "-";
    folder.put(name + std::to_string(start - 1));
    folder.put("loader-" + std::to_string(getpid()) + "-5"); /* a number that is this one's now */
    folder.put("loader-999999999-77", "");
    folder.put("next-999999999-77");
    CHECK(folder.begin() == Turn::Alone);
    CHECK_EQUAL(folder.count("loader-"), 0);
    folder.put(name + std::to_string(start));
    CHECK(folder.begin() == Turn::Second);
}

TEST(otherFilesAreLeftAlone) {
    const Folder folder;
    for (const char *name : {"loader-", "loader-12", "loader-12-", "loader-12-x", "loader-x-12", "loader-12-34.txt", "loader-99999999999999-1", "loader.log"}) {
        folder.put(name);
    }
    CHECK(folder.begin() == Turn::Alone);
    CHECK_EQUAL(folder.count("loader"), 9); /* with loader.lock */
}

/* Up to 1.48.1 a loader only had the lock of the system. */
TEST(aLoaderOfAnOlderVersionIsSeenWhereTheLockWorks) {
    const Folder folder(false);
    OtherProcess old([&folder] { return flock(open(folder.lock().c_str(), O_CREAT | O_RDWR, 0666), LOCK_EX | LOCK_NB) == 0 ? 'a' : 'b'; });
    CHECK_EQUAL(old.answer(), 'a');
    CHECK(folder.begin() == Turn::Second);
    old.end();
    LoaderLock own(folder.path, folder.lock());
    CHECK(own.begin() == Turn::Alone);
    CHECK(flock(open(folder.lock().c_str(), O_RDWR), LOCK_EX | LOCK_NB) != 0); /* the older one sees this one too */
}

TEST(aConsoleWithoutTheFolderWorksWithoutALock) {
    CHECK(LoaderLock("/nothing/here", "/nothing/here/lock").begin() == Turn::Alone);
}
