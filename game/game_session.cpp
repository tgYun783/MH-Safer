#include "game_session.hpp"

namespace minesweeper {

void replace_game(std::unique_ptr<Game> &game,
                  Config config,
                  std::uint32_t seed,
                  StateObserver observer)
{
    game.reset();
    game = std::make_unique<Game>(config, seed, StateAllocator{}, observer);
}

bool abandon_stuck_game(std::unique_ptr<Game> &game,
                        Config config,
                        std::uint32_t &seed,
                        StateObserver observer,
                        std::uint64_t &abandoned_games,
                        std::chrono::steady_clock::time_point stuck_since,
                        std::chrono::steady_clock::time_point now)
{
    if (now - stuck_since < std::chrono::seconds(1)) {
        return false;
    }

    ++abandoned_games;
    ++seed;
    replace_game(game, config, seed, observer);
    return true;
}

}  // namespace minesweeper
