#include "baseline_monitor.hpp"

#include <cstring>
#include <stdexcept>
#include <utility>

namespace minesweeper {
namespace {

std::uint64_t monotonic_ns()
{
    return static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now().time_since_epoch())
            .count());
}

}  // namespace

BaselineMonitor::BaselineMonitor(const std::string &log_path, unsigned period_ms)
    : period_(period_ms)
{
    if (period_ms == 0) {
        throw std::invalid_argument("baseline sampling period must be positive");
    }
    log_ = std::fopen(log_path.c_str(), "w");
    if (log_ == nullptr) {
        throw std::runtime_error("cannot open baseline log: " + log_path);
    }
    try {
        worker_ = std::thread(&BaselineMonitor::run, this);
    } catch (...) {
        std::fclose(log_);
        log_ = nullptr;
        throw;
    }
}

BaselineMonitor::~BaselineMonitor()
{
    stop();
}

StateObserver BaselineMonitor::observer(StateObserver next)
{
    next_ = next;
    StateObserver result{};
    result.user = this;
    result.state_alloc = &BaselineMonitor::state_alloc_cb;
    result.field_watch = &BaselineMonitor::field_watch_cb;
    result.state_free = &BaselineMonitor::state_free_cb;
    result.scope_begin = &BaselineMonitor::scope_begin_cb;
    result.scope_end = &BaselineMonitor::scope_end_cb;
    result.event = &BaselineMonitor::event_cb;
    return result;
}

void BaselineMonitor::stop()
{
    if (worker_.joinable()) {
        stop_requested_ = true;
        wake_.notify_all();
        worker_.join();
    }
    if (log_ != nullptr) {
        if (std::fclose(log_) != 0) {
            log_failed_ = true;
        }
        log_ = nullptr;
    }
}

void BaselineMonitor::run()
{
    while (!stop_requested_) {
        scan();
        std::unique_lock<std::mutex> lock(wait_mutex_);
        if (wake_.wait_for(lock, period_, [this] { return stop_requested_.load(); })) {
            return;
        }
    }
}

void BaselineMonitor::scan()
{
    std::lock_guard<std::mutex> lock(fields_mutex_);
    for (auto &field : fields_) {
        std::memcpy(field.current.data(), field.address, field.current.size());
        if (field.current != field.previous) {
            field.previous.swap(field.current);
            write_alert(field.name.c_str());
        }
    }
}

void BaselineMonitor::add_field(const char *name, const void *address, std::size_t size)
{
    WatchedField field;
    field.name = name;
    field.address = address;
    field.previous.resize(size);
    field.current.resize(size);
    std::memcpy(field.previous.data(), address, size);
    fields_.push_back(std::move(field));
}

void BaselineMonitor::remove_state(const GameState *state)
{
    std::lock_guard<std::mutex> lock(fields_mutex_);
    if (state_ != state) {
        return;
    }
    fields_.clear();
    state_ = nullptr;
}

void BaselineMonitor::write_alert(const char *name)
{
    ++alerts_;
    if (std::fprintf(log_,
                     "{\"detect_ns\":%llu,\"name\":\"%s\",\"kind\":\"baseline\","
                     "\"rule\":null,\"expected\":null,\"actual\":null}\n",
                     static_cast<unsigned long long>(monotonic_ns()), name) < 0) {
        log_failed_ = true;
    }
}

void BaselineMonitor::state_alloc_cb(void *user, const GameState *state)
{
    auto *self = static_cast<BaselineMonitor *>(user);
    {
        std::lock_guard<std::mutex> lock(self->fields_mutex_);
        self->fields_.clear();
        self->state_ = nullptr;
        const auto *s = state;
        try {
            self->add_field("timer", &s->timer_seconds, sizeof s->timer_seconds);
            self->add_field("mines_remaining", &s->mines_remaining, sizeof s->mines_remaining);
            self->add_field("cell_state", s->cell_state.data(), sizeof s->cell_state);
            self->add_field("cells_opened", &s->cells_opened, sizeof s->cells_opened);
            self->add_field("safe_cells", &s->safe_cells, sizeof s->safe_cells);
            self->add_field("game_state", &s->game_state, sizeof s->game_state);
            self->state_ = state;
        } catch (...) {
            self->fields_.clear();
            throw;
        }
    }
    if (self->next_.state_alloc != nullptr) {
        self->next_.state_alloc(self->next_.user, state);
    }
}

void BaselineMonitor::field_watch_cb(void *user, const GameState *state)
{
    auto *self = static_cast<BaselineMonitor *>(user);
    {
        std::lock_guard<std::mutex> lock(self->fields_mutex_);
        if (self->state_ == state) {
            self->add_field("mine_field", state->mine_field.data(), sizeof state->mine_field);
        }
    }
    if (self->next_.field_watch != nullptr) {
        self->next_.field_watch(self->next_.user, state);
    }
}

void BaselineMonitor::state_free_cb(void *user, const GameState *state)
{
    auto *self = static_cast<BaselineMonitor *>(user);
    self->remove_state(state);
    if (self->next_.state_free != nullptr) {
        self->next_.state_free(self->next_.user, state);
    }
}

void BaselineMonitor::scope_begin_cb(void *user, const char *tag)
{
    auto *self = static_cast<BaselineMonitor *>(user);
    if (self->next_.scope_begin != nullptr) {
        self->next_.scope_begin(self->next_.user, tag);
    }
}

void BaselineMonitor::scope_end_cb(void *user)
{
    auto *self = static_cast<BaselineMonitor *>(user);
    if (self->next_.scope_end != nullptr) {
        self->next_.scope_end(self->next_.user);
    }
}

void BaselineMonitor::event_cb(void *user, const char *name)
{
    auto *self = static_cast<BaselineMonitor *>(user);
    if (self->next_.event != nullptr) {
        self->next_.event(self->next_.user, name);
    }
}

}  // namespace minesweeper
