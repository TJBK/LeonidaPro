#include "ol_loader/update.hpp"

#include <array>

#include <dlfcn.h>
#include <pthread.h>

#include "ol/update.hpp"
#include "ol_loader/log.hpp"

namespace ol::loader {

namespace {

/* Takes any certificate, as the system's library brings none to check against. What comes back is only read as a
 * version number, so the worst that a wrong server can do is to name one that is not there. */
int32_t acceptCertificate() {
    return 0;
}

template <typename Function> bool find(void *library, const char *name, Function *&out) {
    out = reinterpret_cast<Function *>(library != nullptr ? dlsym(library, name) : nullptr);
    if (out == nullptr) {
        log("update: ", name, " was not found");
    }
    return out != nullptr;
}

bool openWeb(WebLibrary &web) {
    void *const net = dlopen("libSceNet.sprx", RTLD_LAZY);
    void *const ssl = dlopen("libSceSsl.sprx", RTLD_LAZY);
    void *const http = dlopen("libSceHttp.sprx", RTLD_LAZY);
    return find(net, "sceNetInit", web.netInit) && find(net, "sceNetPoolCreate", web.poolCreate) &&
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
           find(http, "sceHttpGetStatusCode", web.status) && find(http, "sceHttpReadData", web.read);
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

} // namespace

WebAnswer askForVersion(const WebLibrary &web, const char *address) {
    constexpr int32_t poolSize = 128 * 1024;
    constexpr size_t heapSize = size_t{512} * 1024;
    constexpr size_t headerSize = size_t{64} * 1024; /* GitHub sends more than the usual room */
    constexpr int32_t version11 = 2;
    constexpr int32_t get = 0;
    constexpr int32_t fine = 200;
    constexpr uint32_t patience = 10'000'000; /* microseconds, for each step */
    const auto failed = [](const char *problem, int32_t error) {
        return WebAnswer{.problem = problem, .error = error};
    };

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
    const Taken settings(web.createTemplate(http.id(), "version-check/1.0", version11, 1), web.deleteTemplate);
    if (settings.id() < 0) {
        return failed("web settings", settings.id());
    }
    if (const int32_t error = web.setSslCallback(settings.id(), acceptCertificate, nullptr); error < 0) {
        return failed("certificates", error);
    }
    if (const int32_t error = web.setHeaderSize(settings.id(), headerSize); error < 0) {
        return failed("header size", error);
    }
    web.setResolveTimeout(settings.id(), patience);
    web.setConnectTimeout(settings.id(), patience);
    web.setSendTimeout(settings.id(), patience);
    web.setReceiveTimeout(settings.id(), patience);
    const Taken connection(web.createConnection(settings.id(), address, 0), web.deleteConnection);
    if (connection.id() < 0) {
        return failed("connection", connection.id());
    }
    const Taken request(web.createRequest(connection.id(), get, address, 0), web.deleteRequest);
    if (request.id() < 0) {
        return failed("request", request.id());
    }
    if (const int32_t error = web.send(request.id(), nullptr, 0); error < 0) {
        return failed("sending", error);
    }
    int32_t status = 0;
    if (const int32_t error = web.status(request.id(), &status); error < 0) {
        return failed("status", error);
    }
    if (status != fine) {
        return failed("answer of the server", status);
    }
    std::array<char, 64> text = {}; /* a version is far shorter */
    size_t length = 0;
    while (length < text.size()) {
        const int32_t size = web.read(request.id(), text.data() + length, text.size() - length);
        if (size < 0) {
            return failed("reading", size);
        }
        if (size == 0) {
            break;
        }
        length += static_cast<size_t>(size);
    }
    const int32_t version = length < text.size() ? versionNumber(text.data(), length) : 0;
    return version != 0 ? WebAnswer{.version = version}
                        : failed("no version in the answer", static_cast<int32_t>(length));
}

bool isUpdateCheckOn(std::string_view settings) {
    constexpr std::string_view off = "update_check=0";
    for (size_t at = settings.find(off); at != std::string_view::npos; at = settings.find(off, at + 1)) {
        if (at == 0 || settings[at - 1] == '\n') {
            return false;
        }
    }
    return true;
}

void *UpdateCheck::run(void *self) {
    auto &check = *static_cast<UpdateCheck *>(self);
    check.answer_ = askForVersion(check.web_, check.address_.c_str());
    check.isDone_.store(true, std::memory_order_release);
    return nullptr;
}

bool UpdateCheck::start(const char *address) {
    constexpr size_t stackSize = size_t{1024} * 1024;
    address_ = address;
    if (!openWeb(web_)) {
        return false;
    }
    pthread_t thread = {};
    pthread_attr_t options;
    if (pthread_attr_init(&options) != 0) {
        return false;
    }
    pthread_attr_setstacksize(&options, stackSize);
    pthread_attr_setdetachstate(&options, PTHREAD_CREATE_DETACHED);
    const int error = pthread_create(&thread, &options, run, this);
    pthread_attr_destroy(&options);
    if (error != 0) {
        log("update: no thread for it, error ", error);
    }
    return error == 0;
}

std::optional<WebAnswer> UpdateCheck::poll() {
    if (!isDone_.load(std::memory_order_acquire)) {
        return std::nullopt;
    }
    isDone_.store(false, std::memory_order_relaxed);
    return answer_;
}

} // namespace ol::loader
