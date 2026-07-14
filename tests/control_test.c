#include <assert.h>
#include <stdio.h>

#include "audio_controls.h"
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

    int fdn_input[4];
    audio_fdn_encode_stereo(1000, 0, fdn_input);
    assert(fdn_input[0] == 250);
    assert(fdn_input[1] == 250);
    assert(fdn_input[2] == 250);
    assert(fdn_input[3] == -250);
    assert(audio_fdn_decode_left(fdn_input) == 250);
    assert(audio_fdn_decode_right(fdn_input) == 0);

    audio_fdn_encode_stereo(0, 1000, fdn_input);
    assert(audio_fdn_decode_left(fdn_input) == 0);
    assert(audio_fdn_decode_right(fdn_input) == 250);

    audio_fdn_encode_stereo(1000, 1000, fdn_input);
    assert(audio_fdn_decode_left(fdn_input) == 250);
    assert(audio_fdn_decode_right(fdn_input) == 250);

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

    puts("gain, stereo FDN, output filters, pan and wet/dry controls passed");
    return 0;
}
