#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"

#include "minesweeper.hpp"
#include "address_log.hpp"
#include "game_session.hpp"
#include "scope_hold.hpp"

#include <algorithm>
#include <atomic>
#include <thread>
#include <cstdio>
#include <fstream>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <new>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace {

alignas(minesweeper::GameState) std::byte state_buffer[sizeof(minesweeper::GameState)];

void *test_allocate(std::size_t size)
{
    return ::operator new(size);
}

void *pool_allocate(std::size_t)
{
    return state_buffer;
}

void test_deallocate(void *memory)
{
    ::operator delete(memory);
}

}  // namespace

TEST_CASE("난이도별 보드 설정")
{
    const auto easy = minesweeper::config_for(minesweeper::Difficulty::easy);
    const auto medium = minesweeper::config_for(minesweeper::Difficulty::medium);
    const auto hard = minesweeper::config_for(minesweeper::Difficulty::hard);
    CHECK(easy.rows == 9);
    CHECK(easy.columns == 9);
    CHECK(easy.mines == 10);
    CHECK(medium.rows == 16);
    CHECK(medium.columns == 16);
    CHECK(medium.mines == 40);
    CHECK(hard.rows == 16);
    CHECK(hard.columns == 30);
    CHECK(hard.mines == 99);
}

TEST_CASE("잘못된 보드 설정은 거부한다")
{
    CHECK_THROWS_AS(minesweeper::Game({0, 4, 1}, 1), std::invalid_argument);
    CHECK_THROWS_AS(minesweeper::Game({2, 2, 4}, 1), std::invalid_argument);
    CHECK_THROWS_AS(minesweeper::Game({31, 16, 1}, 1), std::invalid_argument);
    CHECK_THROWS_AS(minesweeper::Game({2, 2, 1}, 1, {nullptr, test_deallocate}),
                    std::invalid_argument);
}

TEST_CASE("첫 클릭은 안전하고 지뢰 수가 설정과 일치한다")
{
    minesweeper::Game game({5, 5, 6}, 42);
    CHECK(game.open(2, 2));
    CHECK(game.state().mines_placed);
    CHECK(game.state().mine_field[2 * 5 + 2] == 0);

    std::uint32_t mine_count = 0;
    for (std::size_t cell = 0; cell < 25; ++cell) {
        mine_count += game.state().mine_field[cell];
    }
    CHECK(mine_count == 6);
}

TEST_CASE("빈 영역을 열면 인접한 안전 칸도 연쇄로 열린다")
{
    bool found_flood = false;
    for (std::uint32_t seed = 0; seed < 100 && !found_flood; ++seed) {
        minesweeper::Game game({5, 5, 1}, seed);
        REQUIRE(game.open(0, 0));
        if (game.adjacent_mines(0, 0) == 0) {
            CHECK(game.state().cells_opened > 1);
            found_flood = game.state().cells_opened > 1;
        }
    }
    CHECK(found_flood);
}

TEST_CASE("지뢰를 열면 패배한다")
{
    minesweeper::Game game({5, 5, 3}, 15);
    REQUIRE(game.open(0, 0));
    for (std::uint32_t row = 0; row < 5; ++row) {
        for (std::uint32_t column = 0; column < 5; ++column) {
            const std::size_t cell = row * 5 + column;
            if (game.state().mine_field[cell] != 0) {
                CHECK(game.open(row, column));
                CHECK(game.state().game_state == minesweeper::GameStatus::lost);
                return;
            }
        }
    }
    FAIL("the board should contain mines");
}

TEST_CASE("모든 안전 칸을 열면 승리한다")
{
    minesweeper::Game game({5, 5, 5}, 11);
    CHECK(game.state().safe_cells == 20);
    REQUIRE(game.open(0, 0));
    for (std::uint32_t row = 0; row < 5; ++row) {
        for (std::uint32_t column = 0; column < 5; ++column) {
            const std::size_t cell = row * 5 + column;
            if (game.state().mine_field[cell] == 0) {
                game.open(row, column);
            }
        }
    }
    CHECK(game.state().cells_opened == game.state().safe_cells);
    CHECK(game.state().game_state == minesweeper::GameStatus::won);
}

TEST_CASE("깃발은 카운터를 조정하고 숨겨진 칸에만 놓을 수 있다")
{
    minesweeper::Game game({4, 4, 2}, 7);
    CHECK(game.state().mines_remaining == 2);
    CHECK(game.toggle_flag(1, 1));
    CHECK(game.state().mines_remaining == 1);
    CHECK(game.toggle_flag(1, 1));
    CHECK(game.state().mines_remaining == 2);
    CHECK(game.open(0, 0));
    CHECK_FALSE(game.toggle_flag(0, 0));
}

TEST_CASE("깃발이 꽂힌 칸은 열리지 않는다")
{
    minesweeper::Game game({4, 4, 2}, 13);
    REQUIRE(game.toggle_flag(0, 0));
    CHECK_FALSE(game.open(0, 0));
    CHECK_FALSE(game.state().mines_placed);
    CHECK(game.state().cells_opened == 0);
}

TEST_CASE("타이머는 첫 클릭 이후 게임 중에만 증가한다")
{
    minesweeper::Game game({4, 4, 2}, 19);
    game.tick();
    CHECK(game.state().timer_seconds == 0);
    REQUIRE(game.open(0, 0));
    game.tick();
    game.tick();
    CHECK(game.state().timer_seconds == 2);

    for (std::uint32_t row = 0; row < 4; ++row) {
        for (std::uint32_t column = 0; column < 4; ++column) {
            const std::size_t cell = row * 4 + column;
            if (game.state().mine_field[cell] != 0) {
                game.open(row, column);
                game.tick();
                CHECK(game.state().game_state == minesweeper::GameStatus::lost);
                CHECK(game.state().timer_seconds == 2);
                return;
            }
        }
    }
    FAIL("the board should contain mines");
}

TEST_CASE("같은 시드에서는 같은 지뢰 배치가 생성된다")
{
    minesweeper::Game first({6, 6, 7}, 1234);
    minesweeper::Game second({6, 6, 7}, 1234);
    REQUIRE(first.open(0, 0));
    REQUIRE(second.open(0, 0));
    CHECK(first.state().mine_field == second.state().mine_field);
}

TEST_CASE("상태 구조체 할당기를 교체할 수 있다")
{
    minesweeper::Game game({4, 4, 2}, 8, {test_allocate, test_deallocate});
    CHECK(game.state().rows == 4);
    CHECK(game.state().columns == 4);

    minesweeper::Game pool_game({4, 4, 2}, 8, {pool_allocate, nullptr});
    CHECK(pool_game.state().mine_count == 2);
}

TEST_CASE("안전 칸 봇은 지뢰를 밟지 않고 판을 끝낸다")
{
    minesweeper::Game game({6, 6, 6}, 21);
    minesweeper::Bot bot{22};
    for (int turn = 0; turn < 100 && game.state().game_state ==
                                      minesweeper::GameStatus::playing;
         ++turn) {
        CHECK(bot.step(game));
    }
    CHECK(game.state().game_state == minesweeper::GameStatus::won);
}

TEST_CASE("난이도 이름 파싱")
{
    minesweeper::Difficulty difficulty = minesweeper::Difficulty::easy;
    CHECK(minesweeper::parse_difficulty("medium", difficulty));
    CHECK(difficulty == minesweeper::Difficulty::medium);
    CHECK_FALSE(minesweeper::parse_difficulty("expert", difficulty));
    CHECK_FALSE(minesweeper::parse_difficulty(nullptr, difficulty));
}

TEST_CASE("주소 로그는 상태 생성·지뢰 감시·해제 순서로 JSONL을 기록한다")
{
    std::ostringstream output;
    minesweeper::AddressLogger logger{output};
    {
        minesweeper::Game game({5, 5, 6}, 42, {}, logger.observer());
        REQUIRE(game.open(2, 2));
    }

    std::istringstream input{output.str()};
    std::vector<nlohmann::json> records;
    std::string line;
    while (std::getline(input, line)) {
        records.push_back(nlohmann::json::parse(line));
    }
    REQUIRE(records.size() == 3);
    CHECK(records[0]["event"] == "state_alloc");
    CHECK(records[1]["event"] == "field_watch");
    CHECK(records[2]["event"] == "state_free");
    CHECK(records[0]["addr"] == records[1]["addr"]);
    CHECK(records[1]["addr"] == records[2]["addr"]);
    CHECK(records[0]["size"] == sizeof(minesweeper::GameState));
    CHECK(records[0]["fields"].size() == 6);
    CHECK(records[0]["fields"][0]["name"] == "timer");
    CHECK(records[0]["fields"][1]["name"] == "mines_remaining");
    CHECK(records[0]["fields"][2]["name"] == "cell_state");
    CHECK(records[0]["fields"][3]["name"] == "cells_opened");
    CHECK(records[0]["fields"][4]["name"] == "safe_cells");
    CHECK(records[0]["fields"][5]["name"] == "game_state");
    CHECK(records[1]["fields"].size() == 1);
    CHECK(records[1]["fields"][0]["name"] == "mine_field");
    CHECK(records[0]["ns"].get<std::uint64_t>() <=
          records[1]["ns"].get<std::uint64_t>());
    CHECK(records[1]["ns"].get<std::uint64_t>() <=
          records[2]["ns"].get<std::uint64_t>());
    CHECK_FALSE(logger.failed());
}

TEST_CASE("주소 로그는 봇 100판의 수명 순서와 판 사이 순서를 보존한다")
{
    std::ostringstream output;
    minesweeper::AddressLogger logger{output};
    const auto config = minesweeper::config_for(minesweeper::Difficulty::easy);
    std::unique_ptr<minesweeper::Game> game;

    for (std::uint32_t seed = 1; seed <= 100; ++seed) {
        minesweeper::replace_game(game, config, seed, logger.observer());
        minesweeper::Bot bot{seed ^ 0x5bd1e995u};
        for (int step = 0; step < 200 &&
             game->state().game_state == minesweeper::GameStatus::playing;
             ++step) {
            bot.step(*game);
        }
    }
    game.reset();

    std::istringstream input{output.str()};
    std::vector<nlohmann::json> records;
    std::string line;
    while (std::getline(input, line)) {
        records.push_back(nlohmann::json::parse(line));
    }

    REQUIRE(records.size() == 300);
    for (std::size_t index = 0; index < records.size(); index += 3) {
        CHECK(records[index]["event"] == "state_alloc");
        CHECK(records[index + 1]["event"] == "field_watch");
        CHECK(records[index + 2]["event"] == "state_free");
        CHECK(records[index]["addr"] == records[index + 1]["addr"]);
        CHECK(records[index]["addr"] == records[index + 2]["addr"]);
        CHECK(records[index]["ns"].get<std::uint64_t>() <=
              records[index + 1]["ns"].get<std::uint64_t>());
        CHECK(records[index + 1]["ns"].get<std::uint64_t>() <=
              records[index + 2]["ns"].get<std::uint64_t>());
        if (index + 3 < records.size()) {
            CHECK(records[index + 2]["ns"].get<std::uint64_t>() <=
                  records[index + 3]["ns"].get<std::uint64_t>());
        }
    }
    CHECK_FALSE(logger.failed());
}

TEST_CASE("버린 판은 1초 유예 뒤 공통 교체 경로로 해제된다")
{
    std::ostringstream output;
    minesweeper::AddressLogger logger{output};
    const auto config = minesweeper::config_for(minesweeper::Difficulty::easy);
    const auto observer = logger.observer();
    std::uint32_t seed = 17;
    std::uint64_t abandoned_games = 0;
    std::unique_ptr<minesweeper::Game> game;
    minesweeper::replace_game(game, config, seed, observer);
    REQUIRE(game->open(0, 0));
    std::fill(game->state().cell_state.begin(),
              game->state().cell_state.begin() +
                  static_cast<std::ptrdiff_t>(config.rows * config.columns),
              1);
    minesweeper::Bot bot{seed};
    REQUIRE_FALSE(bot.has_safe_hidden_cells(*game));

    const auto stuck_since = std::chrono::steady_clock::time_point{};
    CHECK_FALSE(minesweeper::abandon_stuck_game(
        game, config, seed, observer, abandoned_games, stuck_since,
        stuck_since + std::chrono::milliseconds(999)));
    CHECK(abandoned_games == 0);
    CHECK(seed == 17);

    CHECK(minesweeper::abandon_stuck_game(
        game, config, seed, observer, abandoned_games, stuck_since,
        stuck_since + std::chrono::seconds(1)));
    CHECK(abandoned_games == 1);
    CHECK(seed == 18);
    REQUIRE(game != nullptr);
    REQUIRE(game->open(0, 0));
    game.reset();

    std::istringstream input{output.str()};
    std::vector<nlohmann::json> records;
    for (std::string line; std::getline(input, line);) {
        records.push_back(nlohmann::json::parse(line));
    }
    REQUIRE(records.size() == 6);
    CHECK(records[0]["event"] == "state_alloc");
    CHECK(records[1]["event"] == "field_watch");
    CHECK(records[2]["event"] == "state_free");
    CHECK(records[3]["event"] == "state_alloc");
    CHECK(records[4]["event"] == "field_watch");
    CHECK(records[5]["event"] == "state_free");
    CHECK(records[2]["ns"].get<std::uint64_t>() <=
          records[3]["ns"].get<std::uint64_t>());
    CHECK_FALSE(logger.failed());
}

// ---- S3-02: 감시 변수는 해당 구간 안에서만 바뀐다 (game/AGENTS.md "값 변경은 구간 안에서만") ----
namespace {

struct Snapshot {
    std::uint32_t timer = 0;
    std::int32_t mines_remaining = 0;
    std::vector<std::uint8_t> mine_field;
    std::vector<std::uint8_t> cell_state;
    std::uint32_t cells_opened = 0;
    minesweeper::GameStatus game_state = minesweeper::GameStatus::playing;
};

Snapshot take(const minesweeper::GameState &s)
{
    return {s.timer_seconds, s.mines_remaining,
            std::vector<std::uint8_t>(s.mine_field.begin(), s.mine_field.end()),
            std::vector<std::uint8_t>(s.cell_state.begin(), s.cell_state.end()),
            s.cells_opened, s.game_state};
}

// 구간 밖 변화와 "다른 구간의 변수" 변화를 센다. mine_field는 field_watch 이후만 본다.
struct ScopeChecker {
    const minesweeper::GameState *state = nullptr;
    Snapshot last;
    bool field_watched = false;
    std::string tag;
    std::uint64_t scopes = 0;
    std::uint64_t outside_changes = 0;
    std::uint64_t wrong_scope_changes = 0;
    std::uint64_t inputs = 0;
    std::vector<std::string> sequence;

    void check_outside()
    {
        if (state == nullptr) return;
        const Snapshot now = take(*state);
        if (now.timer != last.timer || now.mines_remaining != last.mines_remaining ||
            now.cell_state != last.cell_state || now.cells_opened != last.cells_opened ||
            now.game_state != last.game_state ||
            (field_watched && now.mine_field != last.mine_field)) {
            ++outside_changes;
        }
    }

    static void alloc(void *u, const minesweeper::GameState *s)
    {
        auto *c = static_cast<ScopeChecker *>(u);
        c->state = s;
        c->last = take(*s);
        c->field_watched = false;
    }
    static void field(void *u, const minesweeper::GameState *s)
    {
        auto *c = static_cast<ScopeChecker *>(u);
        c->check_outside();
        c->last.mine_field = take(*s).mine_field;  // 배치 자체는 감시 시작 전
        c->field_watched = true;
    }
    static void free_state(void *u, const minesweeper::GameState *)
    {
        auto *c = static_cast<ScopeChecker *>(u);
        c->check_outside();
        c->state = nullptr;
    }
    static void begin(void *u, const char *t)
    {
        auto *c = static_cast<ScopeChecker *>(u);
        REQUIRE(c->tag.empty());  // 게임은 구간을 중첩하지 않는다
        c->check_outside();
        c->tag = t;
        c->sequence.push_back(std::string("begin:") + t);
    }
    static void end(void *u)
    {
        auto *c = static_cast<ScopeChecker *>(u);
        const Snapshot now = take(*c->state);
        const std::string &t = c->tag;
        const bool timer = now.timer != c->last.timer;
        const bool mines = now.mines_remaining != c->last.mines_remaining;
        const bool cells = now.cell_state != c->last.cell_state;
        const bool opened = now.cells_opened != c->last.cells_opened;
        const bool status = now.game_state != c->last.game_state;
        const bool field = c->field_watched && now.mine_field != c->last.mine_field;
        const bool ok = !field && (t == "tick" || !timer) && (t == "flag" || !mines) &&
                        (t == "reveal" || (!cells && !opened)) && (t == "win-check" || !status);
        if (!ok) ++c->wrong_scope_changes;
        c->last = now;
        ++c->scopes;
        c->tag.clear();
        c->sequence.push_back("end");
    }
    static void event(void *u, const char *name)
    {
        auto *c = static_cast<ScopeChecker *>(u);
        if (std::string(name) == "input") ++c->inputs;
        c->sequence.push_back(std::string("event:") + name);
    }

    minesweeper::StateObserver observer()
    {
        minesweeper::StateObserver o{};
        o.user = this;
        o.state_alloc = alloc;
        o.field_watch = field;
        o.state_free = free_state;
        o.scope_begin = begin;
        o.scope_end = end;
        o.event = event;
        return o;
    }
};

}  // namespace

TEST_CASE("S3-02: 칸 열기는 input 사건 → reveal 구간, 승패는 win-check 구간")
{
    ScopeChecker checker;
    minesweeper::Game game(minesweeper::config_for(minesweeper::Difficulty::easy), 7,
                           minesweeper::StateAllocator{}, checker.observer());
    REQUIRE(game.open(4, 4));
    REQUIRE(checker.sequence.size() >= 3);
    CHECK(checker.sequence[0] == "event:input");
    CHECK(checker.sequence[1] == "begin:reveal");
    CHECK(checker.sequence[2] == "end");
    game.tick();
    CHECK(checker.sequence[checker.sequence.size() - 2] == "begin:tick");
}

TEST_CASE("S3-02: 봇 1,000판 동안 감시 변수는 구간 밖에서 바뀌지 않고, 구간마다 허용된 변수만 바뀐다")
{
    ScopeChecker checker;
    const auto observer = checker.observer();
    std::uint64_t games = 0;
    for (std::uint32_t seed = 1; games < 1000; ++seed, ++games) {
        minesweeper::Game game(minesweeper::config_for(minesweeper::Difficulty::easy), seed,
                               minesweeper::StateAllocator{}, observer);
        minesweeper::Bot bot(seed ^ 0x5bd1e995u);
        for (int step = 0; step < 200 && game.state().game_state == minesweeper::GameStatus::playing;
             ++step) {
            bot.step(game);
            if (step % 3 == 0) game.tick();
        }
    }
    CHECK(checker.scopes > 1000);
    CHECK(checker.inputs > 1000);
    CHECK(checker.outside_changes == 0);
    CHECK(checker.wrong_scope_changes == 0);
}

namespace {
struct HoldProbe {
    minesweeper::ScopeHold *hold = nullptr;
    std::vector<std::string> calls;
    std::vector<std::uint32_t> tag_at_end;  // scope_end가 불릴 때(구간 닫기 직전) 표시값
};
}  // namespace

TEST_CASE("S5-19: ScopeHold는 훅을 모두 넘기고, 구간 끝에서 hold 동안 표시를 세운 뒤 닫는다")
{
    minesweeper::ScopeHold hold{5};
    HoldProbe probe;
    probe.hold = &hold;
    minesweeper::StateObserver next{};
    next.user = &probe;
    next.state_alloc = [](void *u, const minesweeper::GameState *) {
        static_cast<HoldProbe *>(u)->calls.push_back("alloc");
    };
    next.state_free = [](void *u, const minesweeper::GameState *) {
        static_cast<HoldProbe *>(u)->calls.push_back("free");
    };
    next.scope_begin = [](void *u, const char *tag) {
        static_cast<HoldProbe *>(u)->calls.push_back(std::string("begin:") + tag);
    };
    next.scope_end = [](void *u) {
        auto *p = static_cast<HoldProbe *>(u);
        p->calls.push_back("end");
        p->tag_at_end.push_back(p->hold->current_tag());
    };
    next.event = [](void *u, const char *name) {
        static_cast<HoldProbe *>(u)->calls.push_back(std::string("event:") + name);
    };
    auto obs = hold.observer(next);

    obs.state_alloc(obs.user, nullptr);
    obs.event(obs.user, "input");
    obs.scope_begin(obs.user, "tick");
    CHECK(hold.current_tag() == 0);  // 게임의 정상 쓰기 동안에는 표시하지 않는다
    // hold 동안 다른 스레드(주입기 흉내)가 표시를 본다
    std::atomic<bool> stop{false};
    std::atomic<std::uint32_t> seen{0};
    std::thread sampler([&] {
        while (!stop.load()) {
            const std::uint32_t t = hold.current_tag();
            if (t != 0) seen.store(t);
        }
    });
    const auto t0 = std::chrono::steady_clock::now();
    obs.scope_end(obs.user);
    CHECK(std::chrono::steady_clock::now() - t0 >= std::chrono::milliseconds(5));
    stop.store(true);
    sampler.join();
    CHECK(seen.load() == 1);  // tick
    obs.scope_begin(obs.user, "reveal");
    obs.scope_end(obs.user);
    obs.state_free(obs.user, nullptr);

    CHECK(probe.calls == std::vector<std::string>{"alloc", "event:input", "begin:tick", "end", "begin:reveal",
                                                  "end", "free"});
    CHECK(probe.tag_at_end == std::vector<std::uint32_t>{0, 0});  // 다음 옵저버(mtd_end) 전에 내린다
    CHECK(hold.current_tag() == 0);
    CHECK(minesweeper::ScopeHold::tag_code("tick") == 1);
    CHECK(minesweeper::ScopeHold::tag_code("flag") == 2);
    CHECK(minesweeper::ScopeHold::tag_code("reveal") == 3);
    CHECK(minesweeper::ScopeHold::tag_code("win-check") == 4);
    CHECK(minesweeper::ScopeHold::tag_code("input") == 0);
}

TEST_CASE("S5-19: scope 파일에 표시 변수 주소와 hold를 쓴다")
{
    minesweeper::ScopeHold hold{20};
    const std::string path = "test_scope_hold.json";
    hold.write_scope_file(path);
    std::ifstream in(path);
    const auto j = nlohmann::json::parse(in);
    CHECK(j["hold_ms"] == 20);
    CHECK(j["size"] == 4);
    CHECK(j["scope_tag_addr"].get<std::string>().rfind("0x", 0) == 0);
    CHECK(j["codes"]["reveal"] == 3);
    std::remove(path.c_str());
}
