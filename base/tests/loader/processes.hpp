#pragma once

#include <cstdio>
#include <functional>
#include <string>

#include <csignal>
#include <sys/wait.h>
#include <unistd.h>

/* Loaders as real processes of their own. */

/* As on a console where flock() says yes to everybody. */
extern bool isLockUseless;

/* Runs until end(). `begin` is what it does first, and what it returns is told to the test. */
class OtherProcess {
  public:
    explicit OtherProcess(const std::function<char()> &begin) {
        int answer[2];
        if (pipe(answer) != 0) {
            return;
        }
        std::fflush(nullptr);
        id_ = fork();
        if (id_ == 0) {
            const char said = begin();
            if (write(answer[1], &said, 1) == 1) {
                pause();
            }
            _exit(1);
        }
        close(answer[1]);
        answer_ = answer[0];
    }
    ~OtherProcess() { end(); }
    OtherProcess(const OtherProcess &) = delete;
    OtherProcess &operator=(const OtherProcess &) = delete;

    /* What `begin` returned. */
    char answer() {
        if (said_ == 0 && read(answer_, &said_, 1) != 1) {
            said_ = '?';
        }
        return said_;
    }

    /* As the console does it: nothing of the process is tidied up. */
    void end() {
        if (id_ > 0) {
            kill(id_, SIGKILL);
            waitpid(id_, nullptr, 0);
            close(answer_);
            id_ = 0;
        }
    }

    [[nodiscard]] pid_t id() const { return id_; }

  private:
    pid_t id_ = 0;
    int answer_ = -1;
    char said_ = 0;
};
