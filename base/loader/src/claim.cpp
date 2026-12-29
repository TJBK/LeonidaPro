#include "ol_loader/claim.hpp"

#include <algorithm>
#include <charconv>
#include <string_view>

#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>

#include "ol_loader/log.hpp"
#include "ol_loader/process.hpp"

namespace ol::loader {

Claim::Claim(const std::string &folder, const std::string &name)
    : folder_(folder), start_(name + "-"), self_{.process = getpid(), .start = Process(getpid()).startedAt().value_or(0)} {}

Claim::~Claim() {
    release();
}

bool Claim::Owner::isRunning() const {
    return start != 0 && Process(process).startedAt() == start;
}

std::string Claim::pathOf(const Owner &owner) const {
    return folder_ + "/" + start_ + std::to_string(owner.process) + "-" + std::to_string(owner.start);
}

std::vector<Claim::Owner> Claim::others() const {
    std::vector<Owner> found;
    DIR *const folder = opendir(folder_.c_str());
    if (!folder) {
        return found;
    }
    while (const dirent *const entry = readdir(folder)) {
        const std::string_view name = entry->d_name;
        if (!name.starts_with(start_)) {
            continue;
        }
        Owner owner;
        const char *const end = name.data() + name.size();
        const auto process = std::from_chars(name.data() + start_.size(), end, owner.process);
        if (process.ec != std::errc{} || process.ptr == end || *process.ptr != '-') {
            continue;
        }
        const auto start = std::from_chars(process.ptr + 1, end, owner.start);
        if (start.ec != std::errc{} || start.ptr != end || owner == self_) {
            continue;
        }
        if (owner.process != self_.process && owner.isRunning()) {
            found.push_back(owner);
        } else {
            unlink(pathOf(owner).c_str());
        }
    }
    closedir(folder);
    return found;
}

/* An empty file is one whose loader is about to write to it. */
Claim::State Claim::stateOf(const Owner &owner) const {
    const int file = open(pathOf(owner).c_str(), O_RDONLY | O_CLOEXEC);
    if (file < 0) {
        return State::None;
    }
    char text = 0;
    const bool isTaken = read(file, &text, 1) == 1 && text == static_cast<char>(State::Taken);
    close(file);
    return isTaken ? State::Taken : State::Asking;
}

bool Claim::tell(State state) const {
    const int file = open(pathOf(self_).c_str(), O_CREAT | O_WRONLY | O_CLOEXEC, 0666);
    if (file < 0) {
        return false;
    }
    const char text = static_cast<char>(state);
    const bool isWritten = pwrite(file, &text, 1, 0) == 1;
    close(file);
    return isWritten;
}

/* Waits until a loader that came later has seen this one and gives up, or has the claim since before that. */
bool Claim::isGivenUp(const Owner &owner) const {
    constexpr int32_t mostLooks = 200;
    constexpr useconds_t pause = 10'000;
    for (int32_t i = 0; i < mostLooks; i++) {
        const State state = stateOf(owner);
        if (state == State::Taken) {
            return false;
        }
        if (state == State::None || !owner.isRunning()) {
            return true;
        }
        usleep(pause);
    }
    return false;
}

/* The own file is there before this looks at the others. So of two that ask at once, at least one sees the other: the later
 * one gives up when it does, and has the claim already when it does not, which the earlier one waits for. */
bool Claim::take() {
    if (self_.start == 0 || !tell(State::Asking)) {
        log("lock: the console does not tell which loaders are running");
        return true;
    }
    const std::vector<Owner> all = others();
    const bool isFree = std::ranges::all_of(all, [this](const Owner &other) {
        const State state = stateOf(other);
        const bool isLater = other.start != self_.start ? other.start > self_.start : other.process > self_.process;
        return state == State::None || (state == State::Asking && isLater);
    });
    if (!isFree || !std::ranges::all_of(all, [this](const Owner &other) { return isGivenUp(other); }) || !tell(State::Taken)) {
        release();
        return false;
    }
    return true;
}

void Claim::release() {
    unlink(pathOf(self_).c_str());
}

} // namespace ol::loader
