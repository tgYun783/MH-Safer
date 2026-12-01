#ifndef MINESWEEPER_BASELINE_MONITOR_HPP
#define MINESWEEPER_BASELINE_MONITOR_HPP

#include "minesweeper.hpp"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace minesweeper {

class BaselineMonitor {
public:
    explicit BaselineMonitor(const std::string &log_path, unsigned period_ms = 50);
    ~BaselineMonitor();

    BaselineMonitor(const BaselineMonitor &) = delete;
    BaselineMonitor &operator=(const BaselineMonitor &) = delete;

    StateObserver observer(StateObserver next = {});
    void stop();

    std::uint64_t alerts() const { return alerts_.load(); }
    bool log_failed() const { return log_failed_.load(); }

private:
    struct WatchedField {
        std::string name;
        const void *address = nullptr;
        std::vector<std::uint8_t> previous;
        std::vector<std::uint8_t> current;
    };

    StateObserver next_{};
    std::FILE *log_ = nullptr;
    std::chrono::milliseconds period_;
    const GameState *state_ = nullptr;
    std::vector<WatchedField> fields_;
    std::mutex fields_mutex_;
    std::mutex wait_mutex_;
    std::condition_variable wake_;
    std::thread worker_;
    std::atomic<bool> stop_requested_{false};
    std::atomic<std::uint64_t> alerts_{0};
    std::atomic<bool> log_failed_{false};

    void run();
    void scan();
    void add_field(const char *name, const void *address, std::size_t size);
    void remove_state(const GameState *state);
    void write_alert(const char *name);

    static void state_alloc_cb(void *user, const GameState *state);
    static void field_watch_cb(void *user, const GameState *state);
    static void state_free_cb(void *user, const GameState *state);
    static void scope_begin_cb(void *user, const char *tag);
    static void scope_end_cb(void *user);
    static void event_cb(void *user, const char *name);
};

}  // namespace minesweeper

#endif
