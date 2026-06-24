#pragma once

#include "Acceptor.h"
#include "EventLoop.h"
#include "Http.h"
#include "TcpConnection.h"
#include "ThreadPool.h"

#include <memory>
#include <string>
#include <unordered_map>

class Server {
public:
    Server(EventLoop* loop, int port, int threadCount, std::string documentRoot, int idleTimeoutSeconds);
    ~Server();

    Server(const Server&) = delete;
    Server& operator=(const Server&) = delete;

    void start();

private:
    void onNewConnection(int fd, const sockaddr_in& peerAddr);
    void removeConnection(int fd);
    void setupIdleTimer();
    void handleIdleTimer();

    EventLoop* loop_;
    Acceptor acceptor_;
    ThreadPool threadPool_;
    StaticFileService fileService_;
    int idleTimeoutSeconds_;
    int timerFd_;
    std::unique_ptr<Channel> timerChannel_;
    std::unordered_map<int, std::shared_ptr<TcpConnection>> connections_;
};

