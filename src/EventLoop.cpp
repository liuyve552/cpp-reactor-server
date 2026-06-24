#include "EventLoop.h"

#include "Logger.h"
#include "NetworkUtil.h"

#include <cerrno>
#include <cstdint>
#include <stdexcept>
#include <sys/eventfd.h>
#include <utility>
#include <unistd.h>

EventLoop::EventLoop()
    : quit_(false),
      loopThreadId_(),
      wakeupFd_(::eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC)),
      wakeupChannel_(nullptr) {
    if (wakeupFd_ < 0) {
        throw std::runtime_error(net::errnoMessage("eventfd failed"));
    }

    wakeupChannel_ = std::make_unique<Channel>(this, wakeupFd_);
    wakeupChannel_->setReadCallback([this]() { handleWakeup(); });
    wakeupChannel_->enableReading();
}

EventLoop::~EventLoop() {
    wakeupChannel_->disableAll();
    removeChannel(wakeupChannel_.get());
    net::closeFd(wakeupFd_);
}

void EventLoop::loop() {
    loopThreadId_ = std::this_thread::get_id();
    while (!quit_.load()) {
        auto activeChannels = epoller_.poll(10000);
        for (Channel* channel : activeChannels) {
            channel->handleEvent();
        }
        doPendingFunctors();
    }
}

void EventLoop::quit() {
    quit_.store(true);
    wakeup();
}

void EventLoop::updateChannel(Channel* channel) {
    epoller_.updateChannel(channel);
}

void EventLoop::removeChannel(Channel* channel) {
    epoller_.removeChannel(channel);
}

void EventLoop::queueInLoop(Functor cb) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        pendingFunctors_.push_back(std::move(cb));
    }
    wakeup();
}

bool EventLoop::isInLoopThread() const {
    return loopThreadId_ == std::this_thread::get_id();
}

void EventLoop::handleWakeup() {
    uint64_t value = 0;
    while (true) {
        ssize_t n = ::read(wakeupFd_, &value, sizeof(value));
        if (n == sizeof(value)) {
            continue;
        }
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            break;
        }
        if (n < 0 && errno == EINTR) {
            continue;
        }
        break;
    }
}

void EventLoop::doPendingFunctors() {
    std::vector<Functor> functors;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        functors.swap(pendingFunctors_);
    }

    for (auto& functor : functors) {
        functor();
    }
}

void EventLoop::wakeup() {
    uint64_t value = 1;
    ssize_t n = ::write(wakeupFd_, &value, sizeof(value));
    if (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) {
        LOG_WARN(net::errnoMessage("eventfd wakeup failed"));
    }
}

