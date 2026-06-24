#include "Server.h"

#include "Logger.h"
#include "NetworkUtil.h"

#include <arpa/inet.h>
#include <chrono>
#include <cstring>
#include <stdexcept>
#include <sys/timerfd.h>
#include <utility>
#include <unistd.h>

Server::Server(EventLoop* loop, int port, int threadCount, std::string documentRoot, int idleTimeoutSeconds)
    : loop_(loop),
      acceptor_(loop, port),
      threadPool_(static_cast<size_t>(threadCount)),
      fileService_(std::move(documentRoot)),
      idleTimeoutSeconds_(idleTimeoutSeconds),
      timerFd_(-1) {
    acceptor_.setNewConnectionCallback([this](int fd, const sockaddr_in& peerAddr) {
        onNewConnection(fd, peerAddr);
    });
}

Server::~Server() {
    if (timerChannel_) {
        timerChannel_->disableAll();
        loop_->removeChannel(timerChannel_.get());
    }
    net::closeFd(timerFd_);
}

void Server::start() {
    threadPool_.start();
    setupIdleTimer();
    acceptor_.listen();
}

void Server::onNewConnection(int fd, const sockaddr_in& peerAddr) {
    char ip[INET_ADDRSTRLEN] = {0};
    ::inet_ntop(AF_INET, &peerAddr.sin_addr, ip, sizeof(ip));
    LOG_INFO("new connection fd=" + std::to_string(fd) + " peer=" + ip + ":" + std::to_string(ntohs(peerAddr.sin_port)));

    auto connection = std::make_shared<TcpConnection>(loop_, fd, &threadPool_, &fileService_);
    connection->setCloseCallback([this](int connFd) {
        removeConnection(connFd);
    });
    connections_[fd] = connection;
    connection->connectEstablished();
}

void Server::removeConnection(int fd) {
    auto it = connections_.find(fd);
    if (it != connections_.end()) {
        LOG_INFO("remove connection fd=" + std::to_string(fd));
        connections_.erase(it);
    }
}

void Server::setupIdleTimer() {
    timerFd_ = ::timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK | TFD_CLOEXEC);
    if (timerFd_ < 0) {
        throw std::runtime_error(net::errnoMessage("timerfd_create failed"));
    }

    itimerspec spec{};
    spec.it_interval.tv_sec = 5;
    spec.it_value.tv_sec = 5;
    if (::timerfd_settime(timerFd_, 0, &spec, nullptr) < 0) {
        throw std::runtime_error(net::errnoMessage("timerfd_settime failed"));
    }

    timerChannel_ = std::make_unique<Channel>(loop_, timerFd_);
    timerChannel_->setReadCallback([this]() { handleIdleTimer(); });
    timerChannel_->enableReading();
}

void Server::handleIdleTimer() {
    uint64_t expirations = 0;
    while (::read(timerFd_, &expirations, sizeof(expirations)) == sizeof(expirations)) {
    }

    auto now = std::chrono::steady_clock::now();
    std::vector<std::shared_ptr<TcpConnection>> expired;
    expired.reserve(connections_.size());

    for (const auto& entry : connections_) {
        auto age = std::chrono::duration_cast<std::chrono::seconds>(now - entry.second->lastActive()).count();
        if (age > idleTimeoutSeconds_) {
            expired.push_back(entry.second);
        }
    }

    for (auto& connection : expired) {
        LOG_INFO("idle timeout fd=" + std::to_string(connection->fd()));
        connection->closeNow();
    }
}

