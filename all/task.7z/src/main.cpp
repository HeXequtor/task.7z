#include "target.hpp"
#include "parser.hpp"
#include "checker.hpp"

#include <cstdio>
#include <cstdlib>
#include <csignal>
#include <ctime>
#include <chrono>
#include <string>
#include <vector>
#include <unistd.h>

static volatile sig_atomic_t g_running = 1;

static void signal_handler(int) {
    g_running = 0;
}

static void setup_signals() {
    struct sigaction sa{};
    sa.sa_handler = signal_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;
    sigaction(SIGINT, &sa, nullptr);
    sigaction(SIGTERM, &sa, nullptr);
}

static std::string format_time(std::chrono::system_clock::time_point tp) {
    auto tt = std::chrono::system_clock::to_time_t(tp);
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                  tp.time_since_epoch()) % 1000;

    struct tm tm{};
    localtime_r(&tt, &tm);

    char buf[32];
    std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &tm);

    char result[40];
    std::snprintf(result, sizeof(result), "%s.%03ld", buf, static_cast<long>(ms.count()));
    return result;
}

static void print_usage(const char* prog) {
    std::fprintf(stderr,
        "Usage: %s -f <hosts_file> -o <output_file> [-t <timeout_ms>]\n"
        "  -f  Input file with ip:port entries\n"
        "  -o  Output log file\n"
        "  -t  Connect timeout in milliseconds (default: 3000)\n",
        prog);
}

int main(int argc, char* argv[]) {
    std::string input_file;
    std::string output_file;
    int timeout_ms = 3000;

    int opt;
    while ((opt = getopt(argc, argv, "f:o:t:h")) != -1) {
        switch (opt) {
            case 'f': input_file = optarg; break;
            case 'o': output_file = optarg; break;
            case 't': timeout_ms = std::atoi(optarg); break;
            default: print_usage(argv[0]); return 1;
        }
    }

    if (input_file.empty() || output_file.empty()) {
        print_usage(argv[0]);
        return 1;
    }
    if (timeout_ms <= 0) {
        std::fprintf(stderr, "Error: timeout must be positive\n");
        return 1;
    }

    setup_signals();

    std::vector<Target> targets;
    try {
        targets = parse_targets(input_file);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "Error: %s\n", e.what());
        return 1;
    }

    if (targets.empty()) {
        std::fprintf(stderr, "Error: no targets in file\n");
        return 1;
    }

    FILE* log_file = std::fopen(output_file.c_str(), "w");
    if (!log_file) {
        std::fprintf(stderr, "Error: cannot open output file '%s'\n", output_file.c_str());
        return 1;
    }

    std::fprintf(stdout, "Loaded %zu targets, timeout: %dms\n", targets.size(), timeout_ms);

    PortChecker checker{std::chrono::milliseconds(timeout_ms)};

    size_t up_count = 0;
    int iteration = 0;

    while (g_running) {
        auto results = checker.check(targets);
        if (results.empty()) break;

        iteration++;
        std::fprintf(stdout, "--- Iteration %d: checking %zu targets ---\n",
                     iteration, results.size());

        auto now = std::chrono::system_clock::now();
        std::string ts = format_time(now);

        std::string buf;
        buf.reserve(results.size() * 48);

        for (auto& r : results) {
            if (r.is_up && !targets[r.index].is_up) {
                targets[r.index].is_up = true;
                up_count++;
            }

            char line[256];
            std::snprintf(line, sizeof(line), "%s %s %s\n",
                          ts.c_str(), targets[r.index].label.c_str(),
                          r.is_up ? "up" : "down");
            buf += line;
        }

        std::fputs(buf.c_str(), stdout);
        std::fputs(buf.c_str(), log_file);
        std::fflush(log_file);
    }

    if (up_count == targets.size()) {
        std::fprintf(stdout, "All %zu targets are up.\n", targets.size());
    } else if (!g_running) {
        std::fprintf(stdout, "\nInterrupted. %zu/%zu targets up.\n", up_count, targets.size());
    }

    std::fclose(log_file);
    return (up_count == targets.size()) ? 0 : 1;
}
