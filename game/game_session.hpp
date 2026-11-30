#ifndef MINESWEEPER_GAME_SESSION_HPP
#define MINESWEEPER_GAME_SESSION_HPP

#include "minesweeper.hpp"

#include <chrono>
#include <cstdint>
#include <memory>

namespace minesweeper {

void replace_game(std::unique_ptr<Game> &game,
                  Config config,
                  std::uint32_t seed,
                  StateObserver observer);

bool abandon_stuck_game(std::unique_ptr<Game> &game,
                        Config config,
                        std::uint32_t &seed,
                        StateObserver observer,
                        std::uint64_t &abandoned_games,
                        std::chrono::steady_clock::time_point stuck_since,
                        std::chrono::steady_clock::time_point now);

}  // namespace minesweeper

#endif
