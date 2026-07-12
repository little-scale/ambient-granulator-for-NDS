# NDS Granulator Patcher

An offline-first browser editor for the NDS Granulator homebrew sample bank.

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
