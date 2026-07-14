#ifndef MICROPHONE_PCM_H
#define MICROPHONE_PCM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum {
    MICROPHONE_PCM_NATIVE,
    MICROPHONE_PCM_SIGN_FLIPPED,
    MICROPHONE_PCM_BYTE_SWAPPED,
    MICROPHONE_PCM_BYTE_SWAPPED_SIGN_FLIPPED,
    MICROPHONE_PCM_MODE_COUNT,
};

static inline int16_t microphone_pcm_decode(uint16_t bits, int mode)
{
    if (mode == MICROPHONE_PCM_BYTE_SWAPPED
            || mode == MICROPHONE_PCM_BYTE_SWAPPED_SIGN_FLIPPED)
        bits = (uint16_t)((bits << 8) | (bits >> 8));
    if (mode == MICROPHONE_PCM_SIGN_FLIPPED
            || mode == MICROPHONE_PCM_BYTE_SWAPPED_SIGN_FLIPPED)
        bits ^= 0x8000;
    return (int16_t)bits;
}

static inline int microphone_pcm_detect_mode(const int16_t *samples,
                                              size_t count)
{
    size_t native_alignment = 0;
    size_t swapped_alignment = 0;

    for (size_t i = 0; i < count; i++) {
        uint16_t bits = (uint16_t)samples[i];
        if ((bits & 0x000f) == 0)
            native_alignment++;
        bits = (uint16_t)((bits << 8) | (bits >> 8));
        if ((bits & 0x000f) == 0)
            swapped_alignment++;
    }

    // The DS ADC produces 12-bit samples left-aligned in 16-bit words, so the
    // low nibble is always zero. This is a stronger endianness signal than
    // numerical amplitude, because swapping a valid left-aligned sample can
    // make it look misleadingly quiet.
    bool byte_swapped = swapped_alignment > native_alignment;
    int native_mode = byte_swapped
        ? MICROPHONE_PCM_BYTE_SWAPPED : MICROPHONE_PCM_NATIVE;
    int flipped_mode = byte_swapped
        ? MICROPHONE_PCM_BYTE_SWAPPED_SIGN_FLIPPED
        : MICROPHONE_PCM_SIGN_FLIPPED;

    uint64_t native_energy = 0;
    uint64_t flipped_energy = 0;
    uint64_t native_variation = 0;
    uint64_t flipped_variation = 0;
    int previous_native = 0;
    int previous_flipped = 0;

    for (size_t i = 0; i < count; i++) {
        uint16_t bits = (uint16_t)samples[i];
        int native = microphone_pcm_decode(bits, native_mode);
        int flipped = microphone_pcm_decode(bits, flipped_mode);
        native_energy += native < 0
            ? (uint32_t)(-native) : (uint32_t)native;
        flipped_energy += flipped < 0
            ? (uint32_t)(-flipped) : (uint32_t)flipped;
        if (i > 0) {
            int difference = native - previous_native;
            native_variation += difference < 0
                ? (uint32_t)(-difference) : (uint32_t)difference;
            difference = flipped - previous_flipped;
            flipped_variation += difference < 0
                ? (uint32_t)(-difference) : (uint32_t)difference;
        }
        previous_native = native;
        previous_flipped = flipped;
    }

    uint64_t native_score = native_energy + native_variation * 4;
    uint64_t flipped_score = flipped_energy + flipped_variation * 4;
    return flipped_score < native_score ? flipped_mode : native_mode;
}

static inline int microphone_pcm_normalize(int16_t *samples, size_t count)
{
    int mode = microphone_pcm_detect_mode(samples, count);
    if (mode == MICROPHONE_PCM_NATIVE)
        return mode;

    for (size_t i = 0; i < count; i++)
        samples[i] = microphone_pcm_decode((uint16_t)samples[i], mode);
    return mode;
}

#endif
