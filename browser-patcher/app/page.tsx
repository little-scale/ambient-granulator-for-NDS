"use client";

import { DragEvent, PointerEvent, useEffect, useMemo, useRef, useState } from "react";
import {
  BankLocation,
  DATA_OFFSET,
  MAX_ENTRIES,
  SampleItem,
  TARGET_RATE,
  buildBank,
  decodeBank,
  estimatedBankBytes,
  formatBytes,
  locateBank,
  patchRom,
  resampleSample,
} from "./bank";

type Status = { message: string; kind?: "error" | "success" };

function Waveform({ sample, onChange }: {
  sample: SampleItem | null;
  onChange: (patch: Partial<SampleItem>) => void;
}) {
  const canvasRef = useRef<HTMLCanvasElement>(null);
  const dragging = useRef<"start" | "end" | null>(null);

  useEffect(() => {
    const canvas = canvasRef.current;
    if (!canvas) return;
    const context = canvas.getContext("2d");
    if (!context) return;
    const width = canvas.width;
    const height = canvas.height;
    context.fillStyle = "#000";
    context.fillRect(0, 0, width, height);
    context.strokeStyle = "#202020";
    context.lineWidth = 1;
    for (let x = 0; x <= width; x += width / 8) {
      context.beginPath(); context.moveTo(x, 0); context.lineTo(x, height); context.stroke();
    }
    context.strokeStyle = "#555";
    context.beginPath(); context.moveTo(0, height / 2); context.lineTo(width, height / 2); context.stroke();
    if (!sample) return;

    const startX = sample.trimStart / sample.data.length * width;
    const endX = sample.trimEnd / sample.data.length * width;
    const samplesPerPixel = sample.data.length / width;
    const displayGain = Math.pow(10, sample.gainDb / 20);
    for (let x = 0; x < width; x++) {
      const first = Math.floor(x * samplesPerPixel);
      const last = Math.min(sample.data.length, Math.ceil((x + 1) * samplesPerPixel));
      let minimum = 1;
      let maximum = -1;
      for (let i = first; i < last; i++) {
        const value = Math.max(-1, Math.min(1, sample.data[i] * displayGain));
        minimum = Math.min(minimum, value);
        maximum = Math.max(maximum, value);
      }
      context.strokeStyle = x < startX || x > endX ? "#444" : "#fff";
      context.beginPath();
      context.moveTo(x + 0.5, height / 2 - maximum * height * 0.43);
      context.lineTo(x + 0.5, height / 2 - minimum * height * 0.43);
      context.stroke();
    }

    for (const [x, label] of [[startX, "IN"], [endX, "OUT"]] as const) {
      context.strokeStyle = "#fff";
      context.lineWidth = 2;
      context.beginPath(); context.moveTo(x, 0); context.lineTo(x, height); context.stroke();
      context.fillStyle = "#fff";
      context.fillRect(label === "IN" ? x : x - 34, 0, 34, 18);
      context.fillStyle = "#000";
      context.font = "12px ui-monospace, monospace";
      context.fillText(label, label === "IN" ? x + 7 : x - 29, 13);
    }
  }, [sample]);

  function sampleAt(event: PointerEvent<HTMLCanvasElement>) {
    if (!sample) return 0;
    const rect = event.currentTarget.getBoundingClientRect();
    return Math.round(Math.max(0, Math.min(1, (event.clientX - rect.left) / rect.width)) * sample.data.length);
  }

  function pointerDown(event: PointerEvent<HTMLCanvasElement>) {
    if (!sample) return;
    event.currentTarget.setPointerCapture(event.pointerId);
    const position = sampleAt(event);
    dragging.current = Math.abs(position - sample.trimStart) <= Math.abs(position - sample.trimEnd) ? "start" : "end";
    pointerMove(event);
  }

  function pointerMove(event: PointerEvent<HTMLCanvasElement>) {
    if (!sample || !dragging.current) return;
    const position = sampleAt(event);
    if (dragging.current === "start") onChange({ trimStart: Math.min(position, sample.trimEnd - 1) });
    else onChange({ trimEnd: Math.max(position, sample.trimStart + 1) });
  }

  return <canvas
    ref={canvasRef}
    className="waveform"
    width={1200}
    height={300}
    aria-label="Waveform with draggable trim boundaries"
    onPointerDown={pointerDown}
    onPointerMove={pointerMove}
    onPointerUp={() => { dragging.current = null; }}
    onPointerCancel={() => { dragging.current = null; }}
  />;
}

export default function Home() {
  const [rom, setRom] = useState<Uint8Array | null>(null);
  const [romName, setRomName] = useState("");
  const [location, setLocation] = useState<BankLocation | null>(null);
  const [samples, setSamples] = useState<SampleItem[]>([]);
  const [selectedId, setSelectedId] = useState<string | null>(null);
  const [status, setStatus] = useState<Status>({ message: "Drop an Ambient Granulator for NDS ROM to begin." });
  const [romDrag, setRomDrag] = useState(false);
  const [audioDrag, setAudioDrag] = useState(false);
  const [isPlaying, setIsPlaying] = useState(false);
  const audioContext = useRef<AudioContext | null>(null);
  const playingSource = useRef<AudioBufferSourceNode | null>(null);

  const selected = samples.find(sample => sample.id === selectedId) ?? null;
  const estimated = useMemo(() => samples.length ? estimatedBankBytes(samples) : DATA_OFFSET, [samples]);
  const capacity = location?.capacity ?? 16 * 1024 * 1024;
  const usage = Math.min(100, estimated / capacity * 100);
  const over = estimated > capacity || samples.length > MAX_ENTRIES;

  function context() {
    if (!audioContext.current) audioContext.current = new AudioContext();
    return audioContext.current;
  }

  function updateSelected(patch: Partial<SampleItem>) {
    if (!selectedId) return;
    setSamples(items => items.map(item => item.id === selectedId ? { ...item, ...patch } : item));
  }

  async function loadRom(file?: File) {
    if (!file) return;
    try {
      stopPreview();
      const bytes = new Uint8Array(await file.arrayBuffer());
      const found = locateBank(bytes);
      const decoded = decodeBank(bytes, found);
      setRom(bytes);
      setRomName(file.name);
      setLocation(found);
      setSamples(decoded);
      setSelectedId(decoded[0]?.id ?? null);
      setStatus({ message: `Loaded ${file.name}: ${decoded.length} samples, ${formatBytes(found.used)} used.`, kind: "success" });
    } catch (error) {
      setStatus({ message: error instanceof Error ? error.message : String(error), kind: "error" });
    }
  }

  async function addAudio(files: FileList | File[]) {
    const incoming = Array.from(files).filter(file => /\.(wav|aif|aiff|mp3|m4a|ogg|flac)$/i.test(file.name));
    if (!incoming.length) return;
    try {
      const added: SampleItem[] = [];
      for (const file of incoming) {
        const buffer = await context().decodeAudioData((await file.arrayBuffer()).slice(0));
        const data = new Float32Array(buffer.length);
        for (let channel = 0; channel < buffer.numberOfChannels; channel++) {
          const source = buffer.getChannelData(channel);
          for (let i = 0; i < data.length; i++) data[i] += source[i] / buffer.numberOfChannels;
        }
        added.push({
          id: crypto.randomUUID(),
          name: file.name.replace(/\.[^.]+$/, "").slice(0, 31),
          sourceRate: buffer.sampleRate,
          data,
          trimStart: 0,
          trimEnd: data.length,
          gainDb: 0,
          origin: file.name,
        });
      }
      setSamples(items => [...items, ...added].slice(0, MAX_ENTRIES));
      setSelectedId(added[0]?.id ?? selectedId);
      setStatus({ message: `Added ${added.length} sample${added.length === 1 ? "" : "s"}. Adjust trim and gain before patching.`, kind: "success" });
    } catch (error) {
      setStatus({ message: `Audio decode failed: ${error instanceof Error ? error.message : String(error)}`, kind: "error" });
    }
  }

  function stopPreview() {
    playingSource.current?.stop();
    playingSource.current = null;
    setIsPlaying(false);
  }

  function preview() {
    if (!selected) return;
    stopPreview();
    const data = resampleSample(selected);
    const ctx = context();
    const buffer = ctx.createBuffer(1, data.length, TARGET_RATE);
    buffer.copyToChannel(data, 0);
    const source = ctx.createBufferSource();
    source.buffer = buffer;
    source.connect(ctx.destination);
    source.onended = () => {
      if (playingSource.current === source) playingSource.current = null;
      setIsPlaying(false);
    };
    source.start();
    playingSource.current = source;
    setIsPlaying(true);
  }

  function removeSelected() {
    if (!selected) return;
    const index = samples.findIndex(sample => sample.id === selected.id);
    const remaining = samples.filter(sample => sample.id !== selected.id);
    setSamples(remaining);
    setSelectedId(remaining[Math.min(index, remaining.length - 1)]?.id ?? null);
  }

  function moveSelected(direction: -1 | 1) {
    if (!selected) return;
    const index = samples.findIndex(sample => sample.id === selected.id);
    const target = index + direction;
    if (target < 0 || target >= samples.length) return;
    const next = samples.slice();
    [next[index], next[target]] = [next[target], next[index]];
    setSamples(next);
  }

  function exportPatchedRom() {
    if (!rom || !location) return;
    try {
      const output = patchRom(rom, location, samples);
      const blob = new Blob([output.slice().buffer], { type: "application/octet-stream" });
      const link = document.createElement("a");
      link.href = URL.createObjectURL(blob);
      link.download = romName.replace(/\.nds$/i, "") + "-patched.nds";
      link.click();
      setTimeout(() => URL.revokeObjectURL(link.href), 1000);
      setStatus({ message: `Patched ${samples.length} samples into ${link.download}.`, kind: "success" });
    } catch (error) {
      setStatus({ message: error instanceof Error ? error.message : String(error), kind: "error" });
    }
  }

  function dropFiles(event: DragEvent, handler: (files: FileList) => void) {
    event.preventDefault();
    handler(event.dataTransfer.files);
  }

  const startMs = selected ? selected.trimStart / selected.sourceRate * 1000 : 0;
  const endMs = selected ? selected.trimEnd / selected.sourceRate * 1000 : 0;
  const preparedSamples = selected
    ? Math.max(1, Math.round((selected.trimEnd - selected.trimStart) * TARGET_RATE / selected.sourceRate))
    : 0;
  const preparedDuration = preparedSamples / TARGET_RATE;

  return <main className="app-shell">
    <header className="masthead">
      <div>
        <h1>AMBIENT GRANULATOR PATCHER</h1>
        <p>sample bank editor · everything runs locally in this browser</p>
      </div>
      <div className="format-stamp">PCM16 · MONO · {TARGET_RATE} HZ</div>
    </header>

    <section className="workflow">
      <label className={`drop-zone ${romDrag ? "armed" : ""}`} onDragOver={event => { event.preventDefault(); setRomDrag(true); }} onDragLeave={() => setRomDrag(false)} onDrop={event => { setRomDrag(false); dropFiles(event, files => loadRom(files[0])); }}>
        <input type="file" accept=".nds" onChange={event => loadRom(event.target.files?.[0])} />
        <b>1 · DROP GRANULATOR ROM</b>
        <span>{romName || "or click to choose an .nds"}</span>
      </label>
      <label className={`drop-zone ${!rom ? "disabled" : ""} ${audioDrag ? "armed" : ""}`} onDragOver={event => { event.preventDefault(); if (rom) setAudioDrag(true); }} onDragLeave={() => setAudioDrag(false)} onDrop={event => { setAudioDrag(false); if (rom) dropFiles(event, addAudio); }}>
        <input type="file" accept="audio/*,.wav,.aif,.aiff,.flac,.mp3,.m4a,.ogg" multiple disabled={!rom} onChange={event => event.target.files && addAudio(event.target.files)} />
        <b>2 · ADD AUDIO</b>
        <span>{rom ? "drop multiple files or click" : "load a ROM first"}</span>
      </label>
      <button className="export-button" disabled={!rom || over || !samples.length} onClick={exportPatchedRom}>
        3 · EXPORT PATCHED ROM
      </button>
    </section>

    <div className={`status ${status.kind ?? ""}`}>{status.message}</div>

    <section className="budget-panel">
      <div className="budget-heading"><b>BANK CAPACITY</b><span>{formatBytes(estimated)} / {formatBytes(capacity)} · {samples.length}/{MAX_ENTRIES} slots</span></div>
      <div className="budget-bar"><div className={over ? "over" : ""} style={{ width: `${usage}%` }} /></div>
    </section>

    <div className="workspace">
      <aside className="sample-pool panel">
        <div className="panel-heading"><h2>SAMPLE POOL</h2><span>{samples.length}</span></div>
        <div className="pool-list">
          {samples.map((sample, index) => <button key={sample.id} className={`pool-row ${sample.id === selectedId ? "selected" : ""}`} onClick={() => setSelectedId(sample.id)}>
            <span>{String(index + 1).padStart(2, "0")}</span>
            <span className="pool-name">{sample.name}</span>
            <span>{((sample.trimEnd - sample.trimStart) / sample.sourceRate).toFixed(2)}s</span>
          </button>)}
          {!samples.length && <p className="empty">No samples in the bank.</p>}
        </div>
        <div className="pool-actions">
          <button disabled={!selected || samples[0]?.id === selectedId} onClick={() => moveSelected(-1)}>MOVE UP</button>
          <button disabled={!selected || samples.at(-1)?.id === selectedId} onClick={() => moveSelected(1)}>MOVE DOWN</button>
          <button disabled={!selected} onClick={removeSelected}>REMOVE</button>
        </div>
      </aside>

      <section className="editor panel">
        <div className="panel-heading">
          <h2>SAMPLE EDITOR</h2>
          <div className="transport"><button disabled={!selected} onClick={preview}>PLAY</button><button disabled={!isPlaying} onClick={stopPreview}>STOP</button></div>
        </div>
        <Waveform sample={selected} onChange={updateSelected} />
        <p className="hint">Drag the IN and OUT boundaries. Grey audio is excluded; preview and export use the white region only. For reliable original-DS playback, keep each prepared sample around 64 seconds / 2 MiB or less.</p>

        <div className="editor-grid">
          <label>NAME<input value={selected?.name ?? ""} maxLength={31} disabled={!selected} onChange={event => updateSelected({ name: event.target.value })} /></label>
          <label>GAIN<input type="number" min="-48" max="18" step="0.5" value={selected?.gainDb ?? 0} disabled={!selected} onChange={event => updateSelected({ gainDb: Math.max(-48, Math.min(18, Number(event.target.value))) })} /><span className="unit">DB</span></label>
          <label>TRIM IN<input type="number" min="0" step="1" value={startMs.toFixed(1)} disabled={!selected} onChange={event => selected && updateSelected({ trimStart: Math.max(0, Math.min(selected.trimEnd - 1, Math.round(Number(event.target.value) * selected.sourceRate / 1000))) })} /><span className="unit">MS</span></label>
          <label>TRIM OUT<input type="number" min="0" step="1" value={endMs.toFixed(1)} disabled={!selected} onChange={event => selected && updateSelected({ trimEnd: Math.min(selected.data.length, Math.max(selected.trimStart + 1, Math.round(Number(event.target.value) * selected.sourceRate / 1000))) })} /><span className="unit">MS</span></label>
        </div>

        <div className="sample-stats">
          <div><span>SOURCE</span><b>{selected ? `${selected.sourceRate} HZ` : "—"}</b></div>
          <div><span>PREPARED</span><b>{selected ? `${preparedDuration.toFixed(3)} S` : "—"}</b></div>
          <div><span>PCM SIZE</span><b>{selected ? formatBytes(preparedSamples * 2) : "—"}</b></div>
          <div><span>ORIGIN</span><b>{selected?.origin ?? "—"}</b></div>
        </div>
      </section>
    </div>

    <footer>
      Compatible ROMs contain the <code>NDSGRN01</code> bank signature. Audio never leaves the device.
    </footer>
  </main>;
}
