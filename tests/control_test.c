#include <assert.h>
#include <stdio.h>

#include "audio_controls.h"
#include "freeverb_lite.h"
#include "output_filter.h"

int main(void)
{
    assert(audio_pan_left_percent(-100) == 100);
    assert(audio_pan_right_percent(-100) == 0);
    assert(audio_pan_left_percent(0) == 100);
    assert(audio_pan_right_percent(0) == 100);
    assert(audio_pan_left_percent(100) == 0);
    assert(audio_pan_right_percent(100) == 100);

    assert(audio_wet_dry_mix(1000, -500, 0) == 1000);
    assert(audio_wet_dry_mix(1000, -500, 100) == -500);
    assert(audio_wet_dry_mix(1000, 0, 25) == 750);

    assert(audio_db_gain_q12(-24) == 258);
    assert(audio_db_gain_q12(0) == 4096);
    assert(audio_db_gain_q12(6) == 8173);
    assert(audio_db_gain_q12(18) == 32536);

    assert(audio_pitch_step_q16(0) == 65536);
    assert(audio_pitch_step_q16(1200) == 131072);
    assert(audio_pitch_step_q16(-1200) == 32768);
    assert(audio_pitch_step_q16(50) > audio_pitch_step_q16(0));
    assert(audio_pitch_step_q16(50) < audio_pitch_step_q16(100));
    assert(audio_pitch_step_q16(-50) < audio_pitch_step_q16(0));
    assert(audio_pitch_step_q16(-50) > audio_pitch_step_q16(-100));
    assert(audio_pitch_step_q16(2401) == audio_pitch_step_q16(2400));
    assert(audio_pitch_step_q16(-2401) == audio_pitch_step_q16(-2400));

    assert(audio_feedback_nudge_tenths(980, 1) == 990);
    assert(audio_feedback_nudge_tenths(990, 1) == 991);
    assert(audio_feedback_nudge_tenths(998, 1) == 999);
    assert(audio_feedback_nudge_tenths(999, 1) == 999);
    assert(audio_feedback_nudge_tenths(999, -1) == 998);
    assert(audio_feedback_nudge_tenths(991, -1) == 990);
    assert(audio_feedback_nudge_tenths(990, -1) == 980);

    assert(audio_peak_dbfs(32767) == 0);
    assert(audio_peak_dbfs(16422) == -6);
    assert(audio_peak_dbfs(1036) == -30);
    assert(audio_peak_dbfs(33) == -60);
    assert(audio_peak_dbfs(0) == -60);
    assert(audio_meter_percent(32767) == 100);
    assert(audio_meter_percent(1036) == 50);
    assert(audio_meter_percent(0) == 0);

    static FreeverbLiteState reverb;
    static const int comb_length[FREEVERB_CHANNELS][FREEVERB_COMBS] = {
        { 31, 43, 59, 73, 97, 127, 157, 191 },
        { 37, 47, 67, 83, 103, 137, 163, 199 },
    };
    static const int
        allpass_length[FREEVERB_CHANNELS][FREEVERB_ALLPASSES] = {
            { 7, 13, 19, 29 },
            { 11, 17, 23, 31 },
        };
    long long reverb_energy = 0;
    long long frozen_late_energy = 0;
    long long stereo_difference = 0;
    for (int frame = 0; frame < 12000; frame++) {
        int input = frame < 512 ? ((frame & 16) ? 12000 : -12000) : 0;
        bool freeze = frame >= 1024;
        int wet_left;
        int wet_right;
        freeverb_lite_process(
            &reverb, input, input, comb_length, allpass_length,
            freeze ? 32768 : 30000, 32767, freeze,
            &wet_left, &wet_right);
        int absolute_left = wet_left < 0 ? -wet_left : wet_left;
        int absolute_right = wet_right < 0 ? -wet_right : wet_right;
        int difference = wet_left - wet_right;
        if (difference < 0)
            difference = -difference;
        reverb_energy += absolute_left + absolute_right;
        stereo_difference += difference;
        if (frame >= 10000)
            frozen_late_energy += absolute_left + absolute_right;
    }
    assert(reverb_energy > 0);
    assert(stereo_difference > 0);
    assert(frozen_late_energy > 0);

    int lowpass_alpha = output_filter_lowpass_alpha_q15(1000, 16384);
    int highpass_alpha = output_filter_highpass_alpha_q15(1000, 16384);
    assert(lowpass_alpha > 0 && lowpass_alpha < 32768);
    assert(highpass_alpha > 0 && highpass_alpha < 32768);

    OutputFilterState bypass = { 0 };
    assert(output_filter_process(&bypass, 1234, 0, 0, 0, 0) == 1234);

    OutputFilterState lowpass = { 0 };
    int lowpass_first = output_filter_process(
        &lowpass, 1000, 0, 0, 1, lowpass_alpha);
    int lowpass_later = lowpass_first;
    for (int i = 0; i < 128; i++)
        lowpass_later = output_filter_process(
            &lowpass, 1000, 0, 0, 1, lowpass_alpha);
    assert(lowpass_first > 0 && lowpass_first < 1000);
    assert(lowpass_later > lowpass_first && lowpass_later <= 1000);

    OutputFilterState highpass = { 0 };
    int highpass_first = output_filter_process(
        &highpass, 1000, 1, highpass_alpha, 0, 0);
    int highpass_later = highpass_first;
    for (int i = 0; i < 128; i++)
        highpass_later = output_filter_process(
            &highpass, 1000, 1, highpass_alpha, 0, 0);
    assert(highpass_first > 0);
    assert(highpass_later >= 0 && highpass_later < highpass_first);

    puts("gain, Freeverb-lite, output filters, pan and wet/dry controls passed");
    return 0;
}
