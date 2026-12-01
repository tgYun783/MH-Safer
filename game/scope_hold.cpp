#include "scope_hold.hpp"

#include <chrono>
#include <cstring>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <thread>

namespace minesweeper {

std::uint32_t ScopeHold::tag_code(const char *tag)
{
    if (tag == nullptr) return 0;
    if (std::strcmp(tag, "tick") == 0) return 1;
    if (std::strcmp(tag, "flag") == 0) return 2;
    if (std::strcmp(tag, "reveal") == 0) return 3;
    if (std::strcmp(tag, "win-check") == 0) return 4;
    return 0;
}

StateObserver ScopeHold::observer(StateObserver next)
{
    next_ = next;
    return {this, state_alloc_cb, field_watch_cb, state_free_cb, scope_begin_cb, scope_end_cb, event_cb};
}

void ScopeHold::write_scope_file(const std::string &path) const
{
    std::ostringstream addr;
    addr << "0x" << std::hex << reinterpret_cast<std::uintptr_t>(&tag_);
    std::ofstream out(path);
    out << "{\"scope_tag_addr\":\"" << addr.str() << "\",\"size\":" << sizeof(std::uint32_t)
        << ",\"hold_ms\":" << hold_ms_
        << ",\"codes\":{\"tick\":1,\"flag\":2,\"reveal\":3,\"win-check\":4}}\n";
    out.flush();
    if (!out) throw std::runtime_error("cannot write scope file: " + path);
}

void ScopeHold::state_alloc_cb(void *user, const GameState *state)
{
    auto *self = static_cast<ScopeHold *>(user);
    if (self->next_.state_alloc != nullptr) self->next_.state_alloc(self->next_.user, state);
}

void ScopeHold::field_watch_cb(void *user, const GameState *state)
{
    auto *self = static_cast<ScopeHold *>(user);
    if (self->next_.field_watch != nullptr) self->next_.field_watch(self->next_.user, state);
}

void ScopeHold::state_free_cb(void *user, const GameState *state)
{
    auto *self = static_cast<ScopeHold *>(user);
    if (self->next_.state_free != nullptr) self->next_.state_free(self->next_.user, state);
}

void ScopeHold::scope_begin_cb(void *user, const char *tag)
{
    auto *self = static_cast<ScopeHold *>(user);
    if (self->next_.scope_begin != nullptr) self->next_.scope_begin(self->next_.user, tag);
    self->pending_ = tag_code(tag);
}

void ScopeHold::scope_end_cb(void *user)
{
    auto *self = static_cast<ScopeHold *>(user);
    // The game's own write is done; the scope is still open (mtd_end not called yet).
    if (self->hold_ms_ != 0 && self->pending_ != 0) {
        self->tag_ = self->pending_;
        std::this_thread::sleep_for(std::chrono::milliseconds(self->hold_ms_));
        self->tag_ = 0;
    }
    self->pending_ = 0;
    if (self->next_.scope_end != nullptr) self->next_.scope_end(self->next_.user);
}

void ScopeHold::event_cb(void *user, const char *name)
{
    auto *self = static_cast<ScopeHold *>(user);
    if (self->next_.event != nullptr) self->next_.event(self->next_.user, name);
}

}  // namespace minesweeper
