#include "checker.hpp"
#include "target.hpp"

#include <gtest/gtest.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <cstring>
#include <vector>
#include <set>
#include <chrono>

namespace {

class TcpListener {
public:
    TcpListener() : fd_(-1), port_(0) {
        fd_ = socket(AF_INET, SOCK_STREAM, 0);
        if (fd_ < 0) throw std::runtime_error("socket");

        int opt = 1;
        setsockopt(fd_, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        addr.sin_port = 0;

        if (bind(fd_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) {
            close(fd_); throw std::runtime_error("bind");
        }
        if (listen(fd_, 128) < 0) {
            close(fd_); throw std::runtime_error("listen");
        }

        sockaddr_in bound{};
        socklen_t len = sizeof(bound);
        getsockname(fd_, reinterpret_cast<sockaddr*>(&bound), &len);
        port_ = ntohs(bound.sin_port);
    }

    ~TcpListener() { if (fd_ >= 0) close(fd_); }

    uint16_t port() const { return port_; }

    TcpListener(const TcpListener&) = delete;
    TcpListener& operator=(const TcpListener&) = delete;

    TcpListener(TcpListener&& other) noexcept
        : fd_(other.fd_), port_(other.port_) { other.fd_ = -1; }
    TcpListener& operator=(TcpListener&& other) noexcept {
        if (this != &other) {
            if (fd_ >= 0) close(fd_);
            fd_ = other.fd_;
            port_ = other.port_;
            other.fd_ = -1;
        }
        return *this;
    }

private:
    int fd_;
    uint16_t port_;
};

Target make_localhost_target(uint16_t port) {
    Target t;
    t.label = "127.0.0.1:" + std::to_string(port);
    std::memset(&t.addr, 0, sizeof(t.addr));
    t.addr.sin_family = AF_INET;
    t.addr.sin_port = htons(port);
    inet_pton(AF_INET, "127.0.0.1", &t.addr.sin_addr);
    return t;
}

} // namespace

TEST(Checker, AllUp) {
    constexpr int N = 5;
    std::vector<TcpListener> listeners;
    listeners.reserve(N);
    for (int i = 0; i < N; i++)
        listeners.emplace_back();

    std::vector<Target> targets;
    for (auto& l : listeners)
        targets.push_back(make_localhost_target(l.port()));

    PortChecker checker{std::chrono::milliseconds(2000)};
    auto results = checker.check(targets);

    ASSERT_EQ(results.size(), static_cast<size_t>(N));
    for (auto& r : results)
        EXPECT_TRUE(r.is_up) << "target " << r.index << " should be up";
}

TEST(Checker, AllDown) {
    std::vector<Target> targets;
    for (uint16_t p = 39990; p < 39995; p++)
        targets.push_back(make_localhost_target(p));

    PortChecker checker{std::chrono::milliseconds(2000)};
    auto results = checker.check(targets);

    ASSERT_EQ(results.size(), targets.size());
    for (auto& r : results)
        EXPECT_FALSE(r.is_up) << "target " << r.index << " should be down";
}

TEST(Checker, MixedUpDown) {
    TcpListener listener;
    uint16_t up_port = listener.port();
    uint16_t down_port = 39999;

    std::vector<Target> targets;
    targets.push_back(make_localhost_target(up_port));
    targets.push_back(make_localhost_target(down_port));
    targets.push_back(make_localhost_target(up_port));

    PortChecker checker{std::chrono::milliseconds(2000)};
    auto results = checker.check(targets);

    ASSERT_EQ(results.size(), 3u);

    std::vector<bool> status(3, false);
    for (auto& r : results)
        status[r.index] = r.is_up;

    EXPECT_TRUE(status[0]);
    EXPECT_FALSE(status[1]);
    EXPECT_TRUE(status[2]);
}

TEST(Checker, SkipsAlreadyUp) {
    TcpListener listener;
    std::vector<Target> targets;
    targets.push_back(make_localhost_target(listener.port()));
    targets.push_back(make_localhost_target(39999));

    targets[0].is_up = true;

    PortChecker checker{std::chrono::milliseconds(2000)};
    auto results = checker.check(targets);

    ASSERT_EQ(results.size(), 1u);
    EXPECT_EQ(results[0].index, 1u);
    EXPECT_FALSE(results[0].is_up);
}

TEST(Checker, LargeBatch) {
    constexpr int N = 100;
    std::vector<TcpListener> listeners;
    listeners.reserve(N);
    for (int i = 0; i < N; i++)
        listeners.emplace_back();

    std::vector<Target> targets;
    for (auto& l : listeners)
        targets.push_back(make_localhost_target(l.port()));

    PortChecker checker{std::chrono::milliseconds(3000)};
    auto results = checker.check(targets);

    ASSERT_EQ(results.size(), static_cast<size_t>(N));
    int up_count = 0;
    for (auto& r : results)
        if (r.is_up) up_count++;
    EXPECT_EQ(up_count, N);
}

TEST(Checker, EmptyInput) {
    PortChecker checker{std::chrono::milliseconds(1000)};
    auto results = checker.check({});
    EXPECT_TRUE(results.empty());
}

TEST(Checker, AllAlreadyUp) {
    std::vector<Target> targets;
    targets.push_back(make_localhost_target(39999));
    targets[0].is_up = true;

    PortChecker checker{std::chrono::milliseconds(1000)};
    auto results = checker.check(targets);
    EXPECT_TRUE(results.empty());
}

TEST(Checker, SingleTargetUp) {
    TcpListener listener;
    std::vector<Target> targets;
    targets.push_back(make_localhost_target(listener.port()));

    PortChecker checker{std::chrono::milliseconds(2000)};
    auto results = checker.check(targets);

    ASSERT_EQ(results.size(), 1u);
    EXPECT_EQ(results[0].index, 0u);
    EXPECT_TRUE(results[0].is_up);
}

TEST(Checker, SingleTargetDown) {
    std::vector<Target> targets;
    targets.push_back(make_localhost_target(39998));

    PortChecker checker{std::chrono::milliseconds(2000)};
    auto results = checker.check(targets);

    ASSERT_EQ(results.size(), 1u);
    EXPECT_EQ(results[0].index, 0u);
    EXPECT_FALSE(results[0].is_up);
}

TEST(Checker, ConsecutiveChecksSimulateMainLoop) {
    TcpListener l1;
    TcpListener l2;

    std::vector<Target> targets;
    targets.push_back(make_localhost_target(l1.port()));
    targets.push_back(make_localhost_target(39997));
    targets.push_back(make_localhost_target(l2.port()));

    PortChecker checker{std::chrono::milliseconds(2000)};

    auto r1 = checker.check(targets);
    ASSERT_EQ(r1.size(), 3u);

    for (auto& r : r1) {
        if (r.is_up) targets[r.index].is_up = true;
    }
    EXPECT_TRUE(targets[0].is_up);
    EXPECT_FALSE(targets[1].is_up);
    EXPECT_TRUE(targets[2].is_up);

    auto r2 = checker.check(targets);
    ASSERT_EQ(r2.size(), 1u);
    EXPECT_EQ(r2[0].index, 1u);
    EXPECT_FALSE(r2[0].is_up);
}

TEST(Checker, ReuseCheckerInstance) {
    TcpListener listener;
    std::vector<Target> targets;
    targets.push_back(make_localhost_target(listener.port()));

    PortChecker checker{std::chrono::milliseconds(2000)};

    for (int i = 0; i < 3; i++) {
        targets[0].is_up = false;
        auto results = checker.check(targets);
        ASSERT_EQ(results.size(), 1u);
        EXPECT_TRUE(results[0].is_up) << "iteration " << i;
    }
}

TEST(Checker, ServerAppearsBetweenChecks) {
    uint16_t port;
    {
        TcpListener tmp;
        port = tmp.port();
    }

    std::vector<Target> targets;
    targets.push_back(make_localhost_target(port));

    PortChecker checker{std::chrono::milliseconds(1000)};

    auto r1 = checker.check(targets);
    ASSERT_EQ(r1.size(), 1u);
    EXPECT_FALSE(r1[0].is_up);

    TcpListener listener_on_port;
    (void)listener_on_port;

    targets.clear();
    targets.push_back(make_localhost_target(listener_on_port.port()));

    auto r2 = checker.check(targets);
    ASSERT_EQ(r2.size(), 1u);
    EXPECT_TRUE(r2[0].is_up);
}

TEST(Checker, ResultIndicesMatchTargets) {
    TcpListener l1, l2;

    std::vector<Target> targets;
    targets.push_back(make_localhost_target(39996));
    targets.push_back(make_localhost_target(l1.port()));
    targets.push_back(make_localhost_target(39995));
    targets.push_back(make_localhost_target(l2.port()));
    targets.push_back(make_localhost_target(39994));

    PortChecker checker{std::chrono::milliseconds(2000)};
    auto results = checker.check(targets);

    ASSERT_EQ(results.size(), 5u);

    std::vector<bool> status(5, false);
    for (auto& r : results) {
        ASSERT_LT(r.index, 5u);
        status[r.index] = r.is_up;
    }

    EXPECT_FALSE(status[0]);
    EXPECT_TRUE(status[1]);
    EXPECT_FALSE(status[2]);
    EXPECT_TRUE(status[3]);
    EXPECT_FALSE(status[4]);
}

TEST(Checker, NoDuplicateIndicesInResults) {
    TcpListener l1, l2, l3;
    std::vector<Target> targets;
    targets.push_back(make_localhost_target(l1.port()));
    targets.push_back(make_localhost_target(39993));
    targets.push_back(make_localhost_target(l2.port()));
    targets.push_back(make_localhost_target(39992));
    targets.push_back(make_localhost_target(l3.port()));
    targets.push_back(make_localhost_target(39991));

    PortChecker checker{std::chrono::milliseconds(2000)};
    auto results = checker.check(targets);

    ASSERT_EQ(results.size(), 6u);

    std::set<size_t> seen;
    for (auto& r : results) {
        EXPECT_TRUE(seen.insert(r.index).second)
            << "duplicate index " << r.index;
    }
}

TEST(Checker, CompletesQuicklyForLocalhost) {
    constexpr int N = 20;
    std::vector<TcpListener> listeners;
    listeners.reserve(N);
    for (int i = 0; i < N; i++)
        listeners.emplace_back();

    std::vector<Target> targets;
    for (auto& l : listeners)
        targets.push_back(make_localhost_target(l.port()));

    PortChecker checker{std::chrono::milliseconds(5000)};

    auto start = std::chrono::steady_clock::now();
    auto results = checker.check(targets);
    auto elapsed = std::chrono::steady_clock::now() - start;

    ASSERT_EQ(results.size(), static_cast<size_t>(N));
    for (auto& r : results)
        EXPECT_TRUE(r.is_up);

    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count();
    EXPECT_LT(ms, 1000) << "localhost connects should complete in <1s, took " << ms << "ms";
}

TEST(Checker, ConnectionRefusedIsFast) {
    std::vector<Target> targets;
    for (uint16_t p = 39980; p < 39990; p++)
        targets.push_back(make_localhost_target(p));

    PortChecker checker{std::chrono::milliseconds(5000)};

    auto start = std::chrono::steady_clock::now();
    auto results = checker.check(targets);
    auto elapsed = std::chrono::steady_clock::now() - start;

    ASSERT_EQ(results.size(), 10u);
    for (auto& r : results)
        EXPECT_FALSE(r.is_up);

    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count();
    EXPECT_LT(ms, 1000) << "ECONNREFUSED should be instant, took " << ms << "ms";
}

TEST(Checker, ServerDisappearsBetweenChecks) {
    auto listener = std::make_unique<TcpListener>();
    uint16_t port = listener->port();

    std::vector<Target> targets;
    targets.push_back(make_localhost_target(port));

    PortChecker checker{std::chrono::milliseconds(2000)};

    auto r1 = checker.check(targets);
    ASSERT_EQ(r1.size(), 1u);
    EXPECT_TRUE(r1[0].is_up);

    listener.reset();
    targets[0].is_up = false;

    auto r2 = checker.check(targets);
    ASSERT_EQ(r2.size(), 1u);
    EXPECT_FALSE(r2[0].is_up);
}

TEST(Checker, AllSameAddress) {
    TcpListener listener;
    uint16_t port = listener.port();

    std::vector<Target> targets;
    for (int i = 0; i < 5; i++)
        targets.push_back(make_localhost_target(port));

    PortChecker checker{std::chrono::milliseconds(2000)};
    auto results = checker.check(targets);

    ASSERT_EQ(results.size(), 5u);
    for (auto& r : results)
        EXPECT_TRUE(r.is_up);
}

TEST(Checker, PartiallyUpMixedCheck) {
    TcpListener l1, l2;

    std::vector<Target> targets;
    targets.push_back(make_localhost_target(l1.port()));
    targets.push_back(make_localhost_target(39989));
    targets.push_back(make_localhost_target(l2.port()));
    targets.push_back(make_localhost_target(39988));

    targets[0].is_up = true;
    targets[2].is_up = true;

    PortChecker checker{std::chrono::milliseconds(2000)};
    auto results = checker.check(targets);

    ASSERT_EQ(results.size(), 2u);

    std::set<size_t> indices;
    for (auto& r : results) {
        indices.insert(r.index);
        EXPECT_FALSE(r.is_up);
    }
    EXPECT_TRUE(indices.count(1));
    EXPECT_TRUE(indices.count(3));
}

TEST(Checker, LargeMixedBatch) {
    constexpr int N = 50;
    std::vector<TcpListener> listeners;
    listeners.reserve(N);
    for (int i = 0; i < N; i++)
        listeners.emplace_back();

    std::vector<Target> targets;
    for (int i = 0; i < N; i++) {
        targets.push_back(make_localhost_target(listeners[i].port()));
        targets.push_back(make_localhost_target(static_cast<uint16_t>(38900 + i)));
    }

    PortChecker checker{std::chrono::milliseconds(2000)};
    auto results = checker.check(targets);

    ASSERT_EQ(results.size(), static_cast<size_t>(N * 2));

    int up = 0, down = 0;
    for (auto& r : results) {
        if (r.is_up) up++;
        else down++;
    }
    EXPECT_EQ(up, N);
    EXPECT_EQ(down, N);
}
