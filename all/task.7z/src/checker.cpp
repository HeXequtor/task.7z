#include "checker.hpp"

#include <sys/epoll.h>
#include <sys/socket.h>
#include <sys/resource.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <unistd.h>
#include <cerrno>
#include <algorithm>

namespace {

constexpr size_t kReservedFds = 64;

size_t max_batch_from_rlimit() {
    rlimit rl{};
    if (getrlimit(RLIMIT_NOFILE, &rl) != 0)
        return 1024;
    return (rl.rlim_cur > kReservedFds) ? rl.rlim_cur - kReservedFds : 64;
}

} // namespace

PortChecker::PortChecker(std::chrono::milliseconds timeout)
    : timeout_(timeout)
    , batch_size_(max_batch_from_rlimit())
{}

std::vector<PortChecker::Result> PortChecker::check(const std::vector<Target>& targets) {
    std::vector<size_t> to_check;
    for (size_t i = 0; i < targets.size(); i++) {
        if (!targets[i].is_up)
            to_check.push_back(i);
    }

    if (to_check.empty()) return {};

    std::vector<Result> results;
    results.reserve(to_check.size());

    auto deadline = Clock::now() + timeout_;

    size_t batch = std::min(batch_size_, to_check.size());
    for (size_t offset = 0; offset < to_check.size(); offset += batch) {
        size_t end = std::min(offset + batch, to_check.size());
        check_batch(targets, to_check, offset, end, deadline, results);
    }

    return results;
}

void PortChecker::check_batch(
    const std::vector<Target>& targets,
    const std::vector<size_t>& indices,
    size_t begin, size_t end,
    TimePoint deadline,
    std::vector<Result>& results)
{
    size_t count = end - begin;

    int epfd = epoll_create1(0);
    if (epfd < 0) {
        for (size_t i = begin; i < end; i++)
            results.push_back({indices[i], false});
        return;
    }

    struct ConnState {
        int fd = -1;
        bool resolved = false;
    };
    std::vector<ConnState> states(count);
    size_t pending = 0;

    for (size_t i = 0; i < count; i++) {
        size_t target_idx = indices[begin + i];

        int fd = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK, 0);
        if (fd < 0) {
            results.push_back({target_idx, false});
            continue;
        }

        linger sl{1, 0};
        setsockopt(fd, SOL_SOCKET, SO_LINGER, &sl, sizeof(sl));

        int syncnt = 1;
        setsockopt(fd, IPPROTO_TCP, TCP_SYNCNT, &syncnt, sizeof(syncnt));

        int ret = connect(fd,
                          reinterpret_cast<const sockaddr*>(&targets[target_idx].addr),
                          sizeof(sockaddr_in));

        if (ret == 0) {
            results.push_back({target_idx, true});
            states[i].fd = fd;
            states[i].resolved = true;
            continue;
        }

        if (errno != EINPROGRESS) {
            results.push_back({target_idx, false});
            close(fd);
            continue;
        }

        epoll_event ev{};
        ev.events = EPOLLOUT | EPOLLERR | EPOLLHUP | EPOLLONESHOT;
        ev.data.u64 = i;

        if (epoll_ctl(epfd, EPOLL_CTL_ADD, fd, &ev) < 0) {
            results.push_back({target_idx, false});
            close(fd);
            continue;
        }

        states[i].fd = fd;
        pending++;
    }

    std::vector<epoll_event> events(count);

    while (pending > 0) {
        auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
            deadline - Clock::now());
        if (remaining.count() <= 0) break;

        int n = epoll_wait(epfd, events.data(),
                           static_cast<int>(events.size()),
                           static_cast<int>(remaining.count()));
        if (n < 0) break;

        for (int j = 0; j < n; j++) {
            size_t local_idx = events[j].data.u64;
            size_t target_idx = indices[begin + local_idx];
            bool up = !(events[j].events & (EPOLLERR | EPOLLHUP));

            results.push_back({target_idx, up});
            states[local_idx].resolved = true;
            pending--;
        }
    }

    for (size_t i = 0; i < count; i++) {
        if (states[i].fd >= 0 && !states[i].resolved)
            results.push_back({indices[begin + i], false});
    }

    for (auto& s : states) {
        if (s.fd >= 0) close(s.fd);
    }
    close(epfd);
}
