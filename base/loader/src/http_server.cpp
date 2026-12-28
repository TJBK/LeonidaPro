#include "ol_loader/http_server.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <utility>

#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

namespace ol::loader {

namespace {

using namespace std::chrono_literals;

constexpr auto timeBetweenTries = 1s;
constexpr auto timeBetweenSigns = 15s;

/* A stream that takes no more than this is lost. */
constexpr size_t mostWaiting = size_t{256} * 1024;

/* Linux, where the tests may run, has this for each call instead of SO_NOSIGPIPE. */
#ifdef SO_NOSIGPIPE
constexpr int sendFlags = 0;
#else
constexpr int sendFlags = MSG_NOSIGNAL;
#endif

bool hasToWait() {
    return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR;
}

/* It never waits, and a lost connection is an error instead of a signal, which would end the loader. */
bool prepare(const Socket &socket) {
    const int roomToSend = 0x40000; /* so that a picture needs only a few polls; less is fine too */
    setsockopt(socket.file(), SOL_SOCKET, SO_SNDBUF, &roomToSend, sizeof roomToSend);
#ifdef SO_NOSIGPIPE
    const int on = 1;
    if (setsockopt(socket.file(), SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof on) != 0) {
        return false;
    }
#endif
    return fcntl(socket.file(), F_SETFL, O_NONBLOCK) == 0;
}

Socket listenOn(uint16_t port) {
    constexpr int mostWaitingToConnect = 8;
    const int on = 1;
    sockaddr_in address = {};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    Socket listener(socket(AF_INET, SOCK_STREAM, 0));
    const bool isOpen = listener && prepare(listener) &&
                        setsockopt(listener.file(), SOL_SOCKET, SO_REUSEADDR, &on, sizeof on) == 0 &&
                        bind(listener.file(), reinterpret_cast<const sockaddr *>(&address), sizeof address) == 0 &&
                        listen(listener.file(), mostWaitingToConnect) == 0;
    return isOpen ? std::move(listener) : Socket();
}

} // namespace

Socket::~Socket() {
    if (file_ >= 0) {
        close(file_);
    }
}

HttpServer::HttpServer(uint16_t port, Handler handler, std::chrono::milliseconds patience)
    : wantedPort_(port), handler_(std::move(handler)), patience_(patience) {
    openListener();
}

uint16_t HttpServer::port() const {
    sockaddr_in address = {};
    socklen_t size = sizeof address;
    const bool isKnown = listener_ && getsockname(listener_.file(), reinterpret_cast<sockaddr *>(&address), &size) == 0;
    return isKnown ? ntohs(address.sin_port) : 0;
}

void HttpServer::poll() {
    if (!listener_ && Clock::now() >= nextTry_) {
        openListener();
    }
    acceptAll();
    keepStreamsAlive();
    for (Connection &connection : connections_) {
        if (connection.state != State::Answering) {
            read(connection);
        }
        if (connection.state == State::Answering || connection.state == State::Streaming) {
            send(connection);
        }
        const bool hasTime = connection.state == State::Streaming || connection.state == State::Waiting;
        if (!hasTime && Clock::now() >= connection.deadline) {
            connection.state = State::Closed;
        }
    }
    std::erase_if(connections_, [](const Connection &connection) { return connection.state == State::Closed; });
}

void HttpServer::openListener() {
    listener_ = listenOn(wantedPort_);
    nextTry_ = Clock::now() + timeBetweenTries;
}

void HttpServer::acceptAll() {
    while (listener_ && connections_.size() < mostConnections) {
        Socket socket(accept(listener_.file(), nullptr, nullptr));
        if (!socket) {
            /* The console may close it, such as in rest mode. */
            if (!hasToWait() && errno != ECONNABORTED) {
                listener_ = Socket();
            }
            return;
        }
        if (prepare(socket)) {
            connections_.push_back({
                .socket = std::move(socket),
                .deadline = Clock::now() + patience_,
                .ticket = ++tickets_,
            });
        }
    }
}

void HttpServer::read(Connection &connection) {
    std::array<char, 1024> bytes = {};
    while (connection.state != State::Closed) {
        const ssize_t size = recv(connection.socket.file(), bytes.data(), bytes.size(), 0);
        if (size <= 0) {
            if (size == 0 || !hasToWait()) {
                connection.state = State::Closed;
            }
            return;
        }
        if (connection.state != State::Reading) {
            continue; /* there is nothing more to ask for */
        }
        connection.in.append(bytes.data(), static_cast<size_t>(size));
        const size_t length = lengthOfRequest(connection.in).value_or(connection.in.size() + 1);
        if (connection.in.size() >= length || length > longestRequest) {
            handle(connection);
            return;
        }
    }
}

void HttpServer::handle(Connection &connection) {
    const size_t length = lengthOfRequest(connection.in).value_or(longestRequest + 1);
    auto request =
        length <= longestRequest ? parseRequest(std::string_view(connection.in).substr(0, length)) : std::nullopt;
    if (!request) {
        answer(connection, {.status = 400, .body = R"({"ok":false,"error":"bad_request","message":"No request."})"});
        return;
    }
    request->ticket = connection.ticket;
    connection.state = State::Waiting;
    if (const auto now = handler_(*request)) {
        answer(connection, *now);
    }
}

void HttpServer::answer(Connection &connection, const HttpAnswer &answer) const {
    const bool isTooMuch = answer.isStream && streams() >= mostStreams;
    connection.out = writeAnswer(isTooMuch ? HttpAnswer{.status = 503,
                                                        .body = R"({"ok":false,"error":"busy",)"
                                                                R"("message":"Too many listen."})"}
                                           : answer);
    connection.deadline = Clock::now() + patience_;
    connection.state = answer.isStream && !isTooMuch ? State::Streaming : State::Answering;
    send(connection);
}

void HttpServer::answerLater(uint32_t ticket, const HttpAnswer &answer) {
    for (Connection &connection : connections_) {
        if (connection.ticket == ticket && connection.state == State::Waiting) {
            this->answer(connection, answer);
        }
    }
}

void HttpServer::send(Connection &connection) const {
    while (!connection.out.empty()) {
        const ssize_t size = ::send(connection.socket.file(), connection.out.data(), connection.out.size(), sendFlags);
        if (size < 0) {
            const bool isBehind = connection.state == State::Streaming && connection.out.size() > mostWaiting;
            if (!hasToWait() || isBehind) {
                connection.state = State::Closed;
            }
            return;
        }
        connection.out.erase(0, static_cast<size_t>(size));
    }
    if (connection.state == State::Answering) {
        connection.state = State::Closed;
    }
}

void HttpServer::sendEvent(std::string_view name, std::string_view json) {
    for (Connection &connection : connections_) {
        if (connection.state == State::Streaming) {
            connection.out.append("event: ").append(name).append("\ndata: ").append(json).append("\n\n");
        }
    }
}

/* A comment, which programs leave out. A connection that is gone shows when it is sent. */
void HttpServer::keepStreamsAlive() {
    if (Clock::now() < nextSign_) {
        return;
    }
    nextSign_ = Clock::now() + timeBetweenSigns;
    for (Connection &connection : connections_) {
        if (connection.state == State::Streaming) {
            connection.out.append(":\n\n");
        }
    }
}

size_t HttpServer::streams() const {
    return static_cast<size_t>(std::ranges::count(connections_, State::Streaming, &Connection::state));
}

} // namespace ol::loader
