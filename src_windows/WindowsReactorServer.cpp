#define WIN32_LEAN_AND_MEAN
#include "Http.h"
#include "ThreadPool.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>
#include <winsock2.h>
#include <ws2tcpip.h>

namespace {

std::atomic<bool> g_running{true};

struct Options {
    int port = 8080;
    int threads = 4;
    int idleTimeout = 60;
    std::string documentRoot = "static";
};

struct ClientState {
    SOCKET socket = INVALID_SOCKET;
    std::string input;
    std::string output;
    bool processing = false;
    bool closeAfterWrite = false;
    std::chrono::steady_clock::time_point lastActive = std::chrono::steady_clock::now();
};

class WsaSession {
public:
    WsaSession() {
        WSADATA data{};
        if (WSAStartup(MAKEWORD(2, 2), &data) != 0) {
            throw std::runtime_error("WSAStartup failed");
        }
    }
    ~WsaSession() { WSACleanup(); }
};

void logLine(const std::string& message) {
    std::cerr << message << std::endl;
}

int toInt(const char* value, const std::string& name) {
    char* end = nullptr;
    long parsed = std::strtol(value, &end, 10);
    if (end == value || *end != '\0' || parsed <= 0 || parsed > 65535) {
        throw std::invalid_argument("invalid " + name + ": " + value);
    }
    return static_cast<int>(parsed);
}

Options parseOptions(int argc, char* argv[]) {
    Options options;
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        auto requireValue = [&](const std::string& name) -> const char* {
            if (i + 1 >= argc) {
                throw std::invalid_argument("missing value for " + name);
            }
            return argv[++i];
        };

        if (arg == "--port" || arg == "-p") {
            options.port = toInt(requireValue(arg), arg);
        } else if (arg == "--threads" || arg == "-t") {
            options.threads = toInt(requireValue(arg), arg);
        } else if (arg == "--root" || arg == "-r") {
            options.documentRoot = requireValue(arg);
        } else if (arg == "--idle-timeout") {
            options.idleTimeout = toInt(requireValue(arg), arg);
        } else if (arg == "--help" || arg == "-h") {
            std::cout << "Usage: " << argv[0]
                      << " [--port 8080] [--threads 4] [--root static] [--idle-timeout 60]" << std::endl;
            std::exit(0);
        } else {
            throw std::invalid_argument("unknown argument: " + arg);
        }
    }
    return options;
}

void setNonBlocking(SOCKET socket) {
    u_long mode = 1;
    if (ioctlsocket(socket, FIONBIO, &mode) != 0) {
        throw std::runtime_error("ioctlsocket(FIONBIO) failed");
    }
}

SOCKET createListenSocket(int port) {
    SOCKET server = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (server == INVALID_SOCKET) {
        throw std::runtime_error("socket failed");
    }

    BOOL reuse = TRUE;
    setsockopt(server, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&reuse), sizeof(reuse));
    setNonBlocking(server);

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(static_cast<u_short>(port));

    if (bind(server, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR) {
        closesocket(server);
        throw std::runtime_error("bind failed: " + std::to_string(WSAGetLastError()));
    }
    if (listen(server, SOMAXCONN) == SOCKET_ERROR) {
        closesocket(server);
        throw std::runtime_error("listen failed: " + std::to_string(WSAGetLastError()));
    }
    return server;
}

std::string makeBadRequest(const std::string& message) {
    HttpResponse response;
    response.statusCode = 400;
    response.statusText = "Bad Request";
    response.contentType = "text/plain; charset=utf-8";
    response.body = "bad request: " + message + "\n";
    response.keepAlive = false;
    return response.toString();
}

std::string makeTooLarge() {
    HttpResponse response;
    response.statusCode = 413;
    response.statusText = "Payload Too Large";
    response.contentType = "text/plain; charset=utf-8";
    response.body = "request header too large\n";
    response.keepAlive = false;
    return response.toString();
}

void handleSignal(int) {
    g_running.store(false);
}

class WindowsReactorServer {
public:
    explicit WindowsReactorServer(Options options)
        : options_(std::move(options)), fileService_(options_.documentRoot), workers_(static_cast<size_t>(options_.threads)) {}

    void run() {
        std::filesystem::create_directories(options_.documentRoot);
        workers_.start();
        listenSocket_ = createListenSocket(options_.port);
        logLine("reactor_server_windows listening on port " + std::to_string(options_.port));

        while (g_running.load()) {
            fd_set readSet;
            fd_set writeSet;
            FD_ZERO(&readSet);
            FD_ZERO(&writeSet);
            FD_SET(listenSocket_, &readSet);

            {
                std::lock_guard<std::mutex> lock(mutex_);
                for (auto& entry : clients_) {
                    FD_SET(entry.first, &readSet);
                    if (!entry.second.output.empty()) {
                        FD_SET(entry.first, &writeSet);
                    }
                }
            }

            timeval timeout{1, 0};
            int ready = select(0, &readSet, &writeSet, nullptr, &timeout);
            if (ready == SOCKET_ERROR) {
                int err = WSAGetLastError();
                if (err == WSAEINTR) {
                    continue;
                }
                throw std::runtime_error("select failed: " + std::to_string(err));
            }

            if (FD_ISSET(listenSocket_, &readSet)) {
                acceptReadyClients();
            }
            handleReadyClients(readSet, writeSet);
            closeIdleClients();
        }

        shutdownAll();
    }

private:
    void acceptReadyClients() {
        while (true) {
            sockaddr_in peer{};
            int len = sizeof(peer);
            SOCKET client = accept(listenSocket_, reinterpret_cast<sockaddr*>(&peer), &len);
            if (client == INVALID_SOCKET) {
                int err = WSAGetLastError();
                if (err == WSAEWOULDBLOCK) {
                    return;
                }
                logLine("accept failed: " + std::to_string(err));
                return;
            }
            setNonBlocking(client);
            std::lock_guard<std::mutex> lock(mutex_);
            clients_.emplace(client, ClientState{client});
        }
    }

    void handleReadyClients(const fd_set& readSet, const fd_set& writeSet) {
        std::vector<SOCKET> sockets;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            sockets.reserve(clients_.size());
            for (const auto& entry : clients_) {
                sockets.push_back(entry.first);
            }
        }

        for (SOCKET socket : sockets) {
            if (FD_ISSET(socket, &readSet)) {
                readClient(socket);
            }
            if (FD_ISSET(socket, &writeSet)) {
                writeClient(socket);
            }
        }
    }

    void readClient(SOCKET socket) {
        char buffer[4096];
        while (true) {
            int n = recv(socket, buffer, sizeof(buffer), 0);
            if (n > 0) {
                std::lock_guard<std::mutex> lock(mutex_);
                auto it = clients_.find(socket);
                if (it == clients_.end()) {
                    return;
                }
                it->second.input.append(buffer, static_cast<size_t>(n));
                it->second.lastActive = std::chrono::steady_clock::now();
                continue;
            }
            if (n == 0) {
                closeClient(socket);
                return;
            }
            int err = WSAGetLastError();
            if (err == WSAEWOULDBLOCK) {
                break;
            }
            closeClient(socket);
            return;
        }

        std::string request;
        bool tooLarge = false;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            auto it = clients_.find(socket);
            if (it == clients_.end() || it->second.processing) {
                return;
            }
            auto end = it->second.input.find("\r\n\r\n");
            if (end == std::string::npos) {
                tooLarge = it->second.input.size() > 8192;
            } else {
                request = it->second.input.substr(0, end + 4);
                it->second.input.erase(0, end + 4);
                it->second.processing = true;
            }
        }

        if (tooLarge) {
            queueResponse(socket, makeTooLarge(), true);
            return;
        }
        if (!request.empty()) {
            workers_.submit([this, socket, request = std::move(request)]() mutable {
                HttpRequest parsed;
                std::string error;
                std::string payload;
                if (!HttpParser::parseRequest(request, parsed, error)) {
                    payload = makeBadRequest(error);
                } else {
                    payload = fileService_.handleRequest(parsed).toString();
                }
                queueResponse(socket, std::move(payload), true);
            });
        }
    }

    void queueResponse(SOCKET socket, std::string payload, bool closeAfterWrite) {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = clients_.find(socket);
        if (it == clients_.end()) {
            return;
        }
        it->second.output.append(std::move(payload));
        it->second.closeAfterWrite = closeAfterWrite;
        it->second.processing = false;
        it->second.lastActive = std::chrono::steady_clock::now();
    }

    void writeClient(SOCKET socket) {
        std::string chunk;
        bool shouldClose = false;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            auto it = clients_.find(socket);
            if (it == clients_.end() || it->second.output.empty()) {
                return;
            }
            chunk = it->second.output.substr(0, 16384);
        }

        int n = send(socket, chunk.data(), static_cast<int>(chunk.size()), 0);
        if (n == SOCKET_ERROR) {
            int err = WSAGetLastError();
            if (err == WSAEWOULDBLOCK) {
                return;
            }
            closeClient(socket);
            return;
        }

        {
            std::lock_guard<std::mutex> lock(mutex_);
            auto it = clients_.find(socket);
            if (it == clients_.end()) {
                return;
            }
            it->second.output.erase(0, static_cast<size_t>(n));
            it->second.lastActive = std::chrono::steady_clock::now();
            shouldClose = it->second.closeAfterWrite && it->second.output.empty();
        }
        if (shouldClose) {
            closeClient(socket);
        }
    }

    void closeIdleClients() {
        auto now = std::chrono::steady_clock::now();
        std::vector<SOCKET> expired;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            for (const auto& entry : clients_) {
                auto age = std::chrono::duration_cast<std::chrono::seconds>(now - entry.second.lastActive).count();
                if (age > options_.idleTimeout) {
                    expired.push_back(entry.first);
                }
            }
        }
        for (SOCKET socket : expired) {
            closeClient(socket);
        }
    }

    void closeClient(SOCKET socket) {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = clients_.find(socket);
        if (it == clients_.end()) {
            return;
        }
        closesocket(socket);
        clients_.erase(it);
    }

    void shutdownAll() {
        std::lock_guard<std::mutex> lock(mutex_);
        for (const auto& entry : clients_) {
            closesocket(entry.first);
        }
        clients_.clear();
        if (listenSocket_ != INVALID_SOCKET) {
            closesocket(listenSocket_);
            listenSocket_ = INVALID_SOCKET;
        }
    }

    Options options_;
    StaticFileService fileService_;
    ThreadPool workers_;
    SOCKET listenSocket_ = INVALID_SOCKET;
    std::mutex mutex_;
    std::unordered_map<SOCKET, ClientState> clients_;
};

} // namespace

int main(int argc, char* argv[]) {
    try {
        std::signal(SIGINT, handleSignal);
        std::signal(SIGTERM, handleSignal);
        WsaSession wsa;
        Options options = parseOptions(argc, argv);
        WindowsReactorServer server(std::move(options));
        server.run();
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "fatal: " << ex.what() << std::endl;
        return 1;
    }
}