#pragma once

#include <string>

namespace net {

int setNonBlocking(int fd);
int createNonblockingListenFd(int port, int backlog);
void closeFd(int fd);
std::string peerToString(int fd);
std::string errnoMessage(const std::string& prefix);

} // namespace net

