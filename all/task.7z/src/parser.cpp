#include "parser.hpp"

#include <fstream>
#include <stdexcept>
#include <cstring>
#include <arpa/inet.h>

std::vector<Target> parse_targets(const std::string& filename) {
    std::ifstream file(filename);
    if (!file)
        throw std::runtime_error("Cannot open file: " + filename);

    std::vector<Target> targets;
    std::string line;
    int line_num = 0;

    while (std::getline(file, line)) {
        line_num++;

        auto start = line.find_first_not_of(" \t\r\n");
        if (start == std::string::npos) continue;
        auto end = line.find_last_not_of(" \t\r\n");
        line = line.substr(start, end - start + 1);

        if (line.empty() || line[0] == '#') continue;

        auto colon = line.rfind(':');
        if (colon == std::string::npos || colon == 0 || colon == line.size() - 1)
            throw std::runtime_error("Line " + std::to_string(line_num) + ": invalid format '" + line + "'");

        std::string ip = line.substr(0, colon);
        std::string port_str = line.substr(colon + 1);

        int port;
        try {
            size_t pos;
            port = std::stoi(port_str, &pos);
            if (pos != port_str.size())
                throw std::invalid_argument("trailing chars");
        } catch (...) {
            throw std::runtime_error("Line " + std::to_string(line_num) + ": invalid port '" + port_str + "'");
        }

        if (port <= 0 || port > 65535)
            throw std::runtime_error("Line " + std::to_string(line_num) + ": port out of range " + port_str);

        Target t;
        t.label = ip + ":" + port_str;
        std::memset(&t.addr, 0, sizeof(t.addr));
        t.addr.sin_family = AF_INET;
        t.addr.sin_port = htons(static_cast<uint16_t>(port));

        if (inet_pton(AF_INET, ip.c_str(), &t.addr.sin_addr) != 1)
            throw std::runtime_error("Line " + std::to_string(line_num) + ": invalid IP '" + ip + "'");

        targets.push_back(std::move(t));
    }

    return targets;
}
