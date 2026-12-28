#include "check.hpp"
#include "http_client.hpp"

#include <memory>
#include <optional>
#include <vector>

using namespace ol::loader;

namespace {

HttpAnswer tellPath(const HttpRequest &request) {
    if (request.path == "/stream") {
        return {.isStream = true};
    }
    return {.body = std::string(request.method) + " " + std::string(request.path)};
}

bool has(const std::string &text, const std::string &part) {
    return text.find(part) != std::string::npos;
}

} // namespace

TEST(answersARequest) {
    HttpServer server(0, tellPath);
    CHECK(server.port() != 0);
    HttpClient client(server.port());
    CHECK(client.isConnected());
    client.get("/v1/page?path=self_menu");
    const std::string &text = client.received(server);
    CHECK(text.starts_with("HTTP/1.1 200 OK\r\n"));
    CHECK(has(text, "Content-Length: 12\r\n"));
    CHECK(text.ends_with("\r\n\r\nGET /v1/page"));
    CHECK(client.isOver());
    CHECK_EQUAL(server.connections(), size_t{0});
}

TEST(waitsForTheRestOfARequest) {
    HttpServer server(0, tellPath);
    HttpClient client(server.port());
    client.send("GET /a HT");
    CHECK(client.received(server).empty());
    CHECK(!client.isOver());
    client.send("TP/1.1\r\n\r\n");
    CHECK(client.received(server).ends_with("GET /a"));
}

TEST(refusesWhatIsNoRequest) {
    HttpServer server(0, tellPath);
    const std::string wrong[] = {"hello\r\n\r\n", "GET /a\r\n\r\n", "GET a HTTP/1.1\r\n\r\n", "\r\n\r\n",
                                 "GET /" + std::string(HttpServer::longestRequest, 'a')};
    for (const std::string &text : wrong) {
        HttpClient client(server.port());
        client.send(text);
        CHECK(client.received(server).starts_with("HTTP/1.1 400 "));
    }
}

TEST(closesAConnectionThatSaysNothing) {
    HttpServer server(0, tellPath, std::chrono::milliseconds{5});
    HttpClient client(server.port());
    CHECK(client.received(server).empty());
    CHECK(client.isOver());
    CHECK_EQUAL(server.connections(), size_t{0});
}

TEST(sendsEventsToStreamsOnly) {
    HttpServer server(0, tellPath);
    HttpClient stream(server.port());
    HttpClient other(server.port());
    stream.get("/stream");
    CHECK(has(stream.received(server), "Content-Type: text/event-stream\r\n"));
    server.sendEvent("value", R"({"row":"god_mode"})");
    CHECK(stream.received(server).ends_with("event: value\ndata: {\"row\":\"god_mode\"}\n\n"));
    CHECK(!stream.isOver());
    CHECK(other.received(server).empty());
}

/* A stream has no end, so it must not time out like a request. */
TEST(keepsAStreamOpen) {
    HttpServer server(0, tellPath, std::chrono::milliseconds{5});
    HttpClient stream(server.port());
    stream.get("/stream");
    stream.received(server);
    stream.received(server);
    CHECK(!stream.isOver());
    CHECK_EQUAL(server.connections(), size_t{1});
}

TEST(forgetsAStreamThatLeft) {
    HttpServer server(0, tellPath);
    {
        HttpClient stream(server.port());
        stream.get("/stream");
        stream.received(server);
        CHECK_EQUAL(server.connections(), size_t{1});
    }
    for (int32_t i = 0; i < 5; i++) {
        usleep(1000);
        server.sendEvent("value", "{}");
        server.poll();
    }
    CHECK_EQUAL(server.connections(), size_t{0});
}

/* One that never reads must not fill the memory. */
TEST(dropsAStreamThatDoesNotRead) {
    HttpServer server(0, tellPath);
    HttpClient stream(server.port());
    stream.get("/stream");
    stream.received(server);
    const std::string much(100'000, 'a');
    for (int32_t i = 0; i < 200 && server.connections() > 0; i++) {
        server.sendEvent("value", much);
        server.poll();
    }
    CHECK_EQUAL(server.connections(), size_t{0});
}

TEST(leavesRoomForRequestsBesideTheStreams) {
    HttpServer server(0, tellPath);
    std::vector<std::unique_ptr<HttpClient>> streams;
    for (size_t i = 0; i < HttpServer::mostStreams; i++) {
        streams.push_back(std::make_unique<HttpClient>(server.port()));
        streams.back()->get("/stream");
        CHECK(has(streams.back()->received(server), "200 OK"));
    }
    HttpClient oneMore(server.port());
    oneMore.get("/stream");
    CHECK(oneMore.received(server).starts_with("HTTP/1.1 503 "));
    HttpClient request(server.port());
    request.get("/a");
    CHECK(request.received(server).ends_with("GET /a"));
}

TEST(readsTheBodyOfARequest) {
    HttpServer server(0, [](const HttpRequest &request) { return HttpAnswer{.body = request.body}; });
    HttpClient client(server.port());
    client.send("POST /a HTTP/1.1\r\ncontent-LENGTH: 5\r\n\r\nab");
    CHECK(client.received(server).empty());
    client.send("cde");
    CHECK(client.received(server).ends_with("\r\n\r\nabcde"));
    HttpClient tooLong(server.port());
    tooLong.send("POST /a HTTP/1.1\r\nContent-Length: 99999999999999999999\r\n\r\nab");
    CHECK(!tooLong.isOver());
}

TEST(answersLater) {
    uint32_t ticket = 0;
    HttpServer server(
        0,
        [&](const HttpRequest &request) -> std::optional<HttpAnswer> {
            ticket = request.ticket;
            return std::nullopt;
        },
        std::chrono::milliseconds{5});
    HttpClient client(server.port());
    client.get("/a");
    CHECK(client.received(server).empty());
    CHECK(!client.isOver());
    server.answerLater(ticket + 1, {.body = "wrong"});
    server.answerLater(ticket, {.body = "right"});
    CHECK(client.received(server).ends_with("\r\n\r\nright"));
}

TEST(sendsALongAnswerInParts) {
    const std::string much(2'000'000, 'a');
    HttpServer server(0, [&](const HttpRequest & /*request*/) { return HttpAnswer{.body = much}; });
    HttpClient client(server.port());
    client.get("/a");
    for (int32_t i = 0; i < 50 && !client.isOver(); i++) {
        client.received(server);
    }
    CHECK(client.received(server).ends_with("\r\n\r\n" + much));
}

TEST(letsWebPagesFromAnywhereIn) {
    HttpServer server(0, tellPath);
    HttpClient client(server.port());
    client.get("/a");
    CHECK(has(client.received(server), "Access-Control-Allow-Origin: *\r\n"));
}
