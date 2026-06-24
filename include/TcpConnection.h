#pragma once

#include "Channel.h"
#include "EventLoop.h"
#include "Http.h"
#include "ThreadPool.h"

#include <chrono>
#include <functional>
#include <memory>
#include <mutex>
#include <string>

class TcpConnection : public std::enable_shared_from_this<TcpConnection> {
public:
    using CloseCallback = std::function<void(int)>;

    TcpConnection(EventLoop* loop, int fd, ThreadPool* workerPool, const StaticFileService* fileService);
    ~TcpConnection();

    TcpConnection(const TcpConnection&) = delete;
    TcpConnection& operator=(const TcpConnection&) = delete;

    void connectEstablished();
    void closeNow();
    void setCloseCallback(CloseCallback cb);
    int fd() const;
    std::chrono::steady_clock::time_point lastActive() const;

private:
    void handleRead();
    void handleWrite();
    void handleClose();
    void handleError();
    void sendInLoop(std::string data, bool closeAfterWrite);
    void processRequest(std::string requestText);

    EventLoop* loop_;
    int fd_;
    ThreadPool* workerPool_;
    const StaticFileService* fileService_;
    std::unique_ptr<Channel> channel_;
    CloseCallback closeCallback_;
    std::string inputBuffer_;
    std::string outputBuffer_;
    mutable std::mutex stateMutex_;
    std::chrono::steady_clock::time_point lastActive_;
    bool closed_ = false;
    bool closeAfterWrite_ = false;
};

