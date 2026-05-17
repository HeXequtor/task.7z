#pragma once

#include <string>
#include <netinet/in.h>

struct Target {
    std::string label;
    sockaddr_in addr{};
    bool is_up = false;
};
