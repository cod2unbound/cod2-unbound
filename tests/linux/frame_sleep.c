/* Compare absolute sleep mechanisms on this Linux guest, without changing
 * process or machine settings. Run with cc -O2 tests/linux/frame_sleep.c. */
#define _GNU_SOURCE 1
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/prctl.h>
#include <sys/timerfd.h>
#include <time.h>
#include <unistd.h>

static void check(int ok, const char *what)
{
    if (!ok) {
        perror(what);
        exit(1);
    }
}

static uint64_t now_ns(void)
{
    struct timespec time;
    check(clock_gettime(CLOCK_MONOTONIC, &time) == 0, "clock_gettime");
    return (uint64_t)time.tv_sec * 1000000000 + time.tv_nsec;
}

static int compare(const void *a, const void *b)
{
    uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return (x > y) - (x < y);
}

static void trial(int fd, unsigned delay_us)
{
    enum { samples = 50 };
    uint64_t late[samples];
    for (int i = 0; i < samples; ++i) {
        uint64_t target = now_ns() + delay_us * 1000u;
        struct itimerspec timer = { .it_value = { target / 1000000000, target % 1000000000 } };
        if (fd < 0) {
            int result;
            do {
                result = clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &timer.it_value, NULL);
            } while (result == EINTR);
            if (result) errno = result;
            check(!result, "clock_nanosleep");
        } else {
            check(timerfd_settime(fd, TFD_TIMER_ABSTIME, &timer, NULL) == 0, "timerfd_settime");
            uint64_t expired;
            ssize_t n;
            do {
                n = read(fd, &expired, sizeof(expired));
            } while (n < 0 && errno == EINTR);
            check(n == sizeof(expired) && expired == 1, "read timerfd");
        }
        uint64_t end = now_ns();
        if (end < target) {
            fputs("Early wake\n", stderr);
            exit(1);
        }
        late[i] = end - target;
    }
    qsort(late, samples, sizeof(*late), compare);
    printf("%s request_us=%u samples=%d late_us_min=%.1f p50=%.1f p95=%.1f max=%.1f\n",
           fd < 0 ? "clock_nanosleep" : "timerfd", delay_us, samples, late[0] / 1e3,
           late[samples / 2] / 1e3, late[samples * 95 / 100] / 1e3, late[samples - 1] / 1e3);
}

int main(void)
{
    struct timespec res;
    check(clock_getres(CLOCK_MONOTONIC, &res) == 0, "clock_getres");
    int slack = prctl(PR_GET_TIMERSLACK, 0UL, 0UL, 0UL, 0UL);
    if (slack < 0) perror("PR_GET_TIMERSLACK");
    printf("CLOCK_MONOTONIC resolution_ns=%ld timer_slack_ns=%d\n", res.tv_nsec, slack);
    int fd = timerfd_create(CLOCK_MONOTONIC, TFD_CLOEXEC);
    if (fd < 0) perror("timerfd_create");
    const unsigned delays[] = {50, 125, 250, 500, 1000, 2000, 3000, 4000};
    for (unsigned i = 0; i < sizeof(delays) / sizeof(*delays); ++i) {
        trial(-1, delays[i]);
        if (fd >= 0) trial(fd, delays[i]);
    }
    if (fd >= 0) close(fd);
    return 0;
}
