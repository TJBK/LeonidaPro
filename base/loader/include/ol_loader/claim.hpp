#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace ol::loader {

/*
 * Something that only one of the running loaders can have. Each puts a file of its own in a folder that says so, and then
 * looks at those of the others, so this needs no lock of the system: on the console, nobody knows whether flock() works
 * between two payloads. The name of the file has the process and when it started, so that the file of a loader that was
 * killed is worth nothing, even when another process has its number by now.
 */
class Claim {
  public:
    /* `name` tells different claims in the same folder apart. */
    Claim(const std::string &folder, const std::string &name);
    ~Claim();

    Claim(const Claim &) = delete;
    Claim &operator=(const Claim &) = delete;

    /* Whether it has the claim now. When several ask at the same moment, the one that started first gets it. Also true when
     * the console gives no way to find out. */
    bool take();
    void release();

  private:
    struct Owner {
        int32_t process = 0;
        uint64_t start = 0;
        bool operator==(const Owner &) const = default;
        [[nodiscard]] bool isRunning() const;
    };
    enum class State : char { None, Asking = 'a', Taken = 't' };

    [[nodiscard]] std::string pathOf(const Owner &owner) const;
    /* The other running loaders. Removes the files of those that are gone. */
    [[nodiscard]] std::vector<Owner> others() const;
    [[nodiscard]] State stateOf(const Owner &owner) const;
    [[nodiscard]] bool isGivenUp(const Owner &owner) const;
    [[nodiscard]] bool tell(State state) const;

    std::string folder_;
    std::string start_; /* of the names of the files */
    Owner self_;
};

} // namespace ol::loader
