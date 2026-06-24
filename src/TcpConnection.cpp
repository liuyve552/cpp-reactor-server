#include "TcpConnection.h"

#include "Logger.h"
#include "NetworkUtil.h"

#include <cerrno>
#include <cstring>
#include <sys/socket.h>
#include <utility>
#include <unistd.h>

TcpConnection::TcpConnection(EventLoop* loop, int fd, ThreadPool* workerPool, const StaticFileService* fileService)
    : loop_(loop),
      fd_(fd),
      workerPool_(workerPool),
      fileService_(fileService),
      channel_(std::make_unique<Channel>(loop, fd)),
      lastActive_(std::chrono::steady_clock::now()) {}

TcpConnection::~TcpConnection() {
    net::closeFd(fd_);
}

void TcpConnection::connectEstablished() {
    std::weak_ptr<TcpConnection> weakSelf = shared_from_this();
    channel_->setReadCallback([weakSelf]() {
        if (auto self = weakSelf.lock()) {
            self->handleRead();
        }
    });
    channel_->setWriteCallback([weakSelf]() {
        if (auto self = weakSelf.lock()) {
            self->handleWrite();
        }
    });
    channel_->setCloseCallback([weakSelf]() {
        if (auto self = weakSelf.lock()) {
            self->handleClose();
        }
    });
    channel_->setErrorCallback([weakSelf]() {
        if (auto self = weakSelf.lock()) {
            self->handleError();
        }
    });
    channel_->enableReading();
}

void TcpConnection::closeNow() {
    loop_->queueInLoop([weakSelf = weak_from_this()]() {
        if (auto self = weakSelf.lock()) {
            self->handleClose();
        }
    });
}

void TcpConnection::setCloseCallback(CloseCallback cb) {
    closeCallback_ = std::move(cb);
}

int TcpConnection::fd() const {
    return fd_;
}

std::chrono::steady_clock::time_point TcpConnection::lastActive() const {
    std::lock_guard<std::mutex> lock(stateMutex_);
    return lastActive_;
}

void TcpConnection::handleRead() {
    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        lastActive_ = std::chrono::steady_clock::now();
    }

    char buffer[4096];
    while (true) {
        ssize_t n = ::read(fd_, buffer, sizeof(buffer));
        if (n > 0) {
            inputBuffer_.append(buffer, static_cast<size_t>(n));
            continue;
        }

        if (n == 0) {
            handleClose();
            return;
        }

        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            break;
        }
        if (errno == EINTR) {
            continue;
        }

        LOG_WARN(net::errnoMessage("read failed"));
        handleClose();
        return;
    }

    auto headerEnd = inputBuffer_.find("\r\n\r\n");
    if (headerEnd == std::string::npos) {
        if (inputBuffer_.size() > 8192) {
            HttpResponse response;
            response.statusCode = 413;
            response.statusText = "Payload Too Large";
            response.contentType = "text/plain";
            response.body = "request header too large\n";
            sendInLoop(response.toString(), true);
        }
        return;
    }

    std::string requestText = inputBuffer_.substr(0, headerEnd + 4);
    inputBuffer_.erase(0, headerEnd + 4);
    processRequest(std::move(requestText));
}

void TcpConnection::handleWrite() {
    while (!outputBuffer_.empty()) {
        ssize_t n = ::write(fd_, outputBuffer_.data(), outputBuffer_.size());
        if (n > 0) {
            outputBuffer_.erase(0, static_cast<size_t>(n));
            continue;
        }

        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            break;
        }
        if (n < 0 && errno == EINTR) {
            continue;
        }

        LOG_WARN(net::errnoMessage("write failed"));
        handleClose();
        return;
    }

    if (outputBuffer_.empty()) {
        channel_->disableWriting();
        if (closeAfterWrite_) {
            handleClose();
        }
    }
}

void TcpConnection::handleClose() {
    if (closed_) {
        return;
    }
    closed_ = true;
    channel_->disableAll();
    loop_->removeChannel(channel_.get());
    if (closeCallback_) {
        closeCallback_(fd_);
    }
}

void TcpConnection::handleError() {
    LOG_WARN("connection error fd=" + std::to_string(fd_));
    handleClose();
}

void TcpConnection::sendInLoop(std::string data, bool closeAfterWrite) {
    if (closed_) {
        return;
    }

    closeAfterWrite_ = closeAfterWrite_ || closeAfterWrite;
    outputBuffer_.append(std::move(data));
    if (!channel_->isWriting()) {
        channel_->enableWriting();
    }
    handleWrite();
}

void TcpConnection::processRequest(std::string requestText) {
    workerPool_->submit([weakSelf = weak_from_this(), requestText = std::move(requestText)]() mutable {
        auto self = weakSelf.lock();
        if (!self) {
            return;
        }

        HttpRequest request;
        std::string error;
        HttpResponse response;
        if (!HttpParser::parseRequest(requestText, request, error)) {
            response.statusCode = 400;
            response.statusText = "Bad Request";
            response.contentType = "text/plain";
            response.body = "bad request: " + error + "\n";
            response.keepAlive = false;
        } else {
            response = self->fileService_->handleRequest(request);
        }

        std::string payload = response.toString();
        bool closeAfterWrite = !response.keepAlive;
        self->loop_->queueInLoop([weakSelf, payload = std::move(payload), closeAfterWrite]() mutable {
            if (auto locked = weakSelf.lock()) {
                locked->sendInLoop(std::move(payload), closeAfterWrite);
            }
        });
    });
}

