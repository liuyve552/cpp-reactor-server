#pragma once

#include "Channel.h"

#include <sys/epoll.h>
#include <unordered_map>
#include <vector>

class Epoller {
public:
    Epoller();
    ~Epoller();

    Epoller(const Epoller&) = delete;
    Epoller& operator=(const Epoller&) = delete;

    void updateChannel(Channel* channel);
    void removeChannel(Channel* channel);
    std::vector<Channel*> poll(int timeoutMs);

private:
    static constexpr int kInitEventListSize = 64;

    int epollFd_;
    std::vector<epoll_event> events_;
    std::unordered_map<int, Channel*> channels_;
};

