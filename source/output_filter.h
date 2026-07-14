#ifndef NDS_GRANULATOR_OUTPUT_FILTER_H
#define NDS_GRANULATOR_OUTPUT_FILTER_H

#include <stdint.h>

typedef struct {
    int highpass_previous_input;
    int highpass_output;
    int lowpass_output;
} OutputFilterState;

static inline int output_filter_lowpass_alpha_q15(int cutoff_hz,
                                                   int sample_rate)
{
    int omega_q15 = (int)(((int64_t)cutoff_hz * 205887) / sample_rate);
    return (int)(((int64_t)omega_q15 << 15) / (32768 + omega_q15));
}

static inline int output_filter_highpass_alpha_q15(int cutoff_hz,
                                                    int sample_rate)
{
    int omega_q15 = (int)(((int64_t)cutoff_hz * 205887) / sample_rate);
    return (int)(((int64_t)32768 << 15) / (32768 + omega_q15));
}

static inline int output_filter_process(OutputFilterState *state, int input,
                                        int highpass_enabled,
                                        int highpass_alpha_q15,
                                        int lowpass_enabled,
                                        int lowpass_alpha_q15)
{
    int filtered = input;
    if (highpass_enabled) {
        int difference = state->highpass_output + input
                       - state->highpass_previous_input;
        state->highpass_output = (int)(((int64_t)difference
                                      * highpass_alpha_q15) >> 15);
        state->highpass_previous_input = input;
        filtered = state->highpass_output;
    } else {
        state->highpass_previous_input = input;
        state->highpass_output = 0;
    }

    if (lowpass_enabled) {
        state->lowpass_output += (int)(((int64_t)(filtered
                                    - state->lowpass_output)
                                    * lowpass_alpha_q15) >> 15);
        filtered = state->lowpass_output;
    } else {
        state->lowpass_output = filtered;
    }
    return filtered;
}

#endif
