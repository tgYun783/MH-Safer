#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"

#include "baseline_monitor.hpp"
#include "minesweeper.hpp"

#include <chrono>
#include <fstream>
#include <memory>
#include <string>
#include <thread>

using namespace minesweeper;

TEST_CASE("baseline monitor records changed watched values")
{
    const std::string path = std::string(MTD_TEST_TMP) + "/baseline_alerts.jsonl";
    BaselineMonitor monitor(path, 1);
    auto observer = monitor.observer();
    auto game = std::make_unique<Game>(config_for(Difficulty::hard), 1,
                                       StateAllocator{}, observer);

    game->state().timer_seconds = 42;
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    game.reset();
    monitor.stop();

    std::ifstream input(path);
    bool found_timer_alert = false;
    for (std::string line; std::getline(input, line);) {
        if (line.find("\"name\":\"timer\"") != std::string::npos &&
            line.find("\"kind\":\"baseline\"") != std::string::npos) {
            found_timer_alert = true;
        }
    }
    CHECK(found_timer_alert);
    CHECK(monitor.alerts() >= 1);
    CHECK_FALSE(monitor.log_failed());
}
