# Changelog

This project records user-facing changes in this file. Releases begin at
`v0.1` and increase by `0.01` each time: `v0.11`, `v0.12`, `v0.13`, and so on.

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
