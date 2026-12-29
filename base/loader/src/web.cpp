#include "ol_loader/web.hpp"

#include <algorithm>
#include <array>
#include <iterator>
#include <utility>

#include <dlfcn.h>
#include <pthread.h>
#include <strings.h>
#include <sys/mman.h>

#include "ol_loader/authorities.hpp"
#include "ol_loader/log.hpp"

namespace ol::loader {

namespace {

int32_t acceptCertificate() {
    return 0;
}

template <typename Function> bool find(void *library, const char *name, Function *&out) {
    out = reinterpret_cast<Function *>(library != nullptr ? dlsym(library, name) : nullptr);
    if (out == nullptr) {
        log("web: ", name, " was not found");
    }
    return out != nullptr;
}

/* Nothing ends the network again, and it is not known what the system says to a second start. The look for a new
 * version and an installation can both come here at the same time. */
int32_t (*systemNetInit)();
int32_t startNet() {
    static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
    static bool isStarted;
    pthread_mutex_lock(&lock);
    const int32_t error = isStarted ? 0 : systemNetInit();
    isStarted = error >= 0;
    pthread_mutex_unlock(&lock);
    return error;
}

/* Something of the system that has to be given back. */
class Taken {
  public:
    Taken(int32_t id, int32_t (*giveBack)(int32_t id)) : id_(id), giveBack_(giveBack) {}
    ~Taken() {
        if (id_ >= 0) {
            giveBack_(id_);
        }
    }

    Taken(const Taken &) = delete;
    Taken &operator=(const Taken &) = delete;

    [[nodiscard]] int32_t id() const { return id_; }

  private:
    int32_t id_;
    int32_t (*giveBack_)(int32_t id);
};

WebFile failed(const char *problem, int32_t error, WebResult result = WebResult::NoAnswer) {
    WebFile file;
    file.result = result;
    file.problem = problem;
    file.error = error;
    return file;
}

/* Whom the library believes. Before the settings are made, or they do not have them: on the console, every server was
 * refused then. */
int32_t loadAuthorities(const WebLibrary &web, int32_t http) {
    std::array<WebData, std::size(authorities)> data;
    std::array<const WebData *, std::size(authorities)> list;
    for (size_t i = 0; i < data.size(); i++) {
        data[i] = {.text = authorities[i], .size = std::string_view(authorities[i]).size()};
        list[i] = &data[i];
    }
    return web.loadAuthorities(http, static_cast<int32_t>(list.size()), list.data(), nullptr, nullptr);
}

/* How the library treats the certificate of the server. Returns the step that failed, or nullptr. Without the callback,
 * the library itself ends a connection that does not pass the checks. */
const char *setTrust(const WebLibrary &web, int32_t settings, bool isRelease, int32_t &error) {
    constexpr uint32_t server = 0x01;
    constexpr uint32_t checks =
        server | refusal::wrongName | refusal::over | refusal::notBegun | refusal::unknownAuthority; /* the same bits */
    if (!isRelease) {
        error = web.setSslCallback(settings, acceptCertificate, nullptr);
        return error < 0 ? "certificates" : nullptr;
    }
    error = web.setChecks(settings, checks);
    return error < 0 ? "checks of the server" : nullptr;
}

/* What it means that a request for a release was not sent. */
WebFile notSent(const WebLibrary &web, int32_t request, int32_t error) {
    constexpr auto certificate = static_cast<int32_t>(0x80435060);
    constexpr auto handshake = static_cast<int32_t>(0x80435061);
    int32_t number = 0;
    uint32_t reasons = 0;
    if (web.sslError(request, &number, &reasons) < 0) {
        reasons = 0;
    }
    const bool isRefused = reasons != 0 || error == certificate || error == handshake;
    WebFile file =
        isRefused ? failed("the server did not prove who it is", error, WebResult::Refused) : failed("sending", error);
    file.refusal = reasons;
    return file;
}

/* The header that says where the file is, or nothing. */
std::string locationOf(const WebLibrary &web, int32_t request) {
    constexpr std::string_view name = "location:";
    char *text = nullptr;
    size_t size = 0;
    if (web.headers(request, &text, &size) < 0 || !text) {
        return {};
    }
    std::string_view rest(text, size);
    while (!rest.empty()) {
        std::string_view line = rest.substr(0, rest.find('\n'));
        rest.remove_prefix(std::min(rest.size(), line.size() + 1));
        if (line.size() > name.size() && strncasecmp(line.data(), name.data(), name.size()) == 0) {
            line.remove_prefix(name.size());
            line.remove_prefix(std::min(line.size(), line.find_first_not_of(" \t")));
            return std::string(line.substr(0, line.find_first_of(std::string_view("\r\0 ", 3))));
        }
    }
    return {};
}

WebFile readAnswer(const WebLibrary &web, int32_t request, const WebRequest &wanted) {
    constexpr size_t mostAtOnce = size_t{64} * 1024;
    const ReleaseRules *const release = wanted.release;
    int32_t isMissing = 1;
    uint64_t promised = 0;
    const bool isKnown = release && web.length(request, &isMissing, &promised) >= 0 && isMissing == 0;
    if (isKnown && promised > wanted.most) {
        return failed("size of the file", static_cast<int32_t>(promised), WebResult::TooLarge);
    }
    const size_t limit = isKnown ? static_cast<size_t>(promised) : wanted.most;
    WebFile file;
    if (!file.room.take(limit + 1)) { /* one more, to see that nothing follows */
        return failed("memory for the file", static_cast<int32_t>(limit), WebResult::NoMemory);
    }
    const std::span<uint8_t> room = file.room.all();
    size_t length = 0;
    for (;;) {
        if (release && std::chrono::steady_clock::now() >= release->end) {
            return failed("time", static_cast<int32_t>(length), WebResult::TooSlow);
        }
        const int32_t size = web.read(request, room.data() + length, std::min(limit + 1 - length, mostAtOnce));
        if (size < 0) {
            return failed("reading", size, WebResult::CutOff);
        }
        if (size == 0) {
            break;
        }
        length += static_cast<size_t>(size);
        if (length > limit) {
            return failed("size of the answer", static_cast<int32_t>(length), WebResult::TooLarge);
        }
        if (isKnown && release->percent) {
            release->percent->store(static_cast<int32_t>(length * 100 / limit), std::memory_order_relaxed);
        }
    }
    if (isKnown && length < limit) {
        return failed("a part is missing", static_cast<int32_t>(limit - length), WebResult::CutOff);
    }
    file.room.setUsed(length);
    return file;
}

} // namespace

FileRoom::FileRoom(FileRoom &&other) noexcept
    : start_(std::exchange(other.start_, nullptr)), size_(std::exchange(other.size_, 0)),
      used_(std::exchange(other.used_, 0)) {}

FileRoom &FileRoom::operator=(FileRoom &&other) noexcept {
    std::swap(start_, other.start_);
    std::swap(size_, other.size_);
    std::swap(used_, other.used_);
    return *this;
}

bool FileRoom::take(size_t size) {
    release();
    void *const start = mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
    if (start == MAP_FAILED) {
        return false;
    }
    start_ = static_cast<uint8_t *>(start);
    size_ = size;
    return true;
}

void FileRoom::release() {
    if (start_) {
        munmap(start_, size_);
    }
    start_ = nullptr;
    size_ = 0;
    used_ = 0;
}

bool openWeb(WebLibrary &web, bool forReleases) {
    void *const net = dlopen("libSceNet.sprx", RTLD_LAZY);
    void *const ssl = dlopen("libSceSsl.sprx", RTLD_LAZY);
    void *const http = dlopen("libSceHttp.sprx", RTLD_LAZY);
    web.netInit = startNet;
    return find(net, "sceNetInit", systemNetInit) && find(net, "sceNetPoolCreate", web.poolCreate) &&
           find(net, "sceNetPoolDestroy", web.poolDestroy) && find(ssl, "sceSslInit", web.sslInit) &&
           find(ssl, "sceSslTerm", web.sslTerm) && find(http, "sceHttpInit", web.httpInit) &&
           find(http, "sceHttpTerm", web.httpTerm) && find(http, "sceHttpCreateTemplate", web.createTemplate) &&
           find(http, "sceHttpDeleteTemplate", web.deleteTemplate) &&
           find(http, "sceHttpsSetSslCallback", web.setSslCallback) &&
           find(http, "sceHttpSetResponseHeaderMaxSize", web.setHeaderSize) &&
           find(http, "sceHttpSetResolveTimeOut", web.setResolveTimeout) &&
           find(http, "sceHttpSetConnectTimeOut", web.setConnectTimeout) &&
           find(http, "sceHttpSetSendTimeOut", web.setSendTimeout) &&
           find(http, "sceHttpSetRecvTimeOut", web.setReceiveTimeout) &&
           find(http, "sceHttpCreateConnectionWithURL", web.createConnection) &&
           find(http, "sceHttpDeleteConnection", web.deleteConnection) &&
           find(http, "sceHttpCreateRequestWithURL", web.createRequest) &&
           find(http, "sceHttpDeleteRequest", web.deleteRequest) && find(http, "sceHttpSendRequest", web.send) &&
           find(http, "sceHttpGetStatusCode", web.status) && find(http, "sceHttpReadData", web.read) &&
           (!forReleases ||
            (find(http, "sceHttpSetAutoRedirect", web.setRedirect) &&
             find(http, "sceHttpGetAllResponseHeaders", web.headers) &&
             find(http, "sceHttpGetResponseContentLength", web.length) &&
             find(http, "sceHttpsLoadCert", web.loadAuthorities) && find(http, "sceHttpsEnableOption", web.setChecks) &&
             find(http, "sceHttpsGetSslError", web.sslError)));
}

WebFile getFile(const WebLibrary &web, const WebRequest &wanted) {
    constexpr int32_t poolSize = 128 * 1024;
    constexpr size_t heapSize = size_t{512} * 1024;
    constexpr size_t headerSize = size_t{64} * 1024; /* GitHub sends more than the usual room */
    constexpr int32_t version11 = 2;
    constexpr int32_t get = 0;
    constexpr int32_t fine = 200;
    constexpr int32_t firstMoved = 301;
    constexpr int32_t lastMoved = 308;
    constexpr int32_t notFound = 404;
    constexpr uint32_t patience = 10'000'000; /* microseconds, for each step */

    if (const int32_t error = web.netInit(); error < 0) {
        return failed("network", error);
    }
    const Taken pool(web.poolCreate("version", poolSize, 0), web.poolDestroy);
    if (pool.id() < 0) {
        return failed("network memory", pool.id());
    }
    const Taken ssl(web.sslInit(heapSize), web.sslTerm);
    if (ssl.id() < 0) {
        return failed("encryption", ssl.id());
    }
    const Taken http(web.httpInit(pool.id(), ssl.id(), heapSize), web.httpTerm);
    if (http.id() < 0) {
        return failed("web library", http.id());
    }
    if (wanted.release && wanted.release->test != WebTest::NoAuthorities) {
        if (const int32_t error = loadAuthorities(web, http.id()); error < 0) {
            return failed("authorities", error, WebResult::NoCheck);
        }
    }
    const Taken settings(web.createTemplate(http.id(), "version-check/1.0", version11, 1), web.deleteTemplate);
    if (settings.id() < 0) {
        return failed("web settings", settings.id());
    }
    int32_t trustError = 0;
    if (const char *const problem = setTrust(web, settings.id(), wanted.release != nullptr, trustError)) {
        return failed(problem, trustError, wanted.release ? WebResult::NoCheck : WebResult::NoAnswer);
    }
    if (const int32_t error = web.setHeaderSize(settings.id(), headerSize); error < 0) {
        return failed("header size", error);
    }
    if (const int32_t error = wanted.release ? web.setRedirect(settings.id(), 0) : 0; error < 0) {
        return failed("redirects", error);
    }
    web.setResolveTimeout(settings.id(), patience);
    web.setConnectTimeout(settings.id(), patience);
    web.setSendTimeout(settings.id(), patience);
    web.setReceiveTimeout(settings.id(), patience);
    const Taken connection(web.createConnection(settings.id(), wanted.address, 0), web.deleteConnection);
    if (connection.id() < 0) {
        return failed("connection", connection.id());
    }
    const Taken request(web.createRequest(connection.id(), get, wanted.address, 0), web.deleteRequest);
    if (request.id() < 0) {
        return failed("request", request.id());
    }
    if (const int32_t error = web.send(request.id(), nullptr, 0); error < 0) {
        return wanted.release ? notSent(web, request.id(), error) : failed("sending", error);
    }
    if (wanted.release && wanted.release->test != WebTest::None) {
        return failed("a server that has to be refused was believed", 0, WebResult::Believed);
    }
    int32_t status = 0;
    if (const int32_t error = web.status(request.id(), &status); error < 0) {
        return failed("status", error);
    }
    if (wanted.release && status >= firstMoved && status <= lastMoved) {
        WebFile moved = failed("moved", status, WebResult::Moved);
        moved.location = locationOf(web, request.id());
        return moved;
    }
    if (status != fine) {
        return failed("answer of the server", status, status == notFound ? WebResult::NotFound : WebResult::NoAnswer);
    }
    return readAnswer(web, request.id(), wanted);
}

} // namespace ol::loader
