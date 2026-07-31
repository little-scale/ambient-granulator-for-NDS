#ifndef NDS_GRANULATOR_AUDIO_CONTROLS_H
#define NDS_GRANULATOR_AUDIO_CONTROLS_H

static inline int audio_pan_left_percent(int pan)
{
    return pan <= 0 ? 100 : 100 - pan;
}

static inline int audio_pan_right_percent(int pan)
{
    return pan >= 0 ? 100 : 100 + pan;
}

static inline int audio_wet_dry_mix(int dry, int wet, int wet_percent)
{
    return (dry * (100 - wet_percent) + wet * wet_percent) / 100;
}

static inline int audio_db_gain_q12(int decibels)
{
    static const int gains[] = {
        258, 290, 325, 365, 410, 460, 516, 579, 649, 728, 817,
        917, 1029, 1154, 1295, 1453, 1631, 1830, 2053, 2303, 2584,
        2900, 3254, 3651, 4096, 4596, 5157, 5786, 6492, 7284, 8173,
        9170, 10289, 11544, 12953, 14533, 16306, 18296, 20529,
        23034, 25844, 28997, 32536
    };
    if (decibels < -24)
        decibels = -24;
    if (decibels > 18)
        decibels = 18;
    return gains[decibels + 24];
}

static inline unsigned int audio_pitch_step_q16(int pitch_cents)
{
    static const unsigned int semitone_steps_q14[] = {
        4096, 4340, 4598, 4871, 5161, 5468, 5793, 6137, 6502, 6889,
        7298, 7732, 8192, 8679, 9195, 9742, 10322, 10935, 11585, 12274,
        13004, 13777, 14596, 15464, 16384, 17358, 18390, 19484, 20643,
        21871, 23170, 24548, 26008, 27554, 29193, 30929, 32768, 34716,
        36781, 38968, 41285, 43742, 46341, 49097, 52016, 55109, 58386,
        61858, 65536
    };

    if (pitch_cents < -2400)
        pitch_cents = -2400;
    if (pitch_cents > 2400)
        pitch_cents = 2400;

    int semitone = pitch_cents / 100;
    int cents = pitch_cents - semitone * 100;
    int index = semitone + 24;
    unsigned int step_q14 = semitone_steps_q14[index];

    if (cents > 0) {
        unsigned int next = semitone_steps_q14[index + 1];
        step_q14 += (next - step_q14) * (unsigned int)cents / 100;
    } else if (cents < 0) {
        unsigned int previous = semitone_steps_q14[index - 1];
        step_q14 -= (step_q14 - previous) * (unsigned int)(-cents) / 100;
    }

    return step_q14 * 4;
}

static inline int audio_feedback_nudge_tenths(int current, int direction)
{
    if (direction > 0) {
        if (current < 990)
            current = ((current / 10) + 1) * 10;
        else
            current++;
    } else if (direction < 0) {
        if (current > 990)
            current--;
        else if (current > 0)
            current = ((current - 1) / 10) * 10;
    }

    if (current < 0)
        return 0;
    if (current > 999)
        return 999;
    return current;
}

static inline int audio_peak_dbfs(int peak)
{
    static const unsigned short thresholds[] = {
        32767, 29204, 26028, 23197, 20675, 18426, 16422, 14636,
        13045, 11626, 10362, 9235, 8231, 7336, 6538, 5827,
        5193, 4628, 4125, 3677, 3277, 2920, 2603, 2320,
        2067, 1843, 1642, 1464, 1304, 1163, 1036, 923,
        823, 734, 654, 583, 519, 463, 413, 368,
        328, 292, 260, 232, 207, 184, 164, 146,
        130, 116, 104, 92, 82, 73, 65, 58,
        52, 46, 41, 37, 33
    };

    if (peak < 0)
        peak = -peak;
    if (peak > 32767)
        peak = 32767;

    for (unsigned int attenuation = 0;
         attenuation < sizeof(thresholds) / sizeof(thresholds[0]);
         attenuation++) {
        if (peak >= thresholds[attenuation])
            return -(int)attenuation;
    }
    return -60;
}

static inline int audio_meter_percent(int peak)
{
    if (peak <= 0)
        return 0;
    return (audio_peak_dbfs(peak) + 60) * 100 / 60;
}

#endif
