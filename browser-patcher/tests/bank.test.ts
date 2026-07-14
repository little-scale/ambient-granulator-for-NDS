import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import test from "node:test";
import { decodeBank, locateBank, patchRom, TARGET_RATE } from "../app/bank";

test("reads, edits, repacks, and reopens the real granulator ROM bank", () => {
  const rom = new Uint8Array(readFileSync(new URL("../../nds_granulator.nds", import.meta.url)));
  const location = locateBank(rom);
  assert.equal(location.capacity, 16 * 1024 * 1024);

  const samples = decodeBank(rom, location);
  assert.ok(samples.length > 0);
  assert.ok(samples[0].data.length > 0);
  const secondName = samples[1]?.name;

  samples[0] = {
    ...samples[0],
    name: "TRIM TEST",
    trimStart: Math.floor(samples[0].data.length / 4),
    trimEnd: Math.floor(samples[0].data.length * 3 / 4),
    gainDb: -3,
  };
  const patched = patchRom(rom, location, samples);
  const reopenedLocation = locateBank(patched);
  const reopened = decodeBank(patched, reopenedLocation);

  assert.equal(reopened[0].name, "TRIM TEST");
  assert.equal(reopened[0].sourceRate, TARGET_RATE);
  assert.ok(Math.abs(reopened[0].data.length - samples[0].data.length / 2) < 2);
  if (secondName)
    assert.equal(reopened[1].name, secondName);
});
