#pragma once

#include "target.hpp"
#include <vector>
#include <chrono>

class PortChecker {
public:
    struct Result {
        size_t index;
        bool is_up;
    };

    explicit PortChecker(std::chrono::milliseconds timeout);

    PortChecker(const PortChecker&) = delete;
    PortChecker& operator=(const PortChecker&) = delete;

    std::vector<Result> check(const std::vector<Target>& targets);

private:
    using Clock = std::chrono::steady_clock;
    using TimePoint = Clock::time_point;

    void check_batch(const std::vector<Target>& targets,
                     const std::vector<size_t>& indices,
                     size_t begin, size_t end,
                     TimePoint deadline,
                     std::vector<Result>& results);

    std::chrono::milliseconds timeout_;
    size_t batch_size_;
};
