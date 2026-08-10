# Ambient Granulator for NDS

An ambient granular sampler and performance instrument for a standard Nintendo
DS ROM.
The WAV files in `samples/` are converted at build time, embedded in the ROM,
and drawn as waveforms across the lower touchscreen.

## Quickstart

1. Download the newest `.nds` binary from [GitHub
   Releases](https://github.com/little-scale/ambient-granulator-for-NDS/releases/latest).
2. Copy it to the microSD card used by your DS-compatible flashcart or homebrew
   launcher. On a 2DS/3DS, a DS flashcart launches it in DS compatibility mode
   automatically.
3. Launch **Ambient Granulator** and touch or drag across the lower-screen
   waveform to set the position and trigger grains.
4. Use the D-pad to navigate the upper-screen grid. Hold **B** with the D-pad
   to edit values; tap **B** to trigger, **L** to toggle Freeze, **R** to record
   the microphone, **Select** to choose a sample, and **X** to restore defaults.

The normal release contains a 16 MiB patchable sample bank. Older flashcart
kernels that cannot load it can use the compact R4 build instructions below.

## Repository contents

- `source/`: Nintendo DS application, audio engine, networking and interface
- `samples/`: source WAV files used by the reproducible ROM build
- `browser-patcher/`: offline sample editor and ROM patcher
- `scripts/`: Docker-based build and emulator regression commands
- `tests/`: host-side timing, position, OSC, microphone and audio-control tests
- `tools/`: sample-bank builder, toolchain image and OSC sender

Generated ROMs, sample banks, compiler output and emulator captures are ignored
by Git. Build them locally using the commands below.

## Playing

- Touch the lower waveform to launch a grain burst from that position. Dragging
  follows the stylus; holding repeats complete bursts until the stylus is
  released, then lets the current burst finish.
- Press **Select** to open the sample browser.
- In the browser, use **Up/Down** and press **B** to load a sample; press
  **Select** again to cancel and return.
- Plain **D-pad** moves through the upper-screen fields as a two-column grid.
- Hold **B + Left/Right** for fine edits.
- Hold **B + Up/Down** for coarse edits.
- Tap **B** to trigger the configured burst at the current position.
- Press **L** to toggle reverb Freeze immediately.
- Hold **R** to record the built-in microphone into RAM. Release **R** to make
  the recording the active granular sample.
- Press **X** to reset the grain parameters.
- Press **Start** to retry Wi-Fi if the saved access point was unavailable.

The upper editor inherits SNESDJ's interaction and visual grammar: a strict
black-on-white palette, an inverted white-on-black selected value, compact
two-column parameter groups, plain D-pad cursor movement, and B-modified editing.

## Microphone recording

Hold **R** to capture up to four seconds from the DS microphone at 16.384 kHz,
12-bit hardware precision stored as signed 16-bit PCM. Releasing **R** commits
the completed transfer blocks as a temporary `MIC` sample, resets the playhead,
and redraws the lower waveform. The take is used by the grain engine exactly
like an embedded sample but is never written to the ROM or storage. Loading a
sample from the browser replaces it. Very short taps below roughly 16 ms are
ignored, and the transfer buffering can omit up to approximately 31 ms from the
end of a take.

The microphone capture service runs continuously in the background so the
original DS input has time to settle before a take begins. Its ARM7 transfer
buffer is read through the uncached main-RAM mirror, preventing stale cache
lines from being interpreted as alternating full-scale samples.

When a take is committed, the recorder also checks the documented signed
little-endian PCM representation against sign-flipped and byte-swapped forms.
It only applies a correction when another interpretation is substantially
closer to a zero-centered, sample-to-sample continuous microphone signal. The
continuity term distinguishes loud test tones whose average energy is
ambiguous but whose incorrect sign representation wraps at every zero crossing.
This accommodates emulator input paths that apply the DS ADC sign conversion
themselves while preserving native hardware recordings.

After committing a take, the upper screen reports the selected representation
as `PCM NATIVE`, `PCM SIGN`, `PCM SWAP`, or `PCM BOTH` for hardware and emulator
diagnostics.

## Grain parameters

The factory preset is 98 BPM at 1/8-note sync, ±24 px Range, 420 ms Length,
50% Attack and Release, 0 dB Gain, 400% Volume, 50% Pan deviation, 100%
Reverb, 99.9% Feedback, 100% Size and 5% Damp. Pitch, Fine and Pan start
centred at zero; both pitch deviations start at zero, and Freeze, HPF and LPF
start off. Press **X** to restore this preset and centre the playhead.

At startup, one bank sample is selected at random, Pitch is set to one of
`0`, `+7`, `+12`, `+17`, or `+19` semitones, and the playhead is placed
at a pseudo-random position within the middle half of the waveform. A
four-grain opening burst is then launched and Freeze engages after
approximately one second. All three random choices happen before the first
grain is produced. The opening gesture does not change the editable `GRAINS`
value. Pressing **X** restores the factory parameters with Pitch at zero,
Freeze off, and the playhead centred.

## Kiosk mode

`KIOSK MODE` appears at the top left of the waveform screen while no control
input has been recognized since launch. Every independently randomized 30–60
seconds, kiosk mode:

1. loads a different random bank sample when more than one is available;
2. turns Freeze off;
3. selects Pitch from `0`, `+7`, or `+12` semitones;
4. selects a new central Position from the middle half of the waveform;
5. launches the current editable `GRAINS` count around that position using the
   current Range; and
6. turns Freeze back on after approximately one second.

Any DS button press, release or held state, any touchscreen contact/gesture, or
an incoming OSC packet permanently stops kiosk scheduling for that run and
removes the waveform label. If intervention occurs during the one-second open
capture, the pending automatic refreeze is cancelled. Restart the ROM to enter
kiosk mode again.

- Range: signed horizontal deviation in pixels. Positive values are displayed
  as `+-N` and spread grains to either side between two boundaries. Negative
  values are forward-only, spreading grains from the white position toward a
  single boundary on its right. Zero disables positional spread.
- Pitch: -24 to +24 semitones
- Pitch deviation: random semitone deviation applied independently per grain
- Fine: -100 to +100 cents, applied after Pitch
- Fine deviation: random cent deviation applied independently per grain
- Clock: `FREE` displays and uses the millisecond Interval; `SYNC` displays and
  uses BPM and Division
- BPM: synchronized tempo from 40 to 240 BPM
- Division: synchronized triggers at 1/8, 1/16, 1/32, or 1/64 notes
- Interval: free-clock trigger spacing from 20 to 1000 ms
- Jitter: random timing deviation around that interval, from 0 to 100%
- Grains: number of one-shot grains in each triggered burst, from 1 to 32
- Length: 20 to 500 ms
- Attack and release: 0 to 50% of the grain duration
- Gain: -24 dB to +18 dB clip gain, defaulting to 0 dB
- Volume: 0 to 400%, defaulting to 400%
- Pan: -100% left to +100% right, with 0% centered
- Pan divergence: random per-grain deviation around Pan, from 0 to 100%
- Reverb: wet/dry crossfade from 0% (only dry grains) to 100% (only reverb)
- Feedback: reverb regeneration in whole-percent steps from 0% through 99%,
  followed by fine 0.1% steps through 99.9%; the final range rings for
  substantially longer without entering the permanent Freeze state
- Size: scales the comb and diffusion delay lengths from 40% to 100% of their
  maximum lengths, changing reflection spacing and coloration rather than
  feedback or decay directly
- Damp: progressively removes high frequencies from the feedback path
- Freeze: holds the current reverb texture at unity feedback, blocks new audio
  from entering the reverb, and temporarily bypasses damping
- HPF: stereo output high-pass from 50 Hz to 4 kHz; `OFF` at zero
- LPF: stereo output low-pass from 200 Hz to 8 kHz; `OFF` at 8 kHz

The two-pixel dashed white lines on the waveform show the active position range
around the solid white touch position. Every grain flashes a four-pixel vertical
stripe that inverts only the waveform amplitude beneath it, centered around the
zero line at its actual randomized start position. Empty background pixels
remain black. Markers persist for roughly 300 ms, leaving a short visual trail
during bursts. Four rotating software grain voices allow short grains to
overlap. Each scheduled grain chooses its own position, pitch, and timing
offsets, receives its attack/release envelope, and plays once through the global
stereo output stream.

The synchronized scheduler rounds each subdivision to the nearest 16.384 kHz
audio sample. Grain launches run on that audio clock rather than the 60 Hz
display loop, so `JITTER 0` produces exact, repeatable sample intervals at the
rounded duration. Jitter remains active in both clock modes and varies each
delay around the free interval or synchronized subdivision.

The reverb is a fixed-point, Freeverb-style network running after the grain mix
at 16.384 kHz. Each stereo channel has eight parallel feedback combs with
deliberately irregular lengths, followed by four serial all-pass diffusion
stages. One-pole damping in every comb keeps long settings stable and
progressively darker. `FEEDBACK` directly controls regeneration. Fine steps
from 99.1% to 99.9% provide very long decays while remaining below unity;
Freeze is still the only non-decaying state. The dry and wet outputs are
linearly crossfaded: `REV 0%` is dry-only and `REV 100%` is reverb-only.
`FREEZE ON` overrides Feedback and Damp without changing their saved values;
new grains do not enter the frozen network, although they remain audible
whenever the REV crossfade includes some dry signal.

The last three rows of the upper screen show a two-second numerical `PEAK` hold
in dBFS followed by nearly full-width post-filter stereo `L` and `R` output
meters. The meters include the complete signal path:
grain gain and volume, reverb/freeze, wet/dry mixing, and the HPF/LPF. `0 dBFS`
is digital full scale and therefore indicates that the output reached the
clipping limit; increasingly negative readings have more headroom.

Reverb excitation is stereo: left and right grains feed separate comb banks
whose small delay offsets create decorrelation without polarity cancellation.
Hard-panned grains therefore excite the corresponding side instead of
collapsing to a mono reverb input. Freeze zeros both inputs while retaining the
circulating stereo field.

`GAIN` is a pre-output clip gain from -24 dB to +18 dB and defaults to 0 dB.
It scales each grain before the existing `VOL` percentage, so clip level and
performance output level can be adjusted independently. OSC uses `/grain/gain`.

`HPF` and `LPF` are lightweight first-order filters after the REV wet/dry
crossfade. Each channel has independent filter memory, preserving stereo
movement. With both enabled they form a band-pass window. Because they are at
the final output, they also shape a frozen reverb texture without changing the
audio circulating inside the freeze buffer. Each slope is 6 dB per octave.

## Samples and preparation

Every WAV found in `samples/` is sorted by filename, downmixed equally across
all source channels to mono, resampled to 16.384 kHz, peak-normalized per sample
to -0.3 dBFS, converted to signed 16-bit PCM, and packed into an indexed sample
bank. Normalization happens after resampling so it describes the PCM actually
stored in the ROM. Silent samples remain silent. The originals are never
modified. Add, remove, or rename WAVs and rebuild to update the bank. The
separate `samples-exclude/` directory is archival only and is never scanned by
the build or browser-bank tooling.

The sample bank is stored as a NitroFS file in the ROM rather than linked into
the ARM9 executable. Only its small index and the currently selected sample are
held in RAM. This keeps the startup image compatible with older R4 kernels while
retaining a fixed patchable bank in the ROM. Total bank content must fit the
configured bank capacity, and each individual sample must fit available DS RAM.
The standard build reserves 16 MiB for up to 64 samples, equivalent to about
8.5 minutes of mono 16-bit audio at 16.384 kHz. ROM samples have no separate
software duration cap, but keeping each one at or below roughly 2 MiB (64
seconds) leaves safe working RAM for audio, reverb, networking, and FAT access.
The microphone's temporary RAM recording remains explicitly capped at 4 seconds.

Some older R4 kernels launch homebrew without supplying its filename and don't
support direct NitroFS cartridge reads. If normal NitroFS initialization fails,
the ROM now uses the flashcart's DLDI storage driver, finds its own `.nds` file
by matching the loaded header, and reads the embedded bank directly from it.

## Setup and build

Start Docker Desktop, then run:

```sh
./scripts/setup.sh
./scripts/build.sh
```

The build keeps `nds_granulator.nds` as the stable playable ROM for scripts and
the browser patcher, and also emits a content-addressed copy such as
`nds_granulator-de1ac3c2.nds`. The eight-character suffix is taken from the
ROM's SHA-256 hash, so byte-identical builds receive the same filename. The
`.elf` in `build/` is only a debugging artifact.

The ROM is explicitly packaged with unit code `0` as strict NTR/DS-only
software. This avoids older R4 kernels hanging at their `Loading...` screen
when a standard DS program contains optional DSi/TWL runtime stubs.

For unusually restrictive R4 kernels, a compact bank build is also available:

```sh
./scripts/build-r4.sh
```

This produces `nds_granulator_r4.nds` and a corresponding
`nds_granulator_r4-<hash>.nds` copy with a 1 MiB ROM sample-bank reservation,
instead of the normal patcher-friendly 16 MiB reservation. Both now have the
same small ARM9 startup image; only their total ROM storage capacity differs.

## Original DS Wi-Fi and OSC

The ROM targets the original Nintendo DS/DS Lite network hardware. It starts
asynchronously using an access point saved in the console's Nintendo WFC
settings, so audio and local controls remain usable when networking is absent.
An original DS can only join a legacy 2.4 GHz 802.11b access point that is open
or uses WEP. For safety, use a dedicated open access point isolated from both
the Internet and the rest of your home network.

When connected, the upper screen displays the DS IPv4 address, UDP port `9000`,
and a received-packet counter. OSC reception is non-blocking and limited to
eight datagrams per display frame. Standard OSC messages and nested bundles are
accepted. Integer and float values use the units printed on the DS and are
clamped to each field's normal range; OSC `T`/`F` values work for toggles.

Supported addresses:

```text
/grain/position          0..255
/grain/trigger           no argument, T, or nonzero
/grain/range             -128..128
/grain/pitch             -24..24
/grain/pitchdev          0..12
/grain/fine              -100..100 cents
/grain/finedev           0..100 cents
/grain/clock             0 free, 1 sync
/grain/bpm               40..240
/grain/division          8, 16, 32, or 64
/grain/interval          20..1000
/grain/jitter            0..100
/grain/count             1..32
/grain/length            20..500
/grain/attack            0..50
/grain/release           0..50
/grain/gain              -24..18
/grain/volume            0..400
/grain/pan               -100..100
/grain/pandiv            0..100
/reverb/wet              0..100
/reverb/feedback         0..99.9
/reverb/size             0..100
/reverb/damp             0..100
/reverb/freeze           T/F or 0/1
/filter/highpass         0 (off), 50..4000 Hz
/filter/lowpass          200..7950 Hz, 8000 (off)
/sample                  1-based sample number
```

For a dependency-free test from a computer on the same access point, replace
the example IP with the one shown on the DS:

```sh
python3 tools/send-osc.py 192.168.1.42 /grain/pitch -12
python3 tools/send-osc.py 192.168.1.42 /grain/position 180
python3 tools/send-osc.py 192.168.1.42 /grain/trigger
python3 tools/send-osc.py 192.168.1.42 /reverb/freeze on
```

The headless emulator checks startup and parsing, but physical hardware is
required to validate association and radio timing.

## Headless visual smoke test

```sh
./scripts/test-headless.sh
```

This boots the ROM in DeSmuME under a virtual display and checks exact pixels for
the SNESDJ-style editor background, waveform screen, audio trace, and playhead.
Screenshots and logs are written to `build/headless-test/`.

The audio regression starts the streamed mixer, triggers several grains,
captures the emulator output and verifies that it contains non-silent PCM:

```sh
./scripts/test-audio.sh
```

The timing regression checks every supported BPM/division combination and all
free-clock millisecond settings with zero jitter:

```sh
./scripts/test-timing.sh
```

The position regression verifies that positive Range values remain bipolar and
negative Range values never produce positions left of the orange centre:

```sh
./scripts/test-position.sh
```

The control regression verifies gain, Freeverb-style diffusion and Freeze,
centered/extreme Pan, wet/dry endpoints, and the output filters:

```sh
./scripts/test-controls.sh
```

The OSC regression verifies signed integers, floats, no-argument triggers,
malformed packets, and bundle dispatch:

```sh
./scripts/test-osc.sh
```

## Browser ROM patcher

The offline patcher/editor lives in `browser-patcher/`. It reads the ROM's
versioned `NDSGRN01` sample bank, previews and trims audio, applies gain,
reorders the sample browser, enforces capacity, and writes a patched `.nds`.
Browser gain is baked into the exported PCM; the waveform and preview both show
and play that same gain, including visible clipping at full scale.

```sh
cd browser-patcher
npm run dev
```

Open the printed local address, drop `nds_granulator.nds`, then add or edit
samples. All ROM and audio processing stays in the browser.

## Licence

The application source, browser patcher, build scripts and documentation are
copyright © 2026 Sebastian Tomczak and released under the [MIT
Licence](LICENSE).

The original WAV recordings in `samples/` are copyright © 2026 Sebastian
Tomczak and released separately under [Creative Commons Attribution 4.0
International](samples/LICENSE.md). Suggested attribution is “Ambient
Granulator for NDS samples” by Sebastian Tomczak, licensed under CC BY 4.0.

Third-party tools and dependencies retain their respective licences.
