#include "Epoller.h"

#include "Logger.h"
#include "NetworkUtil.h"

#include <cerrno>
#include <stdexcept>
#include <sys/epoll.h>
#include <unistd.h>

Epoller::Epoller()
    : epollFd_(::epoll_create1(EPOLL_CLOEXEC)),
      events_(kInitEventListSize) {
    if (epollFd_ < 0) {
        throw std::runtime_error(net::errnoMessage("epoll_create1 failed"));
    }
}

Epoller::~Epoller() {
    if (epollFd_ >= 0) {
        ::close(epollFd_);
    }
}

void Epoller::updateChannel(Channel* channel) {
    epoll_event event{};
    event.events = channel->events();
    event.data.ptr = channel;

    const int fd = channel->fd();
    auto it = channels_.find(fd);

    if (it == channels_.end()) {
        if (channel->isNoneEvent()) {
            return;
        }
        if (::epoll_ctl(epollFd_, EPOLL_CTL_ADD, fd, &event) < 0) {
            throw std::runtime_error(net::errnoMessage("epoll_ctl ADD failed"));
        }
        channels_[fd] = channel;
        return;
    }

    if (channel->isNoneEvent()) {
        if (::epoll_ctl(epollFd_, EPOLL_CTL_DEL, fd, nullptr) < 0 && errno != ENOENT) {
            LOG_WARN(net::errnoMessage("epoll_ctl DEL failed"));
        }
        channels_.erase(it);
        return;
    }

    if (::epoll_ctl(epollFd_, EPOLL_CTL_MOD, fd, &event) < 0) {
        throw std::runtime_error(net::errnoMessage("epoll_ctl MOD failed"));
    }
}

void Epoller::removeChannel(Channel* channel) {
    const int fd = channel->fd();
    auto it = channels_.find(fd);
    if (it == channels_.end()) {
        return;
    }
    if (::epoll_ctl(epollFd_, EPOLL_CTL_DEL, fd, nullptr) < 0 && errno != ENOENT) {
        LOG_WARN(net::errnoMessage("epoll_ctl remove failed"));
    }
    channels_.erase(it);
}

std::vector<Channel*> Epoller::poll(int timeoutMs) {
    int numEvents = ::epoll_wait(epollFd_, events_.data(), static_cast<int>(events_.size()), timeoutMs);
    std::vector<Channel*> activeChannels;

    if (numEvents < 0) {
        if (errno != EINTR) {
            LOG_ERROR(net::errnoMessage("epoll_wait failed"));
        }
        return activeChannels;
    }

    activeChannels.reserve(static_cast<size_t>(numEvents));
    for (int i = 0; i < numEvents; ++i) {
        auto* channel = static_cast<Channel*>(events_[i].data.ptr);
        channel->setRevents(events_[i].events);
        activeChannels.push_back(channel);
    }

    if (static_cast<size_t>(numEvents) == events_.size()) {
        events_.resize(events_.size() * 2);
    }

    return activeChannels;
}

