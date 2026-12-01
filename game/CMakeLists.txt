add_library(minesweeper_core minesweeper.cpp address_log.cpp game_session.cpp scope_hold.cpp)
target_include_directories(minesweeper_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_include_directories(minesweeper_core SYSTEM PRIVATE ${CMAKE_SOURCE_DIR}/third_party)

# libmtd 연결 (S3-02). 게임 코어는 libmtd에 의존하지 않고 StateObserver 훅만 낸다.
add_library(minesweeper_mtd mtd_glue.cpp)
target_link_libraries(minesweeper_mtd PUBLIC minesweeper_core mtd)

find_package(Threads REQUIRED)
add_library(minesweeper_baseline baseline_monitor.cpp)
target_link_libraries(minesweeper_baseline PUBLIC minesweeper_core Threads::Threads)

add_executable(minesweeper main.cpp)
target_link_libraries(minesweeper PRIVATE minesweeper_mtd minesweeper_baseline)
target_compile_definitions(minesweeper PRIVATE
  MTD_GAME_RULES_DEFAULT="${CMAKE_CURRENT_SOURCE_DIR}/rules.json")

add_executable(test_game tests/test_game.cpp)
target_link_libraries(test_game PRIVATE minesweeper_core)
target_include_directories(test_game SYSTEM PRIVATE ${CMAKE_SOURCE_DIR}/third_party/doctest)
target_include_directories(test_game SYSTEM PRIVATE ${CMAKE_SOURCE_DIR}/third_party)
add_test(NAME game COMMAND test_game)

# 게임 + 실제 libmtd + game/rules.json 통합 테스트 (S3-02 완료 기준)
add_executable(test_game_mtd tests/test_game_mtd.cpp)
target_link_libraries(test_game_mtd PRIVATE minesweeper_mtd)
target_include_directories(test_game_mtd SYSTEM PRIVATE ${CMAKE_SOURCE_DIR}/third_party/doctest)
target_compile_definitions(test_game_mtd PRIVATE
  MTD_GAME_RULES="${CMAKE_CURRENT_SOURCE_DIR}/rules.json"
  MTD_TEST_TMP="${CMAKE_CURRENT_BINARY_DIR}")
add_test(NAME game_mtd COMMAND test_game_mtd)

add_executable(test_game_baseline tests/test_baseline_monitor.cpp)
target_link_libraries(test_game_baseline PRIVATE minesweeper_baseline)
target_include_directories(test_game_baseline SYSTEM PRIVATE ${CMAKE_SOURCE_DIR}/third_party/doctest)
target_compile_definitions(test_game_baseline PRIVATE
  MTD_TEST_TMP="${CMAKE_CURRENT_BINARY_DIR}")
add_test(NAME game_baseline COMMAND test_game_baseline)
