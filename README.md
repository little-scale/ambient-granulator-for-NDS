# Ambient Granulator for NDS — Sample Patcher

An offline-first browser editor for the Ambient Granulator for NDS sample bank.

Features:

- Validates compatible ROMs using the `NDSGRN01` bank signature and version.
- Reads existing sample names and PCM directly from the ROM.
- Adds multiple browser-decodable audio files.
- Draggable waveform trim boundaries, numeric trim controls, gain, and preview.
- Rename, reorder, and remove samples with a live 3 MB capacity meter.
- Converts to mono signed PCM16 at 16.384 kHz and exports a patched ROM.
- Maximum 64 sample entries. All processing is local to the browser.

## Development

```sh
npm run dev
npm test
```

The bank round-trip test loads the real project ROM, edits and repacks a sample,
then verifies that the patched bank reopens with the expected metadata and PCM.

## Standalone edition

`npm run build:standalone` creates `standalone/nds-granulator-patcher.html`.
That single file contains the interface and all required code. It can be opened
directly from Finder and works offline without a web server or installation.
