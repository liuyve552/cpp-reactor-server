#pragma once

#include <cstdint>
#include <functional>

class EventLoop;

class Channel {
public:
    using EventCallback = std::function<void()>;

    Channel(EventLoop* loop, int fd);
    ~Channel() = default;

    Channel(const Channel&) = delete;
    Channel& operator=(const Channel&) = delete;

    void handleEvent();

    void setReadCallback(EventCallback cb);
    void setWriteCallback(EventCallback cb);
    void setCloseCallback(EventCallback cb);
    void setErrorCallback(EventCallback cb);

    int fd() const;
    uint32_t events() const;
    uint32_t revents() const;
    bool isNoneEvent() const;

    void setRevents(uint32_t revents);
    void enableReading();
    void enableWriting();
    void disableWriting();
    void disableAll();
    bool isWriting() const;

private:
    void update();

    EventLoop* loop_;
    int fd_;
    uint32_t events_;
    uint32_t revents_;
    EventCallback readCallback_;
    EventCallback writeCallback_;
    EventCallback closeCallback_;
    EventCallback errorCallback_;
};

