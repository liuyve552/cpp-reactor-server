#include "Channel.h"

#include "EventLoop.h"

#include <sys/epoll.h>
#include <utility>

Channel::Channel(EventLoop* loop, int fd)
    : loop_(loop), fd_(fd), events_(0), revents_(0) {}

void Channel::handleEvent() {
    if ((revents_ & EPOLLHUP) && !(revents_ & EPOLLIN)) {
        if (closeCallback_) {
            closeCallback_();
        }
        return;
    }

    if (revents_ & EPOLLERR) {
        if (errorCallback_) {
            errorCallback_();
        }
    }

    if (revents_ & (EPOLLIN | EPOLLPRI | EPOLLRDHUP)) {
        if (readCallback_) {
            readCallback_();
        }
    }

    if (revents_ & EPOLLOUT) {
        if (writeCallback_) {
            writeCallback_();
        }
    }
}

void Channel::setReadCallback(EventCallback cb) { readCallback_ = std::move(cb); }
void Channel::setWriteCallback(EventCallback cb) { writeCallback_ = std::move(cb); }
void Channel::setCloseCallback(EventCallback cb) { closeCallback_ = std::move(cb); }
void Channel::setErrorCallback(EventCallback cb) { errorCallback_ = std::move(cb); }

int Channel::fd() const { return fd_; }
uint32_t Channel::events() const { return events_; }
uint32_t Channel::revents() const { return revents_; }
bool Channel::isNoneEvent() const { return events_ == 0; }

void Channel::setRevents(uint32_t revents) { revents_ = revents; }

void Channel::enableReading() {
    events_ |= EPOLLIN | EPOLLRDHUP;
    update();
}

void Channel::enableWriting() {
    events_ |= EPOLLOUT;
    update();
}

void Channel::disableWriting() {
    events_ &= ~EPOLLOUT;
    update();
}

void Channel::disableAll() {
    events_ = 0;
    update();
}

bool Channel::isWriting() const {
    return (events_ & EPOLLOUT) != 0;
}

void Channel::update() {
    loop_->updateChannel(this);
}

