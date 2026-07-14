export const BANK_MAGIC = "NDSGRN01";
export const BANK_VERSION = 1;
export const TARGET_RATE = 16384;
export const MAX_ENTRIES = 64;
export const ENTRY_SIZE = 64;
export const ENTRIES_OFFSET = 64;
export const DATA_OFFSET = ENTRIES_OFFSET + ENTRY_SIZE * MAX_ENTRIES;

export type SampleItem = {
  id: string;
  name: string;
  sourceRate: number;
  data: Float32Array;
  trimStart: number;
  trimEnd: number;
  gainDb: number;
  origin: string;
};

export type BankLocation = {
  offset: number;
  capacity: number;
  count: number;
  used: number;
  sampleRate: number;
};

const decoder = new TextDecoder("utf-8");
const encoder = new TextEncoder();

function readU32(bytes: Uint8Array, offset: number) {
  return new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength)
    .getUint32(offset, true);
}

function writeU32(view: DataView, offset: number, value: number) {
  view.setUint32(offset, value >>> 0, true);
}

function findAll(bytes: Uint8Array, needle: Uint8Array) {
  const matches: number[] = [];
  outer: for (let i = 0; i <= bytes.length - needle.length; i++) {
    for (let j = 0; j < needle.length; j++) {
      if (bytes[i + j] !== needle[j]) continue outer;
    }
    matches.push(i);
  }
  return matches;
}

export function locateBank(rom: Uint8Array): BankLocation {
  const matches = findAll(rom, encoder.encode(BANK_MAGIC));
  if (matches.length !== 1) {
    throw new Error(matches.length
      ? "ROM contains more than one granulator bank signature."
      : "No Ambient Granulator sample bank found. Load a compatible homebrew ROM.");
  }
  const offset = matches[0];
  const version = readU32(rom.subarray(offset), 8);
  if (version !== BANK_VERSION) {
    throw new Error(`Unsupported bank version ${version}.`);
  }
  const capacity = readU32(rom.subarray(offset), 12);
  if (capacity < DATA_OFFSET || offset + capacity > rom.length) {
    throw new Error("The ROM sample-bank capacity is invalid.");
  }
  return {
    offset,
    capacity,
    count: Math.min(readU32(rom.subarray(offset), 16), MAX_ENTRIES),
    used: readU32(rom.subarray(offset), 20),
    sampleRate: readU32(rom.subarray(offset), 24),
  };
}

function readName(bank: Uint8Array, offset: number) {
  let end = offset;
  while (end < offset + 32 && bank[end] !== 0) end++;
  return decoder.decode(bank.subarray(offset, end));
}

export function decodeBank(rom: Uint8Array, location: BankLocation): SampleItem[] {
  const bank = rom.subarray(location.offset, location.offset + location.capacity);
  const view = new DataView(bank.buffer, bank.byteOffset, bank.byteLength);
  const samples: SampleItem[] = [];
  for (let index = 0; index < location.count; index++) {
    const entry = ENTRIES_OFFSET + index * ENTRY_SIZE;
    const offset = view.getUint32(entry + 32, true);
    const length = view.getUint32(entry + 36, true);
    if (length < 2 || offset < DATA_OFFSET || offset + length > bank.length) continue;
    const pcmView = new DataView(bank.buffer, bank.byteOffset + offset, length);
    const data = new Float32Array(Math.floor(length / 2));
    for (let i = 0; i < data.length; i++) {
      const value = pcmView.getInt16(i * 2, true);
      data[i] = value < 0 ? value / 32768 : value / 32767;
    }
    samples.push({
      id: crypto.randomUUID(),
      name: readName(bank, entry) || `Sample ${index + 1}`,
      sourceRate: location.sampleRate || TARGET_RATE,
      data,
      trimStart: 0,
      trimEnd: data.length,
      gainDb: 0,
      origin: "ROM bank",
    });
  }
  return samples;
}

export function resampleSample(sample: SampleItem): Float32Array {
  const start = Math.max(0, Math.min(sample.data.length - 1, sample.trimStart));
  const end = Math.max(start + 1, Math.min(sample.data.length, sample.trimEnd));
  const inputLength = end - start;
  const outputLength = Math.max(1, Math.round(inputLength * TARGET_RATE / sample.sourceRate));
  const output = new Float32Array(outputLength);
  const ratio = sample.sourceRate / TARGET_RATE;
  const gain = Math.pow(10, sample.gainDb / 20);
  for (let i = 0; i < outputLength; i++) {
    const position = Math.min(inputLength - 1, i * ratio);
    const a = Math.floor(position);
    const b = Math.min(a + 1, inputLength - 1);
    const fraction = position - a;
    const value = sample.data[start + a] * (1 - fraction)
      + sample.data[start + b] * fraction;
    output[i] = Math.max(-1, Math.min(1, value * gain));
  }
  return output;
}

export function estimatedBankBytes(samples: SampleItem[]) {
  let cursor = DATA_OFFSET;
  for (const sample of samples) {
    cursor = (cursor + 31) & ~31;
    const trimmed = Math.max(1, sample.trimEnd - sample.trimStart);
    cursor += Math.max(1, Math.round(trimmed * TARGET_RATE / sample.sourceRate)) * 2;
  }
  return cursor;
}

function crc32(bytes: Uint8Array) {
  let crc = 0xffffffff;
  for (const byte of bytes) {
    crc ^= byte;
    for (let i = 0; i < 8; i++) {
      crc = (crc >>> 1) ^ ((crc & 1) ? 0xedb88320 : 0);
    }
  }
  return (crc ^ 0xffffffff) >>> 0;
}

function safeName(name: string) {
  return name.replace(/[^\x20-\x7e]/g, " ").trim().slice(0, 31) || "UNTITLED";
}

export function buildBank(samples: SampleItem[], capacity: number) {
  if (!samples.length) throw new Error("Add at least one sample.");
  if (samples.length > MAX_ENTRIES) throw new Error(`A bank can contain at most ${MAX_ENTRIES} samples.`);

  const prepared = samples.map(sample => resampleSample(sample));
  const offsets: number[] = [];
  let cursor = DATA_OFFSET;
  for (const data of prepared) {
    cursor = (cursor + 31) & ~31;
    offsets.push(cursor);
    cursor += data.length * 2;
  }
  if (cursor > capacity) {
    throw new Error(`Bank exceeds ROM capacity by ${cursor - capacity} bytes.`);
  }

  const output = new Uint8Array(capacity);
  const view = new DataView(output.buffer);
  output.set(encoder.encode(BANK_MAGIC), 0);
  writeU32(view, 8, BANK_VERSION);
  writeU32(view, 12, capacity);
  writeU32(view, 16, samples.length);
  writeU32(view, 20, cursor);
  writeU32(view, 24, TARGET_RATE);
  writeU32(view, 28, ENTRY_SIZE);
  writeU32(view, 32, MAX_ENTRIES);
  writeU32(view, 36, DATA_OFFSET);

  prepared.forEach((data, index) => {
    const pcm = new Uint8Array(data.length * 2);
    const pcmView = new DataView(pcm.buffer);
    for (let i = 0; i < data.length; i++) {
      const sample = data[i];
      pcmView.setInt16(i * 2, Math.round(sample < 0 ? sample * 32768 : sample * 32767), true);
    }
    const entry = ENTRIES_OFFSET + index * ENTRY_SIZE;
    output.set(encoder.encode(safeName(samples[index].name)), entry);
    writeU32(view, entry + 32, offsets[index]);
    writeU32(view, entry + 36, pcm.length);
    writeU32(view, entry + 40, crc32(pcm));
    output.set(pcm, offsets[index]);
  });
  return output;
}

export function patchRom(rom: Uint8Array, location: BankLocation, samples: SampleItem[]) {
  const output = rom.slice();
  output.set(buildBank(samples, location.capacity), location.offset);
  return output;
}

export function formatBytes(bytes: number) {
  if (bytes < 1024) return `${bytes} B`;
  if (bytes < 1024 * 1024) return `${(bytes / 1024).toFixed(1)} KB`;
  return `${(bytes / 1024 / 1024).toFixed(2)} MB`;
}
