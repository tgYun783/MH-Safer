# T5 자원 측정. 측정 프로그램은 ctest에 넣지 않는다(실행 시간·환경 의존). 수동 실행.
#   S2-14: bench_array_compare — 배열 바이트 비교 오버헤드 (docs/poc/array-compare.md)
add_executable(bench_array_compare array_compare.cpp)
target_link_libraries(bench_array_compare PRIVATE mtd)
#   S5-13: bench_resource — 감시 변수 수별 CPU·RSS·대상 지연 (bench/README.md, bench/run_resource.sh)
add_executable(bench_resource resource.cpp)
target_link_libraries(bench_resource PRIVATE mtd)
