#ifndef MINESWEEPER_SCOPE_HOLD_HPP
#define MINESWEEPER_SCOPE_HOLD_HPP

// Experiment-only: keep each legal-change scope open for hold_ms (S5-19, in-scope tamper).
//
// The game's scopes last microseconds, so an external injector cannot write while one is open.
// With --scope-hold-ms N the game waits N ms at the end of every scope, after its own legal
// write and before scope_end (mtd_end) -- like a program doing other work inside the window.
// During the wait a marker variable holds the open tag's code (tick 1, flag 2, reveal 3,
// win-check 4) and is 0 otherwise. The injector reads the marker's address from the scope
// file (write_scope_file) and writes only while the marker shows its variable's tag.
//
// The marker is not a watched variable and is not in the address log. Default runs
// (hold 0) do not install this observer, so they are unchanged.

#include "minesweeper.hpp"

#include <cstdint>
#include <string>

namespace minesweeper {

class ScopeHold {
public:
    explicit ScopeHold(std::uint32_t hold_ms) : hold_ms_(hold_ms) {}
    ScopeHold(const ScopeHold &) = delete;
    ScopeHold &operator=(const ScopeHold &) = delete;

    // Wraps `next`: every hook is forwarded; scope_end waits hold_ms first.
    StateObserver observer(StateObserver next);

    // JSON: {"scope_tag_addr":"0x..","size":4,"hold_ms":N,"codes":{"tick":1,...}}. Throws on failure.
    void write_scope_file(const std::string &path) const;

    static std::uint32_t tag_code(const char *tag);  // 0 for unknown tags
    std::uint32_t current_tag() const { return tag_; }

private:
    std::uint32_t hold_ms_;
    StateObserver next_{};
    volatile std::uint32_t tag_ = 0;   // read by the injector through /proc/<pid>/mem
    std::uint32_t pending_ = 0;        // tag code of the innermost open scope (game thread only)

    static void state_alloc_cb(void *user, const GameState *state);
    static void field_watch_cb(void *user, const GameState *state);
    static void state_free_cb(void *user, const GameState *state);
    static void scope_begin_cb(void *user, const char *tag);
    static void scope_end_cb(void *user);
    static void event_cb(void *user, const char *name);
};

}  // namespace minesweeper

#endif
