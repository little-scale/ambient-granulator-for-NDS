#include <nds.h>
#include <filesystem.h>
#include <fat.h>
#include <maxmod9.h>
#include <nds/arm9/dldi.h>
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include "grain_timing.h"
#include "grain_position.h"
#include "audio_controls.h"
#include "freeverb_lite.h"
#include "output_filter.h"
#include "network.h"
#include "osc.h"
#include "microphone_pcm.h"

#define SCREEN_WIDTH 256
#define SCREEN_HEIGHT 192
#define SAMPLE_RATE 16384
#define MAX_GRAIN_SAMPLES 8192
#define GRAIN_VOICES 4
#define GRAIN_MARKERS 16
#define MARKER_QUEUE_SIZE 32
#define STREAM_BUFFER_SAMPLES 1024
#define MARKER_LIFETIME 18
#define WAVEFORM_ZERO_Y 95
#define MARKER_HALF_HEIGHT 32
#define BANK_ENTRIES_OFFSET 64
#define BANK_ENTRY_SIZE 64
#define BANK_NAME_SIZE 32
#define BANK_MAX_ENTRIES 64
#define BANK_DATA_OFFSET (BANK_ENTRIES_OFFSET + BANK_ENTRY_SIZE * BANK_MAX_ENTRIES)
#define MIC_MAX_SAMPLES (SAMPLE_RATE * 4)
#define MIC_TRANSFER_BYTES 1024
#define MIC_MIN_SAMPLES 256
#define METER_PEAK_HOLD_TICKS 40
#define METER_UPDATE_FRAMES 3
#define STARTUP_GRAINS 4
#define KIOSK_MIN_INTERVAL_FRAMES (30 * 60)
#define KIOSK_INTERVAL_SPAN_FRAMES (30 * 60 + 1)
#define KIOSK_REFREEZE_FRAMES 60
#define KIOSK_INPUT_MASK \
    (KEY_A | KEY_B | KEY_SELECT | KEY_START | KEY_RIGHT | KEY_LEFT \
     | KEY_UP | KEY_DOWN | KEY_R | KEY_L | KEY_X | KEY_Y | KEY_TOUCH)

typedef struct {
    const char *name;
    int value;
    int minimum;
    int maximum;
    int step;
    int coarse_step;
    const char *unit;
} Parameter;

enum {
    PARAM_RANGE,
    PARAM_PITCH,
    PARAM_PITCH_DEVIATION,
    PARAM_FINE_TUNE,
    PARAM_FINE_DEVIATION,
    PARAM_CLOCK,
    PARAM_BPM,
    PARAM_DIVISION,
    PARAM_INTERVAL,
    PARAM_JITTER,
    PARAM_GRAINS,
    PARAM_LENGTH,
    PARAM_ATTACK,
    PARAM_RELEASE,
    PARAM_GAIN,
    PARAM_VOLUME,
    PARAM_PAN,
    PARAM_PAN_DIVERGENCE,
    PARAM_REVERB,
    PARAM_REVERB_FEEDBACK,
    PARAM_REVERB_SIZE,
    PARAM_REVERB_DAMP,
    PARAM_REVERB_FREEZE,
    PARAM_HIGHPASS,
    PARAM_LOWPASS,
    PARAM_COUNT,
};

static Parameter parameters[] = {
    { "RANGE",     24, -128,  128,  1,  16, "PX" },
    { "PITCH",      0, -24,   24,  1,  12, "ST" },
    { "P DEV",      0,   0,   12,  1,   4, "ST" },
    { "FINE",       0, -100,  100,  1,  10, "CT" },
    { "F DEV",      0,   0,  100,  1,  10, "CT" },
    { "CLOCK",      1,   0,    1,  1,   1, "" },
    { "BPM",       98,  40,  240,  1,  10, "" },
    { "DIV",        0,   0,    3,  1,   1, "" },
    { "INTERVAL", 120,  20, 1000, 10, 100, "MS" },
    { "JITTER",    20,   0,  100,  5,  20, "%" },
    { "GRAINS",     8,   1,   32,  1,   4, "" },
    { "LENGTH",   420,  20,  500, 10, 100, "MS" },
    { "ATTACK",    50,   0,   50,  5,  20, "%" },
    { "RELEASE",   50,   0,   50,  5,  20, "%" },
    { "GAIN",       0, -24,   18,  1,   6, "DB" },
    { "VOL",      400,   0,  400,  1,  10, "%" },
    { "PAN",        0, -100,  100,  1,  10, "%" },
    { "PN DEV",    50,   0,  100,  1,  10, "%" },
    { "REV",      100,   0,  100,  1,  10, "%" },
    { "FEEDBACK", 999,   0,  999,  1, 100, "%" },
    { "SIZE",     100,   0,  100,  1,  10, "%" },
    { "DAMP",       5,   0,  100,  1,  10, "%" },
    { "FREEZE",     0,   0,    1,  1,   1, "" },
    { "HPF",        0,   0, 4000, 50, 500, "HZ" },
    { "LPF",     8000, 200, 8000, 50, 500, "HZ" },
};

static const u8 parameter_rows[] = {
    1, 2, 3, 4, 5, 7, 8, 9, 8, 10, 12,
    1, 2, 3, 4, 5, 6, 7, 9, 10, 11, 12, 13, 14, 15
};

static const u8 parameter_columns[] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    18, 18, 18, 18, 18, 18, 18, 18, 18, 18, 18, 18, 18, 18
};

static const u8 parameter_value_columns[] = {
    8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8,
    27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27, 27
};

static const int divisions[] = { 8, 16, 32, 64 };
static const int startup_pitches[] = { 0, 7, 12, 17, 19 };
static const int kiosk_pitches[] = { 0, 7, 12 };

typedef struct {
    volatile bool active;
    const s16 *source;
    u32 position_q16;
    u32 step_q16;
    int length;
    int attack_samples;
    int release_samples;
    int attack_gain_step_q8;
    int release_gain_step_q8;
    int left_gain_q8;
    int right_gain_q8;
} GrainVoice;

static GrainVoice grain_voices[GRAIN_VOICES];
static FreeverbLiteState reverb_state __attribute__((aligned(32)));
static volatile int reverb_comb_length[FREEVERB_CHANNELS][FREEVERB_COMBS];
static volatile int
    reverb_allpass_length[FREEVERB_CHANNELS][FREEVERB_ALLPASSES];
static volatile int reverb_feedback_q15 = 24500;
static volatile int reverb_damp_q15 = 21067;
static volatile int reverb_wet = 32;
static volatile bool reverb_freeze;
static OutputFilterState output_filter_state[2];
static volatile int output_highpass_enabled;
static volatile int output_highpass_alpha_q15;
static volatile int output_lowpass_enabled;
static volatile int output_lowpass_alpha_q15;
static volatile int output_meter_block_peak[2];
static int output_meter_level[2];
static int output_meter_percent[2];
static int output_meter_peak;
static int output_meter_peak_db = -60;
static int output_meter_peak_hold_ticks;
static int output_meter_update_frames;
static bool kiosk_mode_active = true;
static int kiosk_frames_until_change;
static int kiosk_refreeze_countdown;
static int next_voice;
static int selected_parameter;
static volatile int selected_sample;
static int menu_cursor;
static bool sample_menu_open;
static int playhead_x = 0x80;
static volatile int grain_count;
static bool b_pressed;
static bool b_used;
static u16 *settings_framebuffer;
static u16 *waveform_framebuffer;
static u16 waveform_base[SCREEN_WIDTH * SCREEN_HEIGHT]
    __attribute__((aligned(32)));
static s16 waveform_top[SCREEN_WIDTH];
static s16 waveform_bottom[SCREEN_WIDTH];
static volatile int burst_request_center;
static volatile int burst_request_count;
static volatile u32 burst_request_serial;
static volatile bool touch_gate_active;
static volatile int touch_gate_center = 0x80;
static u32 audio_burst_serial;
static int audio_burst_center;
static int audio_burst_remaining;
static int audio_samples_until_grain;
static u32 random_state = 0x6D2B79F5;
static int marker_x[GRAIN_MARKERS];
static int marker_ttl[GRAIN_MARKERS];
static int next_marker;
static int marker_queue[MARKER_QUEUE_SIZE];
static volatile u8 marker_queue_read;
static volatile u8 marker_queue_write;
static bool waveform_dirty;
static NetworkState network_state;
static s16 microphone_sample[MIC_MAX_SAMPLES]
    __attribute__((aligned(32)));
static u8 microphone_transfer[MIC_TRANSFER_BYTES]
    __attribute__((aligned(32)));
static volatile int microphone_capture_samples;
static volatile int microphone_sample_count;
static volatile bool microphone_recording;
static volatile bool microphone_buffer_full;
static volatile bool microphone_sample_active;
static bool microphone_available;
static int microphone_pcm_mode;
static u8 sample_bank_header[BANK_DATA_OFFSET]
    __attribute__((aligned(32)));
static FILE *sample_bank_file;
static long sample_bank_file_offset;
static u32 sample_bank_file_span;
static bool sample_bank_available;
static s16 silent_sample[256];
static s16 *loaded_sample = silent_sample;
static int loaded_sample_count = 256;
static int bank_nitro_status;
static int bank_fat_status;
static int bank_debug_errno;
static int bank_scan_directories;
static int bank_scan_files;
static int bank_header_matches;
static int bank_rom_error;
static bool bank_argv_available;
static bool bank_dldi_valid;
static char bank_dldi_name[25];

static void draw_text(u16 *framebuffer, int column, int row,
                      const char *text, bool inverted);

static const u8 digit_font[12][7] = {
    { 14, 17, 19, 21, 25, 17, 14 },
    {  4, 12,  4,  4,  4,  4, 14 },
    { 14, 17,  1,  2,  4,  8, 31 },
    { 30,  1,  1, 14,  1,  1, 30 },
    {  2,  6, 10, 18, 31,  2,  2 },
    { 31, 16, 16, 30,  1,  1, 30 },
    { 14, 16, 16, 30, 17, 17, 14 },
    { 31,  1,  2,  4,  8,  8,  8 },
    { 14, 17, 17, 14, 17, 17, 14 },
    { 14, 17, 17, 15,  1,  1, 14 },
    {  0,  4,  4, 31,  4,  4,  0 },
    {  0,  0,  0, 31,  0,  0,  0 },
};

static const u8 alphabet_font[26][7] = {
    { 14, 17, 17, 31, 17, 17, 17 }, { 30, 17, 17, 30, 17, 17, 30 },
    { 14, 17, 16, 16, 16, 17, 14 }, { 30, 17, 17, 17, 17, 17, 30 },
    { 31, 16, 16, 30, 16, 16, 31 }, { 31, 16, 16, 30, 16, 16, 16 },
    { 14, 17, 16, 23, 17, 17, 15 }, { 17, 17, 17, 31, 17, 17, 17 },
    { 14,  4,  4,  4,  4,  4, 14 }, {  7,  2,  2,  2, 18, 18, 12 },
    { 17, 18, 20, 24, 20, 18, 17 }, { 16, 16, 16, 16, 16, 16, 31 },
    { 17, 27, 21, 21, 17, 17, 17 }, { 17, 25, 21, 19, 17, 17, 17 },
    { 14, 17, 17, 17, 17, 17, 14 }, { 30, 17, 17, 30, 16, 16, 16 },
    { 14, 17, 17, 17, 21, 18, 13 }, { 30, 17, 17, 30, 20, 18, 17 },
    { 15, 16, 16, 14,  1,  1, 30 }, { 31,  4,  4,  4,  4,  4,  4 },
    { 17, 17, 17, 17, 17, 17, 14 }, { 17, 17, 17, 17, 10, 10,  4 },
    { 17, 17, 17, 21, 21, 21, 10 }, { 17, 17, 10,  4, 10, 17, 17 },
    { 17, 17, 10,  4,  4,  4,  4 }, { 31,  1,  2,  4,  8, 16, 31 },
};

static const u8 percent_glyph[7] = { 17, 2, 4, 4, 8, 16, 17 };
static const u8 dot_glyph[7] = { 0, 0, 0, 0, 0, 12, 12 };

static u32 bank_u32(int offset)
{
    return (u32)sample_bank_header[offset]
         | ((u32)sample_bank_header[offset + 1] << 8)
         | ((u32)sample_bank_header[offset + 2] << 16)
         | ((u32)sample_bank_header[offset + 3] << 24);
}

static int bank_sample_count(void)
{
    if (!sample_bank_available)
        return 1;
    int count = (int)bank_u32(16);
    if (count < 1)
        return 1;
    if (count > BANK_MAX_ENTRIES)
        return BANK_MAX_ENTRIES;
    return count;
}

static int bank_entry_offset(int index)
{
    return BANK_ENTRIES_OFFSET + index * BANK_ENTRY_SIZE;
}

static const char *bank_sample_name(int index)
{
    if (!sample_bank_available)
        return "NO SAMPLE BANK";
    return (const char *)(sample_bank_header + bank_entry_offset(index));
}

static const s16 *sample_data(void)
{
    if (microphone_sample_active)
        return microphone_sample;
    return loaded_sample;
}

static int sample_count(void)
{
    if (microphone_sample_active)
        return microphone_sample_count;
    return loaded_sample_count;
}

static bool bank_magic_matches(const u8 *bytes)
{
    static const u8 encoded_magic[8] = {
        0xEB, 0xE1, 0xF6, 0xE2, 0xF7, 0xEB, 0x95, 0x94
    };
    for (int i = 0; i < 8; i++) {
        if ((bytes[i] ^ 0xA5) != encoded_magic[i])
            return false;
    }
    return true;
}

static bool read_and_validate_bank_header(void)
{
    if (!sample_bank_file
            || fseek(sample_bank_file, sample_bank_file_offset, SEEK_SET) != 0)
        return false;
    if (fread(sample_bank_header, 1, sizeof(sample_bank_header),
              sample_bank_file) != sizeof(sample_bank_header))
        return false;
    if (!bank_magic_matches(sample_bank_header)
            || bank_u32(8) != 1
            || bank_u32(12) < BANK_DATA_OFFSET
            || bank_u32(12) > sample_bank_file_span
            || bank_u32(16) < 1
            || bank_u32(16) > BANK_MAX_ENTRIES
            || bank_u32(24) != SAMPLE_RATE
            || bank_u32(28) != BANK_ENTRY_SIZE
            || bank_u32(32) != BANK_MAX_ENTRIES
            || bank_u32(36) != BANK_DATA_OFFSET)
        return false;

    return true;
}

static bool nds_extension(const char *name)
{
    size_t length = strlen(name);
    if (length < 4 || name[length - 4] != '.')
        return false;
    char n = name[length - 3];
    char d = name[length - 2];
    char s = name[length - 1];
    return (n == 'n' || n == 'N') && (d == 'd' || d == 'D')
        && (s == 's' || s == 'S');
}

static bool open_bank_from_rom(const char *path)
{
    bank_scan_files++;
    FILE *rom = fopen(path, "rb");
    if (!rom)
        return false;

    tNDSHeader header;
    if (fread(&header, 1, sizeof(header), rom) != sizeof(header)
            || header.arm9romOffset < 0x4000
            || header.fatOffset < 0x8000 || header.fatSize < 8
            || (header.fatSize & 7) != 0) {
        fclose(rom);
        return false;
    }
    if (memcmp(header.gameTitle, __NDSHeader->gameTitle,
               sizeof(header.gameTitle)) == 0)
        bank_header_matches++;

    // Flashcart loaders may rewrite the header in RAM, so don't require an
    // exact match. Inspect each NitroFS FAT entry and accept only a file with
    // a fully valid granulator-bank header.
    u32 file_count = header.fatSize / 8;
    for (u32 file_index = 0; file_index < file_count; file_index++) {
        u32 bounds[2];
        if (fseek(rom, (long)header.fatOffset + (long)file_index * 8,
                  SEEK_SET) != 0
                || fread(bounds, sizeof(bounds), 1, rom) != 1) {
            bank_rom_error = 1;
            break;
        }
        if (bounds[1] <= bounds[0]
                || bounds[1] - bounds[0] < BANK_DATA_OFFSET)
            continue;

        sample_bank_file = rom;
        sample_bank_file_offset = (long)bounds[0];
        sample_bank_file_span = bounds[1] - bounds[0];
        if (read_and_validate_bank_header())
            return true;
    }

    bank_rom_error = bank_rom_error ? bank_rom_error : 3;
    fclose(rom);
    sample_bank_file = NULL;
    return false;
}

static bool find_running_rom(const char *directory_path, int depth)
{
    DIR *directory = opendir(directory_path);
    if (!directory)
        return false;
    bank_scan_directories++;

    struct dirent *entry;
    while ((entry = readdir(directory)) != NULL) {
        if (entry->d_name[0] == '.')
            continue;

        char path[512];
        size_t directory_length = strlen(directory_path);
        snprintf(path, sizeof(path), "%s%s%s", directory_path,
                 directory_length > 0
                     && directory_path[directory_length - 1] == '/' ? "" : "/",
                 entry->d_name);

        struct stat info;
        if (stat(path, &info) != 0)
            continue;
        if (S_ISREG(info.st_mode) && nds_extension(entry->d_name)
                && open_bank_from_rom(path)) {
            closedir(directory);
            return true;
        }
        if (depth > 0 && S_ISDIR(info.st_mode)
                && find_running_rom(path, depth - 1)) {
            closedir(directory);
            return true;
        }
    }

    closedir(directory);
    return false;
}

static bool initialize_sample_bank(void)
{
    bank_argv_available = (__system_argv->argvMagic == ARGV_MAGIC)
        && (__system_argv->argc >= 1) && (__system_argv->argv[0] != NULL);
    bank_dldi_valid = dldiIsValid(io_dldi_data);
    snprintf(bank_dldi_name, sizeof(bank_dldi_name), "%.24s",
             io_dldi_data->friendlyName);

    if (nitroFSInit(NULL)) {
        bank_nitro_status = 2;
        sample_bank_file = fopen("nitro:/sample_bank.bin", "rb");
        if (sample_bank_file) {
            sample_bank_file_offset = 0;
            if (fseek(sample_bank_file, 0, SEEK_END) == 0) {
                long size = ftell(sample_bank_file);
                if (size > 0)
                    sample_bank_file_span = (u32)size;
            }
            if (sample_bank_file_span >= BANK_DATA_OFFSET
                    && read_and_validate_bank_header()) {
                sample_bank_available = true;
                bank_nitro_status = 4;
                return true;
            }
            bank_nitro_status = 3;
            fclose(sample_bank_file);
            sample_bank_file = NULL;
        }
        nitroFSExit();
    } else {
        bank_nitro_status = 1;
        bank_debug_errno = errno;
    }

    // Some old flashcart kernels patch DLDI but don't provide argv[0], and
    // don't emulate official Slot-1 reads for homebrew. Find this NDS on the
    // FAT volume by its in-memory header and read its NitroFS file directly.
    if (!fatInitDefault()) {
        bank_fat_status = 1;
        bank_debug_errno = errno;
        return false;
    }
    bank_fat_status = 2;
    if (find_running_rom("fat:/", 3)) {
        sample_bank_available = true;
        bank_fat_status = 3;
        return true;
    }

    return false;
}

static bool read_bank_sample(int index, s16 **data, int *count)
{
    if (!sample_bank_available || !sample_bank_file
            || index < 0 || index >= bank_sample_count())
        return false;

    int entry = bank_entry_offset(index);
    u32 offset = bank_u32(entry + BANK_NAME_SIZE);
    u32 bytes = bank_u32(entry + BANK_NAME_SIZE + 4);
    u32 capacity = bank_u32(12);
    if (bytes < sizeof(s16) || (bytes & 1) != 0
            || offset < BANK_DATA_OFFSET || offset > capacity
            || bytes > capacity - offset)
        return false;

    s16 *buffer = malloc(bytes);
    if (!buffer)
        return false;
    if (fseek(sample_bank_file, sample_bank_file_offset + (long)offset,
              SEEK_SET) != 0
            || fread(buffer, 1, bytes, sample_bank_file) != bytes) {
        free(buffer);
        return false;
    }

    *data = buffer;
    *count = (int)(bytes / sizeof(s16));
    return true;
}

static u16 color(int red, int green, int blue)
{
    return RGB15(red, green, blue) | BIT(15);
}

static void put_pixel(u16 *framebuffer, int x, int y, u16 value)
{
    if ((unsigned int)x < SCREEN_WIDTH && (unsigned int)y < SCREEN_HEIGHT)
        framebuffer[y * SCREEN_WIDTH + x] = value;
}

static void draw_line(u16 *framebuffer, int x0, int y0, int x1, int y1, u16 value)
{
    int dx = abs(x1 - x0);
    int sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0);
    int sy = y0 < y1 ? 1 : -1;
    int error = dx + dy;

    while (1) {
        put_pixel(framebuffer, x0, y0, value);
        if (x0 == x1 && y0 == y1)
            break;
        int twice_error = 2 * error;
        if (twice_error >= dy) {
            error += dy;
            x0 += sx;
        }
        if (twice_error <= dx) {
            error += dx;
            y0 += sy;
        }
    }
}

static void draw_dashed_boundary(u16 *framebuffer, int x, int inside_step,
                                 u16 value)
{
    for (int y = 0; y < SCREEN_HEIGHT; y++) {
        if ((y & 7) >= 4)
            continue;
        put_pixel(framebuffer, x, y, value);
        put_pixel(framebuffer, x + inside_step, y, value);
    }
}

static void draw_waveform(u16 *framebuffer)
{
    const s16 *samples = sample_data();
    int count = sample_count();
    u16 background = color(0, 0, 0);
    u16 white = color(31, 31, 31);

    for (int i = 0; i < SCREEN_WIDTH * SCREEN_HEIGHT; i++)
        framebuffer[i] = background;

    for (int x = 0; x < SCREEN_WIDTH; x++) {
        int first = (x * count) / SCREEN_WIDTH;
        int last = ((x + 1) * count) / SCREEN_WIDTH;
        s16 minimum = 32767;
        s16 maximum = -32768;

        for (int i = first; i < last; i++) {
            if (samples[i] < minimum)
                minimum = samples[i];
            if (samples[i] > maximum)
                maximum = samples[i];
        }

        int y_top = 95 - ((int)maximum * 86 / 32768);
        int y_bottom = 95 - ((int)minimum * 86 / 32768);
        waveform_top[x] = y_top;
        waveform_bottom[x] = y_bottom;
        draw_line(framebuffer, x, y_top, x, y_bottom, white);
    }

    int range_value = parameters[PARAM_RANGE].value;
    int range_amount = abs(range_value);
    int range_left = playhead_x - range_amount;
    int range_right = playhead_x + range_amount;
    if (range_left < 0)
        range_left = 0;
    if (range_right >= SCREEN_WIDTH)
        range_right = SCREEN_WIDTH - 1;
    if (range_amount > 0) {
        if (range_value >= 0)
            draw_dashed_boundary(framebuffer, range_left, 1, white);
        draw_dashed_boundary(framebuffer, range_right, -1, white);
    }
    draw_line(framebuffer, playhead_x, 0, playhead_x,
              SCREEN_HEIGHT - 1, white);
}

static void rebuild_waveform(void)
{
    draw_waveform(waveform_base);
    waveform_dirty = true;
}

static void render_waveform(void)
{
    bool inverted_columns[SCREEN_WIDTH] = { false };

    for (int i = 0; i < SCREEN_WIDTH * SCREEN_HEIGHT; i++)
        waveform_framebuffer[i] = waveform_base[i];

    for (int i = 0; i < GRAIN_MARKERS; i++) {
        if (marker_ttl[i] <= 0)
            continue;

        int x = marker_x[i];
        int first = x - 1;
        if (first < 0)
            first = 0;
        if (first > SCREEN_WIDTH - 4)
            first = SCREEN_WIDTH - 4;
        for (int column = first; column < first + 4; column++)
            inverted_columns[column] = true;
    }

    for (int x = 0; x < SCREEN_WIDTH; x++) {
        if (!inverted_columns[x])
            continue;

        int first_y = waveform_top[x];
        int last_y = waveform_bottom[x];
        if (first_y < WAVEFORM_ZERO_Y - MARKER_HALF_HEIGHT)
            first_y = WAVEFORM_ZERO_Y - MARKER_HALF_HEIGHT;
        if (last_y > WAVEFORM_ZERO_Y + MARKER_HALF_HEIGHT)
            last_y = WAVEFORM_ZERO_Y + MARKER_HALF_HEIGHT;

        for (int y = first_y; y <= last_y; y++) {
            int offset = y * SCREEN_WIDTH + x;
            waveform_framebuffer[offset] =
                (waveform_framebuffer[offset] ^ 0x7FFF) | BIT(15);
        }
    }
    if (kiosk_mode_active)
        draw_text(waveform_framebuffer, 0, 0, "KIOSK MODE", true);
    waveform_dirty = false;
}

static void add_grain_marker(int x)
{
    marker_x[next_marker] = x;
    marker_ttl[next_marker] = MARKER_LIFETIME;
    next_marker = (next_marker + 1) % GRAIN_MARKERS;
    waveform_dirty = true;
}

static void queue_grain_marker(int x)
{
    u8 write = marker_queue_write;
    u8 next = (write + 1) % MARKER_QUEUE_SIZE;
    if (next == marker_queue_read)
        return;
    marker_queue[write] = x;
    marker_queue_write = next;
}

static bool drain_grain_markers(void)
{
    bool received = false;
    while (marker_queue_read != marker_queue_write) {
        u8 read = marker_queue_read;
        add_grain_marker(marker_queue[read]);
        marker_queue_read = (read + 1) % MARKER_QUEUE_SIZE;
        received = true;
    }
    return received;
}

static void animate_grain_markers(void)
{
    bool had_marker = false;
    for (int i = 0; i < GRAIN_MARKERS; i++) {
        if (marker_ttl[i] > 0) {
            had_marker = true;
            marker_ttl[i]--;
        }
    }

    if (had_marker || waveform_dirty)
        render_waveform();
}

static const u8 *font_glyph(char character)
{
    if (character >= '0' && character <= '9')
        return digit_font[character - '0'];
    if (character >= 'A' && character <= 'Z')
        return alphabet_font[character - 'A'];
    if (character >= 'a' && character <= 'z')
        return alphabet_font[character - 'a'];
    if (character == '+')
        return digit_font[10];
    if (character == '-')
        return digit_font[11];
    if (character == '%')
        return percent_glyph;
    if (character == '.')
        return dot_glyph;
    return NULL;
}

static void fill_cell(u16 *framebuffer, int column, int row, u16 value)
{
    int start_x = column * 8;
    int start_y = row * 8;
    for (int y = 0; y < 8; y++) {
        for (int x = 0; x < 8; x++)
            framebuffer[(start_y + y) * SCREEN_WIDTH + start_x + x] = value;
    }
}

static void draw_character(u16 *framebuffer, int column, int row,
                           char character, u16 foreground)
{
    const u8 *glyph = font_glyph(character);
    if (glyph == NULL)
        return;

    int start_x = column * 8 + 1;
    int start_y = row * 8;
    for (int y = 0; y < 7; y++) {
        for (int x = 0; x < 5; x++) {
            if (glyph[y] & (1 << (4 - x)))
                framebuffer[(start_y + y) * SCREEN_WIDTH + start_x + x] = foreground;
        }
    }
}

static void draw_text(u16 *framebuffer, int column, int row,
                      const char *text, bool inverted)
{
    u16 paper = color(31, 31, 31);
    u16 ink = color(0, 0, 0);

    for (int i = 0; text[i] != '\0'; i++) {
        if (inverted)
            fill_cell(framebuffer, column + i, row, ink);
        draw_character(framebuffer, column + i, row, text[i],
                       inverted ? paper : ink);
    }
}

static void draw_meter_bar(u16 *framebuffer, int row, int x, int width,
                           int percent)
{
    const int y = row * 8 + 1;
    const int height = 6;
    u16 paper = color(31, 31, 31);
    u16 ink = color(0, 0, 0);

    if (percent < 0)
        percent = 0;
    if (percent > 100)
        percent = 100;

    for (int offset_y = 0; offset_y < height; offset_y++) {
        for (int offset_x = 0; offset_x < width; offset_x++) {
            bool border = offset_y == 0 || offset_y == height - 1
                       || offset_x == 0 || offset_x == width - 1;
            bool filled = offset_x > 0
                       && offset_x <= (width - 2) * percent / 100;
            framebuffer[(y + offset_y) * SCREEN_WIDTH + x + offset_x] =
                border || filled ? ink : paper;
        }
    }
}

static void draw_output_meter(void)
{
    u16 paper = color(31, 31, 31);

    for (int row = 21; row <= 23; row++) {
        for (int column = 0; column < 32; column++)
            fill_cell(settings_framebuffer, column, row, paper);
    }

    char text[16];
    snprintf(text, sizeof(text), "PEAK %dDBFS", output_meter_peak_db);
    draw_text(settings_framebuffer, 32 - (int)strlen(text), 21, text, false);

    draw_text(settings_framebuffer, 0, 22, "L", false);
    draw_text(settings_framebuffer, 0, 23, "R", false);
    draw_meter_bar(settings_framebuffer, 22, 10, 244,
                   output_meter_percent[0]);
    draw_meter_bar(settings_framebuffer, 23, 10, 244,
                   output_meter_percent[1]);
}

static void draw_microphone_status(void)
{
    u16 paper = color(31, 31, 31);
    char text[32];

    for (int column = 8; column < 12; column++)
        fill_cell(settings_framebuffer, column, 0, paper);
    for (int column = 0; column < 18; column++)
        fill_cell(settings_framebuffer, column, 18, paper);

    if (microphone_recording)
        snprintf(text, sizeof(text), "REC");
    else if (microphone_sample_active)
        snprintf(text, sizeof(text), "MIC");
    else
        snprintf(text, sizeof(text), "S%02d", selected_sample + 1);
    draw_text(settings_framebuffer, 8, 0, text, false);

    if (microphone_recording) {
        int hundredths = microphone_capture_samples * 100 / SAMPLE_RATE;
        snprintf(text, sizeof(text), "RECORD %d.%02d S", hundredths / 100,
                 hundredths % 100);
        draw_text(settings_framebuffer, 0, 18, text, true);
    } else if (microphone_sample_active) {
        static const char *mode_names[MICROPHONE_PCM_MODE_COUNT] = {
            "NATIVE", "SIGN", "SWAP", "BOTH"
        };
        snprintf(text, sizeof(text), "PCM %s",
                 mode_names[microphone_pcm_mode]);
        draw_text(settings_framebuffer, 0, 18, text, false);
    }
}

static void format_parameter_value(int index, char *text, size_t size,
                                   int field_width)
{
    bool padded = field_width > 0;
    if (index == PARAM_RANGE) {
        char range[16];
        if (parameters[index].value > 0)
            snprintf(range, sizeof(range), "+-%d", parameters[index].value);
        else
            snprintf(range, sizeof(range), "%d", parameters[index].value);
        if (padded)
            snprintf(text, size, "%*s", field_width, range);
        else
            snprintf(text, size, "%s", range);
    } else if (index == PARAM_CLOCK) {
        const char *clock = parameters[index].value ? "SYNC" : "FREE";
        if (padded)
            snprintf(text, size, "%*s", field_width, clock);
        else
            snprintf(text, size, "%s", clock);
    } else if (index == PARAM_REVERB_FREEZE) {
        const char *freeze = parameters[index].value ? "ON" : "OFF";
        if (padded)
            snprintf(text, size, "%*s", field_width, freeze);
        else
            snprintf(text, size, "%s", freeze);
    } else if ((index == PARAM_HIGHPASS && parameters[index].value == 0)
            || (index == PARAM_LOWPASS && parameters[index].value >= 8000)) {
        if (padded)
            snprintf(text, size, "%*s", field_width, "OFF");
        else
            snprintf(text, size, "OFF");
    } else if (index == PARAM_DIVISION) {
        char division[8];
        snprintf(division, sizeof(division), "1/%d",
                 divisions[parameters[index].value]);
        if (padded)
            snprintf(text, size, "%*s", field_width, division);
        else
            snprintf(text, size, "%s", division);
    } else if (index == PARAM_PITCH || index == PARAM_FINE_TUNE) {
        if (padded)
            snprintf(text, size, "%+*d", field_width, parameters[index].value);
        else
            snprintf(text, size, "%+d", parameters[index].value);
    } else if (index == PARAM_GAIN) {
        if (padded)
            snprintf(text, size, "%+*dDB", field_width - 2,
                     parameters[index].value);
        else
            snprintf(text, size, "%+dDB", parameters[index].value);
    } else if (index == PARAM_PAN) {
        if (padded)
            snprintf(text, size, "%+*d%%", field_width - 1,
                     parameters[index].value);
        else
            snprintf(text, size, "%+d%%", parameters[index].value);
    } else if (index == PARAM_REVERB_FEEDBACK) {
        int tenths = parameters[index].value;
        if ((tenths % 10) == 0) {
            if (padded)
                snprintf(text, size, "%*d%%", field_width - 1, tenths / 10);
            else
                snprintf(text, size, "%d%%", tenths / 10);
        } else {
            if (padded)
                snprintf(text, size, "%*d.%d%%", field_width - 3,
                         tenths / 10, tenths % 10);
            else
                snprintf(text, size, "%d.%d%%", tenths / 10, tenths % 10);
        }
    } else if (index == PARAM_ATTACK
            || index == PARAM_RELEASE
            || index == PARAM_VOLUME
            || index == PARAM_PAN_DIVERGENCE
            || index == PARAM_REVERB
            || index == PARAM_REVERB_SIZE
            || index == PARAM_REVERB_DAMP) {
        if (padded)
            snprintf(text, size, "%*d%%", field_width - 1,
                     parameters[index].value);
        else
            snprintf(text, size, "%d%%", parameters[index].value);
    } else {
        if (padded)
            snprintf(text, size, "%*d", field_width,
                     parameters[index].value);
        else
            snprintf(text, size, "%d", parameters[index].value);
    }
}

static bool parameter_is_visible(int index)
{
    bool synchronized = parameters[PARAM_CLOCK].value != 0;

    if (index == PARAM_BPM || index == PARAM_DIVISION)
        return synchronized;
    if (index == PARAM_INTERVAL)
        return !synchronized;
    return true;
}

static void draw_settings(void)
{
    char text[32];
    char selected_text[8];
    int selected_x;
    u16 paper = color(31, 31, 31);
    u16 ink = color(0, 0, 0);

    for (int i = 0; i < SCREEN_WIDTH * SCREEN_HEIGHT; i++)
        settings_framebuffer[i] = paper;

    draw_text(settings_framebuffer, 0, 0, "GRAIN", false);
    draw_text(settings_framebuffer, 18, 0, "VOICE FX", false);
    draw_line(settings_framebuffer, 0, 7, 39, 7, ink);
    draw_line(settings_framebuffer, 144, 7, 207, 7, ink);
    snprintf(text, sizeof(text), "G%02X", grain_count & 0xFF);
    draw_text(settings_framebuffer, 27, 0, text, false);

    for (unsigned int i = 0; i < sizeof(parameters) / sizeof(parameters[0]); i++) {
        if (!parameter_is_visible(i))
            continue;

        Parameter *parameter = &parameters[i];
        int row = parameter_rows[i];
        int column = parameter_columns[i];
        int value_column = parameter_value_columns[i];
        int field_width = 5;

        draw_text(settings_framebuffer, column, row, parameter->name, false);
        format_parameter_value(i, text, sizeof(text), field_width);
        draw_text(settings_framebuffer, value_column, row, text, false);
        if (column == 0)
            draw_text(settings_framebuffer, 14, row, parameter->unit, false);
    }

    if (!parameter_is_visible(selected_parameter))
        selected_parameter = PARAM_CLOCK;

    format_parameter_value(selected_parameter, selected_text,
                           sizeof(selected_text), 0);
    int selected_width = 5;
    selected_x = parameter_value_columns[selected_parameter] + selected_width
               - (int)strlen(selected_text);
    draw_text(settings_framebuffer, selected_x,
              parameter_rows[selected_parameter], selected_text, true);

    draw_text(settings_framebuffer, 0, 14, "POSITION", false);
    snprintf(text, sizeof(text), "%02X", playhead_x);
    draw_text(settings_framebuffer, 10, 14, text, false);
    if (network_state.status == NETWORK_READY) {
        snprintf(text, sizeof(text), "OSC %d RX %04X", NETWORK_OSC_PORT,
                 (unsigned int)network_state.packets_received & 0xFFFF);
        draw_text(settings_framebuffer, 0, 16, text, false);
        snprintf(text, sizeof(text), "IP %s", network_state.ip_address);
        draw_text(settings_framebuffer, 0, 17, text, false);
    } else if (network_state.status == NETWORK_CONNECTING) {
        draw_text(settings_framebuffer, 0, 16, "NET CONNECTING", false);
    } else if (network_state.status == NETWORK_NO_ACCESS_POINT) {
        draw_text(settings_framebuffer, 0, 16, "NET NO AP", false);
        draw_text(settings_framebuffer, 0, 17, "START RETRY", false);
    } else if (network_state.status == NETWORK_SOCKET_ERROR) {
        draw_text(settings_framebuffer, 0, 16, "NET SOCKET ERROR", false);
        draw_text(settings_framebuffer, 0, 17, "START RETRY", false);
    } else {
        draw_text(settings_framebuffer, 0, 16, "NET OFF", false);
        draw_text(settings_framebuffer, 0, 17, "START RETRY", false);
    }
    draw_output_meter();

    draw_microphone_status();
}

static void draw_sample_menu(void)
{
    char text[32];
    u16 paper = color(31, 31, 31);
    for (int i = 0; i < SCREEN_WIDTH * SCREEN_HEIGHT; i++)
        settings_framebuffer[i] = paper;

    draw_text(settings_framebuffer, 0, 0, "SAMPLES", false);
    snprintf(text, sizeof(text), "%02d", bank_sample_count());
    draw_text(settings_framebuffer, 29, 0, text, false);

    int first = menu_cursor > 17 ? menu_cursor - 17 : 0;
    for (int row = 0; row < 18 && first + row < bank_sample_count(); row++) {
        int index = first + row;
        snprintf(text, sizeof(text), "%02d %.25s", index + 1,
                 bank_sample_name(index));
        draw_text(settings_framebuffer, 1, row + 2, text,
                  index == menu_cursor);
    }

    if (!sample_bank_available) {
        snprintf(text, sizeof(text), "NITRO %d FAT %d ERR %d",
                 bank_nitro_status, bank_fat_status, bank_debug_errno);
        draw_text(settings_framebuffer, 1, 14, text, false);
        snprintf(text, sizeof(text), "ARGV %s DLDI %s M%d",
                 bank_argv_available ? "YES" : "NO",
                 bank_dldi_valid ? "YES" : "NO", (int)dldiGetMode());
        draw_text(settings_framebuffer, 1, 15, text, false);
        snprintf(text, sizeof(text), "SCAN D%d F%d H%d R%d",
                 bank_scan_directories, bank_scan_files,
                 bank_header_matches, bank_rom_error);
        draw_text(settings_framebuffer, 1, 16, text, false);
        draw_text(settings_framebuffer, 1, 17, "DLDI DRIVER", false);
        draw_text(settings_framebuffer, 1, 18, bank_dldi_name, false);
    }

    if (microphone_sample_active)
        snprintf(text, sizeof(text), "CURRENT MIC");
    else
        snprintf(text, sizeof(text), "CURRENT %02d", selected_sample + 1);
    draw_text(settings_framebuffer, 1, 21, text, false);
    draw_text(settings_framebuffer, 1, 22, "B LOAD  SELECT BACK", false);
}

static void draw_current_page(void)
{
    if (sample_menu_open)
        draw_sample_menu();
    else
        draw_settings();
}

static s16 clamp_audio(s32 value)
{
    if (value < -32768)
        return -32768;
    if (value > 32767)
        return 32767;
    return (s16)value;
}

static void configure_reverb(void)
{
    /*
     * A compact Freeverb-style topology: eight irregular parallel combs per
     * channel, followed by four serial all-pass diffusers. The deliberately
     * non-arithmetic lengths avoid the clustered modes of the old four-line
     * FDN. Small unequal right-channel offsets create stereo width without
     * polarity cancellation when the output is heard in mono.
     */
    static const int comb_base[FREEVERB_COMBS] = {
        719, 929, 1217, 1559, 1999, 2503, 3067, 3631
    };
    static const int comb_right_offset[FREEVERB_COMBS] = {
        23, 31, 37, 43, 47, 53, 59, 61
    };
    static const int allpass_base[FREEVERB_ALLPASSES] = {
        127, 281, 479, 733
    };
    static const int allpass_right_offset[FREEVERB_ALLPASSES] = {
        17, 23, 29, 31
    };
    int scale = 40 + parameters[PARAM_REVERB_SIZE].value * 60 / 100;

    for (int channel = 0; channel < FREEVERB_CHANNELS; channel++) {
        for (int comb = 0; comb < FREEVERB_COMBS; comb++) {
            int length = comb_base[comb] * scale / 100;
            if (channel)
                length += comb_right_offset[comb];
            if (length < 64)
                length = 64;
            if (length > FREEVERB_COMB_MAX_DELAY)
                length = FREEVERB_COMB_MAX_DELAY;
            reverb_comb_length[channel][comb] = length;
        }

        for (int allpass = 0; allpass < FREEVERB_ALLPASSES; allpass++) {
            int length = allpass_base[allpass] * scale / 100;
            if (channel)
                length += allpass_right_offset[allpass];
            if (length < 32)
                length = 32;
            if (length > FREEVERB_ALLPASS_MAX_DELAY)
                length = FREEVERB_ALLPASS_MAX_DELAY;
            reverb_allpass_length[channel][allpass] = length;
        }
    }

    bool freeze = parameters[PARAM_REVERB_FREEZE].value != 0;
    reverb_feedback_q15 = freeze ? 32768
        : parameters[PARAM_REVERB_FEEDBACK].value * 32767 / 1000;
    reverb_damp_q15 = 32767 - parameters[PARAM_REVERB_DAMP].value * 260;
    reverb_wet = parameters[PARAM_REVERB].value;
    reverb_freeze = freeze;
}

static bool update_output_meter(void)
{
    output_meter_update_frames++;
    if (output_meter_update_frames < METER_UPDATE_FRAMES)
        return false;
    output_meter_update_frames = 0;

    int block_peak[2];
    int old_ime = enterCriticalSection();
    for (int channel = 0; channel < 2; channel++) {
        block_peak[channel] = output_meter_block_peak[channel];
        output_meter_block_peak[channel] = 0;
    }
    leaveCriticalSection(old_ime);

    bool changed = false;
    for (int channel = 0; channel < 2; channel++) {
        if (block_peak[channel] >= output_meter_level[channel])
            output_meter_level[channel] = block_peak[channel];
        else
            output_meter_level[channel] =
                output_meter_level[channel] * 7 / 8;

        int percent = audio_meter_percent(output_meter_level[channel]);
        if (percent != output_meter_percent[channel]) {
            output_meter_percent[channel] = percent;
            changed = true;
        }
    }

    int instant_peak = block_peak[0] > block_peak[1]
        ? block_peak[0] : block_peak[1];
    if (instant_peak > 0 && instant_peak >= output_meter_peak) {
        output_meter_peak = instant_peak;
        output_meter_peak_hold_ticks = METER_PEAK_HOLD_TICKS;
    } else if (output_meter_peak_hold_ticks > 0) {
        output_meter_peak_hold_ticks--;
    } else if (output_meter_peak > 0) {
        output_meter_peak -= (output_meter_peak + 31) / 32;
    }

    int peak_db = audio_peak_dbfs(output_meter_peak);
    if (peak_db != output_meter_peak_db) {
        output_meter_peak_db = peak_db;
        changed = true;
    }
    return changed;
}

static void configure_output_filter(void)
{
    int highpass_hz = parameters[PARAM_HIGHPASS].value;
    int lowpass_hz = parameters[PARAM_LOWPASS].value;

    output_highpass_enabled = highpass_hz > 0;
    output_lowpass_enabled = lowpass_hz < 8000;
    output_highpass_alpha_q15 = output_filter_highpass_alpha_q15(
        highpass_hz > 0 ? highpass_hz : 1, SAMPLE_RATE);
    output_lowpass_alpha_q15 = output_filter_lowpass_alpha_q15(
        lowpass_hz, SAMPLE_RATE);
}

static u32 next_random(void)
{
    random_state ^= random_state << 13;
    random_state ^= random_state >> 17;
    random_state ^= random_state << 5;
    return random_state;
}

static int random_signed(int amplitude)
{
    if (amplitude <= 0)
        return 0;
    return (int)(next_random() % (u32)(amplitude * 2 + 1)) - amplitude;
}

static void launch_audio_grain(int x, int pitch_cents)
{
    int total_samples = sample_count();
    if (total_samples <= 0)
        return;

    int length = parameters[PARAM_LENGTH].value * SAMPLE_RATE / 1000;
    if (length > MAX_GRAIN_SAMPLES)
        length = MAX_GRAIN_SAMPLES;
    if (length > total_samples)
        length = total_samples;

    int start = x * (total_samples - 1) / (SCREEN_WIDTH - 1);
    if (start + length > total_samples)
        start = total_samples - length;
    start &= ~1;

    int volume = parameters[PARAM_VOLUME].value;
    int clip_gain_q12 = audio_db_gain_q12(parameters[PARAM_GAIN].value);
    int pan = parameters[PARAM_PAN].value
            + random_signed(parameters[PARAM_PAN_DIVERGENCE].value);
    if (pan < -100)
        pan = -100;
    if (pan > 100)
        pan = 100;
    int left_pan_gain = audio_pan_left_percent(pan);
    int right_pan_gain = audio_pan_right_percent(pan);

    int voice_index = next_voice;
    next_voice = (next_voice + 1) % GRAIN_VOICES;
    GrainVoice *voice = &grain_voices[voice_index];
    voice->active = false;
    voice->source = sample_data() + start;
    voice->position_q16 = 0;
    voice->step_q16 = audio_pitch_step_q16(pitch_cents);
    voice->length = length;
    voice->attack_samples = length * parameters[PARAM_ATTACK].value / 100;
    voice->release_samples = length * parameters[PARAM_RELEASE].value / 100;
    voice->attack_gain_step_q8 = voice->attack_samples > 0
        ? (32767 << 8) / voice->attack_samples : 0;
    voice->release_gain_step_q8 = voice->release_samples > 0
        ? (32767 << 8) / voice->release_samples : 0;
    int left_output_q8 = volume * left_pan_gain * 256 / 10000;
    int right_output_q8 = volume * right_pan_gain * 256 / 10000;
    voice->left_gain_q8 = left_output_q8 * clip_gain_q12 / 4096;
    voice->right_gain_q8 = right_output_q8 * clip_gain_q12 / 4096;
    voice->active = true;

    queue_grain_marker(x);
    grain_count++;
}

static void update_audio_scheduler(void)
{
    u32 request_serial = burst_request_serial;
    if (request_serial != audio_burst_serial) {
        audio_burst_serial = request_serial;
        audio_burst_center = burst_request_center;
        audio_burst_remaining = burst_request_count;
        audio_samples_until_grain = 0;
        random_state ^= ((u32)audio_burst_center << 16)
                      ^ request_serial ^ (u32)grain_count;
    }

    if (touch_gate_active)
        audio_burst_center = touch_gate_center;

    if (audio_burst_remaining <= 0)
        return;

    if (audio_samples_until_grain > 0) {
        audio_samples_until_grain--;
        if (audio_samples_until_grain > 0)
            return;
    }

    int range = parameters[PARAM_RANGE].value;
    int x = audio_burst_center + grain_range_offset(range, next_random());
    if (x < 0)
        x = 0;
    if (x >= SCREEN_WIDTH)
        x = SCREEN_WIDTH - 1;

    int pitch_cents =
        (parameters[PARAM_PITCH].value
         + random_signed(parameters[PARAM_PITCH_DEVIATION].value)) * 100
        + parameters[PARAM_FINE_TUNE].value
        + random_signed(parameters[PARAM_FINE_DEVIATION].value);
    launch_audio_grain(x, pitch_cents);
    audio_burst_remaining--;

    if (audio_burst_remaining <= 0 && touch_gate_active)
        audio_burst_remaining = parameters[PARAM_GRAINS].value;

    if (audio_burst_remaining > 0) {
        int denominator = divisions[parameters[PARAM_DIVISION].value];
        int base = grain_interval_samples(
            SAMPLE_RATE, parameters[PARAM_CLOCK].value,
            parameters[PARAM_BPM].value, denominator,
            parameters[PARAM_INTERVAL].value);
        int jitter = base * parameters[PARAM_JITTER].value / 100;
        int delay = base + random_signed(jitter);
        audio_samples_until_grain = delay < 1 ? 1 : delay;
    }
}

static mm_word audio_stream_callback(mm_word length, mm_addr destination,
                                     mm_stream_formats format)
{
    (void)format;
    s16 *output = (s16 *)destination;
    int comb_length[FREEVERB_CHANNELS][FREEVERB_COMBS];
    int allpass_length[FREEVERB_CHANNELS][FREEVERB_ALLPASSES];
    int feedback_q15 = reverb_feedback_q15;
    int damp_q15 = reverb_damp_q15;
    int wet_level = reverb_wet;
    bool freeze = reverb_freeze;
    int highpass_enabled = output_highpass_enabled;
    int highpass_alpha_q15 = output_highpass_alpha_q15;
    int lowpass_enabled = output_lowpass_enabled;
    int lowpass_alpha_q15 = output_lowpass_alpha_q15;

    for (int channel = 0; channel < FREEVERB_CHANNELS; channel++) {
        for (int comb = 0; comb < FREEVERB_COMBS; comb++)
            comb_length[channel][comb] =
                reverb_comb_length[channel][comb];
        for (int allpass = 0; allpass < FREEVERB_ALLPASSES; allpass++)
            allpass_length[channel][allpass] =
                reverb_allpass_length[channel][allpass];
    }

    for (mm_word frame = 0; frame < length; frame++) {
        update_audio_scheduler();
        s32 dry_left = 0;
        s32 dry_right = 0;

        for (int voice_index = 0; voice_index < GRAIN_VOICES; voice_index++) {
            GrainVoice *voice = &grain_voices[voice_index];
            if (!voice->active)
                continue;

            int sample_index = (int)(voice->position_q16 >> 16);
            if (sample_index >= voice->length) {
                voice->active = false;
                continue;
            }

            s32 gain = 32767;
            if (voice->attack_samples > 0
                    && sample_index < voice->attack_samples)
                gain = (sample_index * voice->attack_gain_step_q8) >> 8;
            int from_end = voice->length - 1 - sample_index;
            if (voice->release_samples > 0
                    && from_end < voice->release_samples) {
                int release_gain = (from_end * voice->release_gain_step_q8) >> 8;
                if (release_gain < gain)
                    gain = release_gain;
            }

            s32 value = ((s32)voice->source[sample_index] * gain) >> 15;
            dry_left += (value * voice->left_gain_q8) >> 8;
            dry_right += (value * voice->right_gain_q8) >> 8;
            voice->position_q16 += voice->step_q16;
        }

        int wet_left;
        int wet_right;
        freeverb_lite_process(
            &reverb_state, clamp_audio(dry_left), clamp_audio(dry_right),
            comb_length, allpass_length, feedback_q15, damp_q15, freeze,
            &wet_left, &wet_right);
        int mixed_left = audio_wet_dry_mix(dry_left, wet_left, wet_level);
        int mixed_right = audio_wet_dry_mix(dry_right, wet_right, wet_level);
        int output_left = clamp_audio(output_filter_process(
            &output_filter_state[0], mixed_left,
            highpass_enabled, highpass_alpha_q15,
            lowpass_enabled, lowpass_alpha_q15));
        int output_right = clamp_audio(output_filter_process(
            &output_filter_state[1], mixed_right,
            highpass_enabled, highpass_alpha_q15,
            lowpass_enabled, lowpass_alpha_q15));
        output[frame * 2] = output_left;
        output[frame * 2 + 1] = output_right;

        int peak_left = output_left < 0 ? -output_left : output_left;
        int peak_right = output_right < 0 ? -output_right : output_right;
        if (peak_left > 32767)
            peak_left = 32767;
        if (peak_right > 32767)
            peak_right = 32767;
        if (peak_left > output_meter_block_peak[0])
            output_meter_block_peak[0] = peak_left;
        if (peak_right > output_meter_block_peak[1])
            output_meter_block_peak[1] = peak_right;
    }

    return length;
}

static bool initialize_audio(void)
{
    soundEnable();
    if (!mmInitNoSoundbank())
        return false;

    mm_stream stream = {
        .sampling_rate = SAMPLE_RATE,
        .buffer_length = STREAM_BUFFER_SAMPLES,
        .callback = audio_stream_callback,
        .format = MM_STREAM_16BIT_STEREO,
        .timer = MM_TIMER0,
        .manual = false,
    };
    configure_reverb();
    configure_output_filter();
    mmStreamOpen(&stream);
    return true;
}

static void start_burst(int x)
{
    burst_request_center = x;
    burst_request_count = parameters[PARAM_GRAINS].value;
    burst_request_serial++;
}

static void start_burst_with_count(int x, int count)
{
    burst_request_center = x;
    burst_request_count = count;
    burst_request_serial++;
}

static void cancel_burst(void)
{
    touch_gate_active = false;
    burst_request_count = 0;
    burst_request_serial++;
}

static void reset_parameters(void)
{
    parameters[PARAM_RANGE].value = 24;
    parameters[PARAM_PITCH].value = 0;
    parameters[PARAM_PITCH_DEVIATION].value = 0;
    parameters[PARAM_FINE_TUNE].value = 0;
    parameters[PARAM_FINE_DEVIATION].value = 0;
    parameters[PARAM_CLOCK].value = 1;
    parameters[PARAM_BPM].value = 98;
    parameters[PARAM_DIVISION].value = 0;
    parameters[PARAM_INTERVAL].value = 120;
    parameters[PARAM_JITTER].value = 20;
    parameters[PARAM_GRAINS].value = 8;
    parameters[PARAM_LENGTH].value = 420;
    parameters[PARAM_ATTACK].value = 50;
    parameters[PARAM_RELEASE].value = 50;
    parameters[PARAM_GAIN].value = 0;
    parameters[PARAM_VOLUME].value = 400;
    parameters[PARAM_PAN].value = 0;
    parameters[PARAM_PAN_DIVERGENCE].value = 50;
    parameters[PARAM_REVERB].value = 100;
    parameters[PARAM_REVERB_FEEDBACK].value = 999;
    parameters[PARAM_REVERB_SIZE].value = 100;
    parameters[PARAM_REVERB_DAMP].value = 5;
    parameters[PARAM_REVERB_FREEZE].value = 0;
    parameters[PARAM_HIGHPASS].value = 0;
    parameters[PARAM_LOWPASS].value = 8000;
    playhead_x = 0x80;
    touch_gate_center = 0x80;
    configure_reverb();
    configure_output_filter();
}

static bool load_sample(int index)
{
    s16 *new_sample;
    int new_sample_count;
    if (!read_bank_sample(index, &new_sample, &new_sample_count))
        return false;

    int old_ime = enterCriticalSection();
    for (int i = 0; i < GRAIN_VOICES; i++)
        grain_voices[i].active = false;
    cancel_burst();
    s16 *old_sample = loaded_sample;
    loaded_sample = new_sample;
    loaded_sample_count = new_sample_count;
    microphone_sample_active = false;
    selected_sample = index;
    leaveCriticalSection(old_ime);

    if (old_sample != silent_sample)
        free(old_sample);
    for (int i = 0; i < GRAIN_MARKERS; i++)
        marker_ttl[i] = 0;

    playhead_x = 128;
    rebuild_waveform();
    render_waveform();
    return true;
}

static int next_kiosk_interval_frames(void)
{
    return KIOSK_MIN_INTERVAL_FRAMES
         + (int)(next_random() % KIOSK_INTERVAL_SPAN_FRAMES);
}

static int next_kiosk_position(void)
{
    return SCREEN_WIDTH / 4
         + (int)(next_random() % (u32)(SCREEN_WIDTH / 2));
}

static int next_kiosk_sample(void)
{
    int count = bank_sample_count();
    if (count <= 1)
        return 0;

    int next = (int)(next_random() % (u32)(count - 1));
    if (next >= selected_sample)
        next++;
    return next;
}

static void disable_kiosk_mode(void)
{
    if (!kiosk_mode_active)
        return;

    kiosk_mode_active = false;
    kiosk_frames_until_change = 0;
    kiosk_refreeze_countdown = 0;
    render_waveform();
}

static bool update_kiosk_mode(void)
{
    if (!kiosk_mode_active)
        return false;

    bool settings_changed = false;
    if (kiosk_refreeze_countdown > 0) {
        kiosk_refreeze_countdown--;
        if (kiosk_refreeze_countdown == 0) {
            parameters[PARAM_REVERB_FREEZE].value = 1;
            configure_reverb();
            settings_changed = true;
        }
    }

    if (kiosk_frames_until_change > 0)
        kiosk_frames_until_change--;
    if (kiosk_frames_until_change == 0) {
        load_sample(next_kiosk_sample());
        playhead_x = next_kiosk_position();
        touch_gate_center = playhead_x;
        rebuild_waveform();
        render_waveform();
        parameters[PARAM_PITCH].value =
            kiosk_pitches[next_random()
                % (sizeof(kiosk_pitches) / sizeof(kiosk_pitches[0]))];
        parameters[PARAM_REVERB_FREEZE].value = 0;
        configure_reverb();
        start_burst(playhead_x);
        kiosk_refreeze_countdown = KIOSK_REFREEZE_FRAMES;
        kiosk_frames_until_change = next_kiosk_interval_frames();
        settings_changed = true;
    }
    return settings_changed;
}

static void microphone_buffer_callback(void *completed_buffer, int length)
{
    if (!microphone_recording || length <= 0)
        return;

    int incoming_samples = length / (int)sizeof(s16);
    int write_position = microphone_capture_samples;
    int available = MIC_MAX_SAMPLES - write_position;
    if (incoming_samples > available)
        incoming_samples = available;

    if (incoming_samples > 0) {
        const void *uncached_buffer = memUncached(completed_buffer);
        memcpy(microphone_sample + write_position, uncached_buffer,
               incoming_samples * sizeof(s16));
        microphone_capture_samples = write_position + incoming_samples;
    }
    if (microphone_capture_samples >= MIC_MAX_SAMPLES)
        microphone_buffer_full = true;
}

static bool initialize_microphone(void)
{
    memset(microphone_transfer, 0, sizeof(microphone_transfer));
    DC_FlushRange(microphone_transfer, sizeof(microphone_transfer));
    microphone_available = soundMicRecord(
        microphone_transfer, sizeof(microphone_transfer), MicFormat_12Bit,
        SAMPLE_RATE, microphone_buffer_callback) != 0;
    return microphone_available;
}

static bool start_microphone_recording(void)
{
    if (microphone_recording || !microphone_available)
        return false;

    for (int i = 0; i < GRAIN_VOICES; i++)
        grain_voices[i].active = false;
    cancel_burst();
    microphone_sample_active = false;
    microphone_capture_samples = 0;
    microphone_buffer_full = false;
    microphone_recording = true;
    return true;
}

static bool finish_microphone_recording(void)
{
    if (!microphone_recording)
        return false;

    microphone_recording = false;
    int captured = microphone_capture_samples;
    if (captured < MIC_MIN_SAMPLES)
        return false;

    for (int i = 0; i < GRAIN_VOICES; i++)
        grain_voices[i].active = false;
    cancel_burst();
    microphone_pcm_mode = microphone_pcm_normalize(
        microphone_sample, captured);
    microphone_sample_count = captured;
    microphone_sample_active = true;
    playhead_x = 128;
    rebuild_waveform();
    render_waveform();
    return true;
}

typedef struct {
    bool settings_changed;
    bool waveform_changed;
    bool reverb_changed;
    bool filter_changed;
} OscApplicationContext;

static bool osc_numeric_value(const OscMessage *message, int *value)
{
    if (message->argument_type == OSC_ARGUMENT_INT) {
        *value = message->int_value;
        return true;
    }
    if (message->argument_type == OSC_ARGUMENT_FLOAT) {
        float number = message->float_value;
        if (number > 32767.0f)
            *value = 32767;
        else if (number < -32768.0f)
            *value = -32768;
        else
            *value = (int)(number + (number >= 0.0f ? 0.5f : -0.5f));
        return true;
    }
    if (message->argument_type == OSC_ARGUMENT_BOOL) {
        *value = message->bool_value ? 1 : 0;
        return true;
    }
    return false;
}

static int osc_parameter_index(const char *address)
{
    static const struct {
        const char *address;
        int parameter;
    } mappings[] = {
        { "/grain/range", PARAM_RANGE },
        { "/grain/pitch", PARAM_PITCH },
        { "/grain/pitchdev", PARAM_PITCH_DEVIATION },
        { "/grain/pitch/deviation", PARAM_PITCH_DEVIATION },
        { "/grain/fine", PARAM_FINE_TUNE },
        { "/grain/finetune", PARAM_FINE_TUNE },
        { "/grain/finedev", PARAM_FINE_DEVIATION },
        { "/grain/fine/deviation", PARAM_FINE_DEVIATION },
        { "/grain/clock", PARAM_CLOCK },
        { "/grain/bpm", PARAM_BPM },
        { "/grain/division", PARAM_DIVISION },
        { "/grain/interval", PARAM_INTERVAL },
        { "/grain/jitter", PARAM_JITTER },
        { "/grain/count", PARAM_GRAINS },
        { "/grain/grains", PARAM_GRAINS },
        { "/grain/length", PARAM_LENGTH },
        { "/grain/attack", PARAM_ATTACK },
        { "/grain/release", PARAM_RELEASE },
        { "/grain/gain", PARAM_GAIN },
        { "/grain/volume", PARAM_VOLUME },
        { "/grain/pan", PARAM_PAN },
        { "/grain/pandiv", PARAM_PAN_DIVERGENCE },
        { "/grain/pan/divergence", PARAM_PAN_DIVERGENCE },
        { "/reverb/wet", PARAM_REVERB },
        { "/reverb/feedback", PARAM_REVERB_FEEDBACK },
        { "/reverb/size", PARAM_REVERB_SIZE },
        { "/reverb/damp", PARAM_REVERB_DAMP },
        { "/reverb/freeze", PARAM_REVERB_FREEZE },
        { "/filter/highpass", PARAM_HIGHPASS },
        { "/filter/lowpass", PARAM_LOWPASS },
        { "/output/hpf", PARAM_HIGHPASS },
        { "/output/lpf", PARAM_LOWPASS },
    };

    for (unsigned int i = 0; i < sizeof(mappings) / sizeof(mappings[0]); i++) {
        if (strcmp(address, mappings[i].address) == 0)
            return mappings[i].parameter;
    }
    return -1;
}

static void apply_osc_message(const OscMessage *message, void *context_pointer)
{
    OscApplicationContext *context = context_pointer;
    int value;

    if (strcmp(message->address, "/grain/trigger") == 0) {
        bool should_trigger = message->argument_type == OSC_ARGUMENT_NONE;
        if (osc_numeric_value(message, &value))
            should_trigger = value != 0;
        if (should_trigger) {
            start_burst(playhead_x);
            context->settings_changed = true;
        }
        return;
    }

    if (!osc_numeric_value(message, &value))
        return;

    if (strcmp(message->address, "/grain/position") == 0) {
        if (value < 0)
            value = 0;
        if (value >= SCREEN_WIDTH)
            value = SCREEN_WIDTH - 1;
        playhead_x = value;
        touch_gate_center = value;
        context->waveform_changed = true;
        context->settings_changed = true;
        return;
    }

    if (strcmp(message->address, "/sample") == 0) {
        int index = value - 1;
        if (index >= 0 && index < bank_sample_count()) {
            load_sample(index);
            context->settings_changed = true;
        }
        return;
    }

    int parameter_index = osc_parameter_index(message->address);
    if (parameter_index < 0)
        return;

    if (parameter_index == PARAM_DIVISION) {
        int division_index = -1;
        for (unsigned int i = 0; i < sizeof(divisions) / sizeof(divisions[0]); i++) {
            if (value == divisions[i])
                division_index = i;
        }
        if (division_index < 0)
            return;
        value = division_index;
    }

    if (parameter_index == PARAM_REVERB_FEEDBACK) {
        if (message->argument_type == OSC_ARGUMENT_FLOAT) {
            float percent = message->float_value;
            if (percent < 99.0f)
                value = (int)(percent + (percent >= 0.0f ? 0.5f : -0.5f))
                      * 10;
            else
                value = (int)(percent * 10.0f + 0.5f);
        } else {
            value *= 10;
        }
    }

    Parameter *parameter = &parameters[parameter_index];
    if (value < parameter->minimum)
        value = parameter->minimum;
    if (value > parameter->maximum)
        value = parameter->maximum;
    parameter->value = value;

    if (parameter_index == PARAM_RANGE)
        context->waveform_changed = true;
    if (parameter_index == PARAM_REVERB
            || parameter_index == PARAM_REVERB_FEEDBACK
            || parameter_index == PARAM_REVERB_SIZE
            || parameter_index == PARAM_REVERB_DAMP
            || parameter_index == PARAM_REVERB_FREEZE)
        context->reverb_changed = true;
    if (parameter_index == PARAM_HIGHPASS
            || parameter_index == PARAM_LOWPASS)
        context->filter_changed = true;
    context->settings_changed = true;
}

static bool receive_osc(void)
{
    uint8_t packet[512];
    OscApplicationContext context = { false, false, false, false };
    bool received_any = false;

    for (int i = 0; i < 8; i++) {
        int length = network_receive(&network_state, packet, sizeof(packet));
        if (length <= 0)
            break;
        received_any = true;
        if (osc_dispatch_packet(packet, length, apply_osc_message, &context) < 0)
            network_state.invalid_packets++;
    }

    if (context.reverb_changed)
        configure_reverb();
    if (context.filter_changed)
        configure_output_filter();
    if (context.waveform_changed)
        rebuild_waveform();
    return received_any || context.settings_changed;
}

static void nudge_parameter(int amount)
{
    Parameter *parameter = &parameters[selected_parameter];
    if (selected_parameter == PARAM_REVERB_FEEDBACK
            && (amount == -1 || amount == 1))
        parameter->value =
            audio_feedback_nudge_tenths(parameter->value, amount);
    else if (selected_parameter == PARAM_REVERB_FEEDBACK)
        parameter->value =
            (parameter->value / 10 + amount / 10) * 10;
    else
        parameter->value += amount;
    if (parameter->value < parameter->minimum)
        parameter->value = parameter->minimum;
    if (parameter->value > parameter->maximum)
        parameter->value = parameter->maximum;
}

static void move_parameter_cursor(int horizontal, int vertical)
{
    if (horizontal != 0) {
        int current_column = parameter_columns[selected_parameter] == 0 ? 0 : 1;
        int target_column = current_column + horizontal;
        if (target_column >= 0 && target_column <= 1) {
            int current_row = parameter_rows[selected_parameter];
            int best = -1;
            int best_distance = 100;
            for (int i = 0; i < PARAM_COUNT; i++) {
                if (!parameter_is_visible(i))
                    continue;
                int column = parameter_columns[i] == 0 ? 0 : 1;
                if (column != target_column)
                    continue;
                int distance = abs((int)parameter_rows[i] - current_row);
                if (distance < best_distance) {
                    best = i;
                    best_distance = distance;
                }
            }
            if (best >= 0)
                selected_parameter = best;
        }
    }

    if (vertical != 0) {
        int column = parameter_columns[selected_parameter] == 0 ? 0 : 1;
        int current_row = parameter_rows[selected_parameter];
        int best = -1;
        int best_row = vertical > 0 ? 100 : -1;

        for (int i = 0; i < PARAM_COUNT; i++) {
            if (!parameter_is_visible(i))
                continue;
            int candidate_column = parameter_columns[i] == 0 ? 0 : 1;
            int row = parameter_rows[i];
            if (candidate_column != column)
                continue;
            if (vertical > 0 && row > current_row && row < best_row) {
                best = i;
                best_row = row;
            }
            if (vertical < 0 && row < current_row && row > best_row) {
                best = i;
                best_row = row;
            }
        }

        if (best < 0) {
            best_row = vertical > 0 ? 100 : -1;
            for (int i = 0; i < PARAM_COUNT; i++) {
                if (!parameter_is_visible(i))
                    continue;
                int candidate_column = parameter_columns[i] == 0 ? 0 : 1;
                int row = parameter_rows[i];
                if (candidate_column != column)
                    continue;
                if (vertical > 0 && row < best_row) {
                    best = i;
                    best_row = row;
                }
                if (vertical < 0 && row > best_row) {
                    best = i;
                    best_row = row;
                }
            }
        }

        if (best >= 0)
            selected_parameter = best;
    }
}

int main(void)
{
    powerOn(POWER_ALL_2D);

    videoSetMode(MODE_5_2D);
    vramSetBankA(VRAM_A_MAIN_BG);
    int settings_bg = bgInit(2, BgType_Bmp16, BgSize_B16_256x256, 0, 0);
    settings_framebuffer = bgGetGfxPtr(settings_bg);

    videoSetModeSub(MODE_5_2D);
    vramSetBankC(VRAM_C_SUB_BG);
    int waveform_bg = bgInitSub(2, BgType_Bmp16, BgSize_B16_256x256, 0, 0);
    waveform_framebuffer = bgGetGfxPtr(waveform_bg);

    initialize_sample_bank();
    random_state ^= (u32)time(NULL);
    int startup_sample =
        (int)(next_random() % (u32)bank_sample_count());
    load_sample(startup_sample);
    parameters[PARAM_PITCH].value =
        startup_pitches[next_random()
            % (sizeof(startup_pitches) / sizeof(startup_pitches[0]))];
    initialize_audio();
    initialize_microphone();
    network_initialize(&network_state);
    playhead_x = next_kiosk_position();
    touch_gate_center = playhead_x;
    rebuild_waveform();
    render_waveform();
    start_burst_with_count(playhead_x, STARTUP_GRAINS);
    kiosk_refreeze_countdown = KIOSK_REFREEZE_FRAMES;
    kiosk_frames_until_change = next_kiosk_interval_frames();
    draw_current_page();

    while (1) {
        swiWaitForVBlank();
        scanKeys();
        int down = keysDown();
        int up = keysUp();
        int held = keysHeld();
        bool settings_changed = false;
        if (kiosk_mode_active
                && ((down | up | held) & KIOSK_INPUT_MASK) != 0)
            disable_kiosk_mode();
        if (network_update(&network_state))
            settings_changed = true;
        if (receive_osc()) {
            disable_kiosk_mode();
            settings_changed = true;
        }
        if (drain_grain_markers())
            settings_changed = true;
        if (update_output_meter() && !sample_menu_open)
            draw_output_meter();
        if (update_kiosk_mode())
            settings_changed = true;

        if ((down & KEY_START) && network_state.status != NETWORK_READY) {
            network_retry(&network_state);
            settings_changed = true;
        }

        if (down & KEY_R) {
            start_microphone_recording();
            settings_changed = true;
        }
        if (microphone_recording && !sample_menu_open)
            draw_microphone_status();
        if (microphone_recording
                && ((up & KEY_R) || microphone_buffer_full)) {
            finish_microphone_recording();
            settings_changed = true;
        }

        if (down & KEY_SELECT) {
            sample_menu_open = !sample_menu_open;
            if (sample_menu_open) {
                menu_cursor = selected_sample;
                cancel_burst();
            }
            b_pressed = false;
            b_used = false;
            draw_current_page();
            continue;
        }

        if (sample_menu_open) {
            if (down & KEY_UP) {
                menu_cursor--;
                if (menu_cursor < 0)
                    menu_cursor = bank_sample_count() - 1;
                settings_changed = true;
            }
            if (down & KEY_DOWN) {
                menu_cursor++;
                if (menu_cursor >= bank_sample_count())
                    menu_cursor = 0;
                settings_changed = true;
            }
            if (down & KEY_B) {
                load_sample(menu_cursor);
                sample_menu_open = false;
                settings_changed = true;
            }

            animate_grain_markers();
            if (settings_changed)
                draw_current_page();
            continue;
        }

        if (down & KEY_B) {
            b_pressed = true;
            b_used = false;
        }

        if ((held & KEY_B) && (down & (KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT))) {
            Parameter *parameter = &parameters[selected_parameter];
            if (down & KEY_LEFT)
                nudge_parameter(-parameter->step);
            if (down & KEY_RIGHT)
                nudge_parameter(parameter->step);
            if (down & KEY_UP)
                nudge_parameter(parameter->coarse_step);
            if (down & KEY_DOWN)
                nudge_parameter(-parameter->coarse_step);
            b_used = true;
            if (selected_parameter == PARAM_RANGE)
                rebuild_waveform();
            if (selected_parameter == PARAM_REVERB
                    || selected_parameter == PARAM_REVERB_FEEDBACK
                    || selected_parameter == PARAM_REVERB_SIZE
                    || selected_parameter == PARAM_REVERB_DAMP
                    || selected_parameter == PARAM_REVERB_FREEZE)
                configure_reverb();
            if (selected_parameter == PARAM_HIGHPASS
                    || selected_parameter == PARAM_LOWPASS)
                configure_output_filter();
            settings_changed = true;
        }

        if (!(held & KEY_B)
                && (down & (KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT))) {
            int horizontal = ((down & KEY_RIGHT) ? 1 : 0)
                           - ((down & KEY_LEFT) ? 1 : 0);
            int vertical = ((down & KEY_DOWN) ? 1 : 0)
                         - ((down & KEY_UP) ? 1 : 0);
            move_parameter_cursor(horizontal, vertical);
            settings_changed = true;
        }

        if (up & KEY_B) {
            if (b_pressed && !b_used)
                start_burst(playhead_x);
            b_pressed = false;
            settings_changed = true;
        }

        if (down & KEY_X) {
            reset_parameters();
            rebuild_waveform();
            settings_changed = true;
        }
        if (down & KEY_L) {
            parameters[PARAM_REVERB_FREEZE].value ^= 1;
            configure_reverb();
            settings_changed = true;
        }
        if ((held | down) & KEY_TOUCH) {
            touchPosition touch;
            touchRead(&touch);
            int new_position = touch.px;
            if (new_position < 0)
                new_position = 0;
            if (new_position >= SCREEN_WIDTH)
                new_position = SCREEN_WIDTH - 1;
            touch_gate_center = new_position;
            if (new_position != playhead_x) {
                playhead_x = new_position;
                rebuild_waveform();
                settings_changed = true;
            }
            if (down & KEY_TOUCH) {
                touch_gate_active = true;
                start_burst(playhead_x);
                settings_changed = true;
            }
        }
        if (up & KEY_TOUCH)
            touch_gate_active = false;

        animate_grain_markers();

        if (settings_changed)
            draw_current_page();
    }
}
