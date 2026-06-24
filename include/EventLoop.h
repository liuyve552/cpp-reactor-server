#pragma once

#include "Channel.h"
#include "Epoller.h"

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

class EventLoop {
public:
    using Functor = std::function<void()>;

    EventLoop();
    ~EventLoop();

    EventLoop(const EventLoop&) = delete;
    EventLoop& operator=(const EventLoop&) = delete;

    void loop();
    void quit();

    void updateChannel(Channel* channel);
    void removeChannel(Channel* channel);
    void queueInLoop(Functor cb);
    bool isInLoopThread() const;

private:
    void handleWakeup();
    void doPendingFunctors();
    void wakeup();

    std::atomic<bool> quit_;
    std::thread::id loopThreadId_;
    Epoller epoller_;
    int wakeupFd_;
    std::unique_ptr<Channel> wakeupChannel_;
    std::mutex mutex_;
    std::vector<Functor> pendingFunctors_;
};

