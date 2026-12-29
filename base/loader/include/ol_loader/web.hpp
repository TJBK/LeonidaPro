#pragma once

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

/* Gets files from the web with the libraries of the system. */

namespace ol::loader {

/* As the system's library takes a certificate. */
struct WebData {
    const char *text;
    size_t size;
};

/* The system's libraries for the web. Opened only for this, so that the menu also loads without them. */
struct WebLibrary {
    int32_t (*netInit)();
    int32_t (*poolCreate)(const char *name, int32_t size, int32_t flags);
    int32_t (*poolDestroy)(int32_t pool);
    int32_t (*sslInit)(size_t size);
    int32_t (*sslTerm)(int32_t ssl);
    int32_t (*httpInit)(int32_t pool, int32_t ssl, size_t size);
    int32_t (*httpTerm)(int32_t http);
    int32_t (*createTemplate)(int32_t http, const char *agent, int32_t version, int32_t usesProxy);
    int32_t (*deleteTemplate)(int32_t settings);
    int32_t (*setSslCallback)(int32_t settings, int32_t (*callback)(), void *data);
    int32_t (*setHeaderSize)(int32_t settings, size_t size);
    int32_t (*setResolveTimeout)(int32_t id, uint32_t microseconds);
    int32_t (*setConnectTimeout)(int32_t id, uint32_t microseconds);
    int32_t (*setSendTimeout)(int32_t id, uint32_t microseconds);
    int32_t (*setReceiveTimeout)(int32_t id, uint32_t microseconds);
    int32_t (*createConnection)(int32_t settings, const char *address, int32_t staysOpen);
    int32_t (*deleteConnection)(int32_t connection);
    int32_t (*createRequest)(int32_t connection, int32_t method, const char *address, uint64_t length);
    int32_t (*deleteRequest)(int32_t request);
    int32_t (*send)(int32_t request, const void *data, size_t size);
    int32_t (*status)(int32_t request, int32_t *status);
    int32_t (*read)(int32_t request, void *data, size_t size);

    /* Only for a WebRequest with a release. */
    int32_t (*loadAuthorities)(int32_t http, int32_t count, const WebData *const *list, const WebData *own,
                               const WebData *key);
    int32_t (*setChecks)(int32_t settings, uint32_t checks);
    int32_t (*sslError)(int32_t request, int32_t *error, uint32_t *reasons);
    int32_t (*setRedirect)(int32_t settings, int32_t isOn);
    int32_t (*headers)(int32_t request, char **text, size_t *size);
    int32_t (*length)(int32_t request, int32_t *isMissing, uint64_t *length);
};

/* Room for a file. Unlike std::string, it tells when the console has no memory left, and gives all of it back. */
class FileRoom {
  public:
    FileRoom() = default;
    ~FileRoom() { release(); }
    FileRoom(FileRoom &&other) noexcept;
    FileRoom &operator=(FileRoom &&other) noexcept;

    bool take(size_t size);
    void release();

    /* The first `size` bytes are the file. */
    void setUsed(size_t size) { used_ = size; }

    [[nodiscard]] std::span<uint8_t> all() const { return {start_, size_}; }
    [[nodiscard]] std::span<const uint8_t> file() const { return {start_, used_}; }
    [[nodiscard]] std::string_view text() const { return {reinterpret_cast<const char *>(start_), used_}; }

  private:
    uint8_t *start_ = nullptr;
    size_t size_ = 0;
    size_t used_ = 0;
};

enum class WebResult : uint8_t {
    Fine,
    Moved, /* only for a release: see WebFile::location */
    NoAnswer,
    NoCheck,  /* the library does not take the checks or the authorities */
    Refused,  /* the server did not prove who it is: see WebFile::refusal */
    Believed, /* only for a WebTest, which has to be refused */
    NotFound,
    TooSlow,
    CutOff,
    TooLarge,
    NoMemory,
};

/* Why a server was refused, as sceHttpsGetSslError says it. Several can be true at once. */
namespace refusal {

inline constexpr uint32_t wrongName = 0x04;
inline constexpr uint32_t over = 0x08; /* by the clock of the console */
inline constexpr uint32_t notBegun = 0x10;
inline constexpr uint32_t unknownAuthority = 0x20;

} // namespace refusal

/* A request that a library which checks has to refuse. Nothing is read when it does not. */
enum class WebTest : uint8_t {
    None,
    NoAuthorities, /* without any authority */
    WrongName,     /* as for a file, to a server that has another name */
};

/* What is different for a file of a release: the server has to prove who it is, with the authorities in
 * authorities.hpp, where the server sends us is looked at before we go there, and the server says how large the file
 * is. */
struct ReleaseRules {
    std::chrono::steady_clock::time_point end;
    std::atomic<int32_t> *percent = nullptr;
    WebTest test = WebTest::None;
};

struct WebRequest {
    const char *address;
    size_t most; /* bytes. More is a failure */
    const ReleaseRules *release = nullptr;
};

struct WebFile {
    WebResult result = WebResult::Fine;
    FileRoom room;
    std::string location;
    const char *problem = nullptr; /* the step that failed */
    int32_t error = 0;             /* of the system, or the status of the web server */
    uint32_t refusal = 0;          /* see namespace refusal */
};

/* To be called on the thread that works with the game: opening libraries uses the same way into the system, which two
 * threads must not do at once. `forReleases` also asks for what only a release needs. */
bool openWeb(WebLibrary &web, bool forReleases);

/* Takes some seconds. Gives everything back that it took. The certificate of the server is only checked for a request
 * with a release. For any other, whoever is between the console and the server can send something else. */
WebFile getFile(const WebLibrary &web, const WebRequest &wanted);

} // namespace ol::loader
