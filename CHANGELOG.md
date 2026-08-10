# Changelog

This project records user-facing changes in this file. Releases begin at
`v0.1` and increase by `0.01` each time: `v0.11`, `v0.12`, `v0.13`, and so on.

## [0.12] - 2026-08-10

### Changed

- Increased the Volume ceiling and factory/reset default to 400%, giving
  quieter kiosk samples substantially more output level

[0.12]: https://github.com/little-scale/ambient-granulator-for-NDS/releases/tag/v0.12

## [0.11] - 2026-08-01

This release focuses on a smoother, wider and more controllable ambient sound,
with a self-running installation mode and clearer output monitoring.

### Changed

- Replaced the short four-line feedback delay network with independent stereo
  Freeverb-style banks: eight longer, deliberately irregular feedback combs
  followed by four serial all-pass diffusers per channel
- Removed the old polarity-encoded stereo routing so left and right reverb
  outputs remain mono-compatible and hard-panned grains excite the expected side
- Extended Feedback with 0.1% steps above 99%, up to 99.9%, while Freeze retains
  unity feedback, blocks new excitation and bypasses damping
- Set the factory sound to 420 ms Length, 50% Attack and Release, 0 dB Gain,
  50% Pan deviation, 100% Reverb, 99.9% Feedback, 100% Size and 5% Damp
- Increased Volume range to 200% and renamed pan deviation to `PN DEV`
- Made Clock show only BPM and Division in `SYNC`, or Interval in `FREE`
- Updated the embedded bank to five original piano recordings, automatically
  downmixed to mono, resampled to 16.384 kHz and normalized to -0.3 dBFS

### Added

- Fine tune from -100 to +100 cents and per-grain fine-tune deviation
- Post-filter stereo output meters and a numerical peak-hold reading in dBFS on
  the final three rows of the upper screen
- Automatic startup gesture: random sample, central waveform position and
  non-negative pitch, followed by four grains and Freeze after one second
- Kiosk mode that evolves unattended every 30–60 seconds by choosing another
  sample, pitch and central position, capturing grains, then refreezing; any DS
  input, touch gesture or OSC packet permanently hands control back to the user
- Content-addressed ROM copies whose filenames include the first eight
  characters of their SHA-256 hash
- Host-side regression coverage for fine pitch, feedback stepping, output
  metering, stereo diffusion, frozen-tail persistence and startup burst behavior

[0.11]: https://github.com/little-scale/ambient-granulator-for-NDS/releases/tag/v0.11

## [0.1] - 2026-07-14

Initial public release of Ambient Granulator for Nintendo DS.

### Added

- Touchscreen waveform navigation with continuous held-stylus grain triggering
- Bipolar and forward-only position deviation with live grain indicators
- Four-voice granular playback with pitch, deviation, length, attack, release,
  gain, volume, pan and pan-deviation controls
- Free-running and BPM-synchronised clocks with 1/8, 1/16, 1/32 and 1/64 note
  subdivisions, interval control and timing jitter
- Stereo four-line feedback-delay-network reverb with wet/dry mix, feedback,
  size, damping and a dedicated Freeze control
- Stereo high-pass and low-pass output filters
- Runtime sample browser and a 16 MiB patchable NitroFS sample bank
- Hold-R microphone recording into a temporary RAM sample
- Original Nintendo DS Wi-Fi support and OSC parameter control on UDP port 9000
- DLDI/FAT fallback loading for older R4 flashcart kernels
- Offline browser patcher with waveform preview, trimming, gain and sample order
- Automatic mono downmixing, 16.384 kHz conversion and -0.3 dBFS per-sample
  normalisation during ROM builds
- Headless visual, streamed-audio and host-side regression tests
- MIT-licensed software and CC BY 4.0 sample recordings

[0.1]: https://github.com/little-scale/ambient-granulator-for-NDS/releases/tag/v0.1
