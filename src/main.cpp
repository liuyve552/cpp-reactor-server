#include "EventLoop.h"
#include "Logger.h"
#include "Server.h"

#include <csignal>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {

EventLoop* gLoop = nullptr;

struct Options {
    int port = 8080;
    int threads = 4;
    int idleTimeout = 60;
    std::string documentRoot = "static";
};

void printUsage(const char* program) {
    std::cout << "Usage: " << program
              << " [--port 8080] [--threads 4] [--root static] [--idle-timeout 60]\n";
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
            printUsage(argv[0]);
            std::exit(0);
        } else {
            throw std::invalid_argument("unknown argument: " + arg);
        }
    }
    return options;
}

void handleSignal(int) {
    if (gLoop) {
        gLoop->quit();
    }
}

} // namespace

int main(int argc, char* argv[]) {
    try {
        Options options = parseOptions(argc, argv);
        std::filesystem::create_directories(options.documentRoot);

        std::signal(SIGINT, handleSignal);
        std::signal(SIGTERM, handleSignal);

        EventLoop loop;
        gLoop = &loop;

        Server server(&loop, options.port, options.threads, options.documentRoot, options.idleTimeout);
        server.start();

        LOG_INFO("reactor_server started on port " + std::to_string(options.port)
                 + ", threads=" + std::to_string(options.threads)
                 + ", root=" + options.documentRoot);

        loop.loop();
        LOG_INFO("reactor_server stopped");
        return 0;
    } catch (const std::exception& ex) {
        LOG_ERROR(ex.what());
        return 1;
    }
}

