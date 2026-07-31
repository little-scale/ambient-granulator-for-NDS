#ifndef NDS_GRANULATOR_FREEVERB_LITE_H
#define NDS_GRANULATOR_FREEVERB_LITE_H

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define FREEVERB_CHANNELS 2
#define FREEVERB_COMBS 8
#define FREEVERB_ALLPASSES 4
#define FREEVERB_COMB_MAX_DELAY 4096
#define FREEVERB_ALLPASS_MAX_DELAY 1024

typedef struct {
    int16_t comb_delay[FREEVERB_CHANNELS][FREEVERB_COMBS]
                      [FREEVERB_COMB_MAX_DELAY];
    int comb_position[FREEVERB_CHANNELS][FREEVERB_COMBS];
    int32_t comb_filtered[FREEVERB_CHANNELS][FREEVERB_COMBS];
    int16_t allpass_delay[FREEVERB_CHANNELS][FREEVERB_ALLPASSES]
                         [FREEVERB_ALLPASS_MAX_DELAY];
    int allpass_position[FREEVERB_CHANNELS][FREEVERB_ALLPASSES];
} FreeverbLiteState;

static inline int16_t freeverb_lite_clamp(int32_t value)
{
    if (value < -32768)
        return -32768;
    if (value > 32767)
        return 32767;
    return (int16_t)value;
}

static inline void freeverb_lite_clear(FreeverbLiteState *state)
{
    memset(state, 0, sizeof(*state));
}

static inline int freeverb_lite_comb(
    FreeverbLiteState *state, int channel, int comb, int input,
    int length, int feedback_q15, int damp_q15, bool freeze)
{
    int *position = &state->comb_position[channel][comb];
    if (*position >= length)
        *position = 0;

    int delayed = state->comb_delay[channel][comb][*position];
    int32_t *filtered = &state->comb_filtered[channel][comb];
    if (freeze)
        *filtered = delayed;
    else
        *filtered += ((delayed - *filtered) * damp_q15) >> 15;

    int feedback = (*filtered * feedback_q15) >> 15;
    state->comb_delay[channel][comb][*position] =
        freeverb_lite_clamp(input + feedback);
    (*position)++;
    return delayed;
}

static inline int freeverb_lite_allpass(
    FreeverbLiteState *state, int channel, int allpass, int input,
    int length)
{
    int *position = &state->allpass_position[channel][allpass];
    if (*position >= length)
        *position = 0;

    int delayed = state->allpass_delay[channel][allpass][*position];
    int feedback = (delayed * 16384) >> 15;
    state->allpass_delay[channel][allpass][*position] =
        freeverb_lite_clamp(input + feedback);
    (*position)++;

    return delayed - ((input * 16384) >> 15);
}

static inline void freeverb_lite_process(
    FreeverbLiteState *state, int input_left, int input_right,
    const int comb_length[FREEVERB_CHANNELS][FREEVERB_COMBS],
    const int allpass_length[FREEVERB_CHANNELS][FREEVERB_ALLPASSES],
    int feedback_q15, int damp_q15, bool freeze,
    int *output_left, int *output_right)
{
    const int input[FREEVERB_CHANNELS] = {
        freeze ? 0 : input_left >> 2,
        freeze ? 0 : input_right >> 2,
    };
    int output[FREEVERB_CHANNELS];

    for (int channel = 0; channel < FREEVERB_CHANNELS; channel++) {
        int32_t parallel = 0;
        for (int comb = 0; comb < FREEVERB_COMBS; comb++)
            parallel += freeverb_lite_comb(
                state, channel, comb, input[channel],
                comb_length[channel][comb],
                feedback_q15, damp_q15, freeze);

        int diffuse = parallel >> 3;
        for (int allpass = 0; allpass < FREEVERB_ALLPASSES; allpass++)
            diffuse = freeverb_lite_allpass(
                state, channel, allpass, diffuse,
                allpass_length[channel][allpass]);
        output[channel] = diffuse;
    }

    *output_left = output[0];
    *output_right = output[1];
}

#endif
