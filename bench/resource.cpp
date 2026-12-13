/* resource.cpp — S5-13(T5) 감시 변수 수별 자원 측정
 *
 * 질문: 감시 변수 N개(1·10·100·1000)를 libmtd로 감시하면 대상 프로그램의 CPU·RSS·처리 지연이
 *       libmtd 없이 돌릴 때보다 얼마나 늘어나는가 (목표 docs/plan.md §1: 10개 기준 CPU +10%, 메모리 +20MB).
 *
 * 대상 흉내: 게임 루프처럼 tick_ms마다 한 번 "갱신"한다. 갱신 = 합법 구간(mtd_begin("tick")) 안에서
 *   N개 변수(uint32)를 1씩 올리고 mtd_end. libmtd 끔(--mtd 0)이면 같은 갱신을 begin/end 없이 한다.
 *   검사 스레드는 T = period_ms마다 N개를 섀도와 비교한다(실제 게임과 같은 경로).
 *
 * 측정 (워밍업 뒤 seconds초 구간):
 *   cpu_pct     프로세스 CPU 시간(getrusage RUSAGE_SELF, user+sys) / 벽시계 × 100 (코어 1개 = 100%)
 *   rss_kb      구간 끝 VmRSS (/proc/self/status), hwm_kb = VmHWM
 *   tick_us     갱신 1회(begin~end 포함) 걸린 시간 p50·p99·max (= 대상 지연: libmtd가 게임 루프에 더하는 시간)
 *   alerts      구간 시작부터 mtd_shutdown까지 받은 alert 수(정상 갱신만 하므로 0이어야 함).
 *               mtd_unwatch(해제 직전 검사)가 낸 alert는 검사 스레드가 늦게 전달할 수 있어,
 *               mtd_shutdown(남은 큐 전달) 뒤에 센다(S6-05, #52 사후 리뷰).
 *
 * 실행: bench_resource --vars N --mtd 0|1 [--seconds 10] [--tick-ms 10] [--period-ms 50] [--warmup 1]
 *       [--tamper-last 1]  검증용: 측정 뒤 해제 직전에 v0을 구간 밖에서 바꾼다 → alerts = 1이어야 한다
 * 출력: CSV 한 줄 (--header로 머리줄만 출력). 수집은 bench/run_resource.sh.
 */
#include "mtd.h"

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <sys/resource.h>
#include <time.h>
#include <vector>

namespace {

std::atomic<unsigned long> g_alerts{0};

void on_alert(const mtd_alert *, void *) { g_alerts.fetch_add(1, std::memory_order_relaxed); }

std::uint64_t mono_ns()
{
    timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<std::uint64_t>(ts.tv_sec) * 1000000000ull + static_cast<std::uint64_t>(ts.tv_nsec);
}

std::uint64_t cpu_ns()
{
    rusage ru{};
    getrusage(RUSAGE_SELF, &ru);
    auto tv = [](const timeval &t) {
        return static_cast<std::uint64_t>(t.tv_sec) * 1000000000ull + static_cast<std::uint64_t>(t.tv_usec) * 1000ull;
    };
    return tv(ru.ru_utime) + tv(ru.ru_stime);
}

void sleep_until(std::uint64_t ns)
{
    timespec ts{};
    ts.tv_sec = static_cast<time_t>(ns / 1000000000ull);
    ts.tv_nsec = static_cast<long>(ns % 1000000000ull);
    while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &ts, nullptr) != 0) {
    }
}

long status_kb(const char *key)
{
    FILE *f = std::fopen("/proc/self/status", "r");
    if (!f) return -1;
    char line[256];
    long v = -1;
    std::size_t klen = std::strlen(key);
    while (std::fgets(line, sizeof line, f)) {
        if (std::strncmp(line, key, klen) == 0 && line[klen] == ':') {
            v = std::strtol(line + klen + 1, nullptr, 10);
            break;
        }
    }
    std::fclose(f);
    return v;
}

double pct(std::vector<double> &v, double p)
{
    if (v.empty()) return 0;
    std::size_t i = static_cast<std::size_t>(p * static_cast<double>(v.size() - 1) + 0.5);
    return v[std::min(i, v.size() - 1)];
}

void usage()
{
    std::fprintf(stderr,
                 "usage: bench_resource --vars N --mtd 0|1 [--seconds S] [--tick-ms M] [--period-ms T] [--warmup W]\n"
                 "                      [--tamper-last 0|1]\n"
                 "       bench_resource --header\n");
}

}  // namespace

int main(int argc, char **argv)
{
    long vars = -1, use_mtd = -1, seconds = 10, tick_ms = 10, period_ms = 50, warmup = 1, tamper_last = 0;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--header") {
            std::printf("mtd,vars,period_ms,tick_ms,seconds,ticks,cpu_pct,rss_kb,hwm_kb,"
                        "tick_us_p50,tick_us_p99,tick_us_max,alerts\n");
            return 0;
        }
        if (i + 1 >= argc) { usage(); return 2; }
        const char *text = argv[++i];
        char *end = nullptr;
        long v = std::strtol(text, &end, 10);
        if (end == text || *end != '\0') { usage(); return 2; }  /* 숫자가 아닌 값 거부 */
        if (a == "--vars") vars = v;
        else if (a == "--mtd") use_mtd = v;
        else if (a == "--seconds") seconds = v;
        else if (a == "--tick-ms") tick_ms = v;
        else if (a == "--period-ms") period_ms = v;
        else if (a == "--warmup") warmup = v;
        else if (a == "--tamper-last") tamper_last = v;
        else { usage(); return 2; }
    }
    /* warmup < 0이면 uint64_t로 바뀌어 워밍업이 끝나지 않는다(S6-05, #52 사후 리뷰) */
    if (vars < 0 || (use_mtd != 0 && use_mtd != 1) || seconds <= 0 || tick_ms <= 0 || period_ms <= 0 ||
        warmup < 0 || (tamper_last != 0 && tamper_last != 1) || (tamper_last && (!use_mtd || vars < 1))) {
        usage();
        return 2;
    }

    std::vector<std::uint32_t> data(static_cast<std::size_t>(vars), 0);
    if (use_mtd) {
        mtd_config cfg{};
        cfg.period_ms = static_cast<unsigned>(period_ms);
        cfg.on_alert = on_alert;
        if (mtd_init(nullptr, &cfg) != MTD_OK) {
            std::fprintf(stderr, "mtd_init failed\n");
            return 1;
        }
        for (long i = 0; i < vars; ++i) {
            std::string name = "v" + std::to_string(i);
            if (mtd_watch(&data[static_cast<std::size_t>(i)], sizeof(std::uint32_t), name.c_str()) != MTD_OK) {
                std::fprintf(stderr, "mtd_watch failed at %ld\n", i);
                return 1;
            }
        }
    }

    auto tick = [&] {
        if (use_mtd) mtd_begin("tick");
        for (auto &x : data) {
            volatile std::uint32_t *p = &x;  // 컴파일러가 루프를 지우지 못하게
            *p = *p + 1;
        }
        if (use_mtd) mtd_end();
    };

    const std::uint64_t step = static_cast<std::uint64_t>(tick_ms) * 1000000ull;
    std::uint64_t next = mono_ns();
    std::uint64_t warm_end = next + static_cast<std::uint64_t>(warmup) * 1000000000ull;
    while (mono_ns() < warm_end) {
        tick();
        next += step;
        sleep_until(next);
    }

    std::vector<double> lat;
    lat.reserve(static_cast<std::size_t>(seconds * 1000 / tick_ms + 16));
    unsigned long alerts0 = g_alerts.load();
    std::uint64_t c0 = cpu_ns(), w0 = mono_ns();
    std::uint64_t end = w0 + static_cast<std::uint64_t>(seconds) * 1000000000ull;
    while (mono_ns() < end) {
        std::uint64_t t0 = mono_ns();
        tick();
        lat.push_back(static_cast<double>(mono_ns() - t0) / 1000.0);
        next += step;
        sleep_until(next);
    }
    std::uint64_t c1 = cpu_ns(), w1 = mono_ns();
    long rss = status_kb("VmRSS"), hwm = status_kb("VmHWM");
    if (use_mtd) {
        if (tamper_last) {  /* 검증용: 구간 밖 쓰기 → 해제 직전 검사(또는 주기 검사)가 alert 1건 */
            volatile std::uint32_t *p = &data[0];
            *p = *p + 1000;
        }
        for (long i = 0; i < vars; ++i) mtd_unwatch(&data[static_cast<std::size_t>(i)]);
        mtd_shutdown();  /* 남은 alert 큐를 전달한 뒤 돌아온다 */
    }
    unsigned long alerts = g_alerts.load() - alerts0;

    std::sort(lat.begin(), lat.end());
    double cpu_pct = 100.0 * static_cast<double>(c1 - c0) / static_cast<double>(w1 - w0);
    std::printf("%ld,%ld,%ld,%ld,%ld,%zu,%.3f,%ld,%ld,%.2f,%.2f,%.2f,%lu\n", use_mtd, vars, period_ms, tick_ms,
                seconds, lat.size(), cpu_pct, rss, hwm, pct(lat, 0.50), pct(lat, 0.99), lat.empty() ? 0 : lat.back(),
                alerts);
    return 0;
}
