#include <assert.h>
#include <stdint.h>
#include <stdio.h>

#include "microphone_pcm.h"

static void encode(int16_t *destination, const int16_t *source, size_t count,
                   int mode)
{
    for (size_t i = 0; i < count; i++) {
        uint16_t bits = (uint16_t)source[i];
        if (mode == MICROPHONE_PCM_SIGN_FLIPPED
                || mode == MICROPHONE_PCM_BYTE_SWAPPED_SIGN_FLIPPED)
            bits ^= 0x8000;
        if (mode == MICROPHONE_PCM_BYTE_SWAPPED
                || mode == MICROPHONE_PCM_BYTE_SWAPPED_SIGN_FLIPPED)
            bits = (uint16_t)((bits << 8) | (bits >> 8));
        destination[i] = (int16_t)bits;
    }
}

static void verify_mode(const int16_t *original, size_t count, int mode)
{
    int16_t encoded[16];
    assert(count <= sizeof(encoded) / sizeof(encoded[0]));
    encode(encoded, original, count, mode);
    int detected = microphone_pcm_normalize(encoded, count);
    if (detected != mode)
        printf("expected mode %d, detected %d\n", mode, detected);
    assert(detected == mode);
    for (size_t i = 0; i < count; i++)
        assert(encoded[i] == original[i]);
}

int main(void)
{
    static const int16_t quiet_audio[] = {
        -1200, -800, -400, -96, 0, 96, 400, 800,
        1200, 704, 208, -208, -704, -1104, 304, -304,
    };
    static const int16_t loud_sine[] = {
        0, 12000, 23008, 30000, 32752, 30000, 23008, 12000,
        0, -12000, -23008, -30000, -32752, -30000, -23008, -12000,
    };

    verify_mode(quiet_audio, 16, MICROPHONE_PCM_NATIVE);
    verify_mode(quiet_audio, 16, MICROPHONE_PCM_SIGN_FLIPPED);
    verify_mode(quiet_audio, 16, MICROPHONE_PCM_BYTE_SWAPPED);
    verify_mode(quiet_audio, 16,
                MICROPHONE_PCM_BYTE_SWAPPED_SIGN_FLIPPED);
    verify_mode(loud_sine, 16, MICROPHONE_PCM_NATIVE);
    verify_mode(loud_sine, 16, MICROPHONE_PCM_SIGN_FLIPPED);
    verify_mode(loud_sine, 16, MICROPHONE_PCM_BYTE_SWAPPED);
    verify_mode(loud_sine, 16,
                MICROPHONE_PCM_BYTE_SWAPPED_SIGN_FLIPPED);
    puts("microphone PCM format detection passed");
    return 0;
}
