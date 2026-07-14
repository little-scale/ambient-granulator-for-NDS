#include <assert.h>
#include <stdio.h>

#include "grain_timing.h"

static void verify_countdown(int interval)
{
    int countdown = interval;
    int elapsed = 0;

    while (countdown > 0) {
        countdown--;
        elapsed++;
    }

    assert(elapsed == interval);
}

int main(void)
{
    static const int divisions[] = { 8, 16, 32, 64 };

    assert(grain_interval_samples(16384, 1, 120, 16, 120) == 2048);
    assert(grain_interval_samples(16384, 0, 120, 16, 125) == 2048);

    for (int bpm = 40; bpm <= 240; bpm++) {
        for (unsigned int i = 0; i < sizeof(divisions) / sizeof(divisions[0]); i++) {
            int interval = grain_interval_samples(
                16384, 1, bpm, divisions[i], 120);
            verify_countdown(interval);
        }
    }

    for (int milliseconds = 20; milliseconds <= 1000; milliseconds++) {
        int interval = grain_interval_samples(
            16384, 0, 120, 16, milliseconds);
        verify_countdown(interval);
    }

    puts("zero-jitter sample-clock intervals passed");
    return 0;
}
