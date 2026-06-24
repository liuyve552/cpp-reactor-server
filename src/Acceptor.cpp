#include "Acceptor.h"

#include "Logger.h"
#include "NetworkUtil.h"

#include <arpa/inet.h>
#include <cerrno>
#include <cstring>
#include <sys/socket.h>
#include <utility>
#include <unistd.h>

Acceptor::Acceptor(EventLoop* loop, int port, int backlog)
    : loop_(loop),
      listenFd_(net::createNonblockingListenFd(port, backlog)),
      channel_(std::make_unique<Channel>(loop, listenFd_)) {
    channel_->setReadCallback([this]() { handleRead(); });
}

Acceptor::~Acceptor() {
    channel_->disableAll();
    loop_->removeChannel(channel_.get());
    net::closeFd(listenFd_);
}

void Acceptor::listen() {
    channel_->enableReading();
    LOG_INFO("server is listening");
}

void Acceptor::setNewConnectionCallback(NewConnectionCallback cb) {
    newConnectionCallback_ = std::move(cb);
}

void Acceptor::handleRead() {
    while (true) {
        sockaddr_in peerAddr{};
        socklen_t addrLen = sizeof(peerAddr);
        int connFd = ::accept4(listenFd_, reinterpret_cast<sockaddr*>(&peerAddr), &addrLen, SOCK_NONBLOCK | SOCK_CLOEXEC);

        if (connFd >= 0) {
            if (newConnectionCallback_) {
                newConnectionCallback_(connFd, peerAddr);
            } else {
                net::closeFd(connFd);
            }
            continue;
        }

        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            break;
        }
        if (errno == EINTR) {
            continue;
        }

        LOG_ERROR(net::errnoMessage("accept4 failed"));
        break;
    }
}

