#pragma once

#include "Channel.h"
#include "EventLoop.h"

#include <functional>
#include <memory>
#include <netinet/in.h>

class Acceptor {
public:
    using NewConnectionCallback = std::function<void(int, const sockaddr_in&)>;

    Acceptor(EventLoop* loop, int port, int backlog = 1024);
    ~Acceptor();

    Acceptor(const Acceptor&) = delete;
    Acceptor& operator=(const Acceptor&) = delete;

    void listen();
    void setNewConnectionCallback(NewConnectionCallback cb);

private:
    void handleRead();

    EventLoop* loop_;
    int listenFd_;
    std::unique_ptr<Channel> channel_;
    NewConnectionCallback newConnectionCallback_;
};

