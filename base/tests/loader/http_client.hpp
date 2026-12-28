#pragma once

#include "ol_loader/http_server.hpp"

#include <array>
#include <string>

#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

/* A program that talks to the server of a test. */
class HttpClient {
  public:
    explicit HttpClient(uint16_t port) : socket_(socket(AF_INET, SOCK_STREAM, 0)) {
        sockaddr_in address = {};
        address.sin_family = AF_INET;
        address.sin_port = htons(port);
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        isConnected_ = connect(socket_.file(), reinterpret_cast<const sockaddr *>(&address), sizeof address) == 0;
        fcntl(socket_.file(), F_SETFL, O_NONBLOCK);
    }

    [[nodiscard]] bool isConnected() const { return isConnected_; }

    void send(const std::string &text) const { ::send(socket_.file(), text.data(), text.size(), 0); }

    void get(const std::string &target) const { send("GET " + target + " HTTP/1.1\r\nHost: test\r\n\r\n"); }

    /* Everything that came so far, after the server had time for it. */
    template <typename Server> const std::string &received(Server &server) {
        constexpr int32_t mostPolls = 20;
        for (int32_t i = 0; i < mostPolls; i++) {
            server.poll();
            std::array<char, 4096> bytes = {};
            ssize_t size = 0;
            while ((size = recv(socket_.file(), bytes.data(), bytes.size(), 0)) > 0) {
                text_.append(bytes.data(), static_cast<size_t>(size));
            }
            isOver_ = isOver_ || size == 0;
            usleep(1000);
        }
        return text_;
    }

    /* Whether the server closed the connection. */
    [[nodiscard]] bool isOver() const { return isOver_; }

  private:
    ol::loader::Socket socket_;
    bool isConnected_ = false;
    bool isOver_ = false;
    std::string text_;
};
