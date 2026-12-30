import type { Macro, MacroInput } from "./aml";

export interface Options {
  offset: number; // сдвиг кадров: xdBot считает на 1 больше, чем AmelliaBot
  cleanReleases: boolean;
  author: string;
}

export function prepareInputs(macro: Macro, opts: Options) {
  const held = new Set<string>();
  const inputs: MacroInput[] = [];
  let removed = 0;
  for (const input of macro.inputs) {
    const key = `${input.player2}-${input.button}`;
    // отпускание кнопки, которую никто не нажимал (рестарт, конец записи)
    if (opts.cleanReleases && !input.down && !held.has(key)) {
      removed++;
      continue;
    }
    if (input.down) held.add(key);
    else held.delete(key);
    inputs.push({ ...input, frame: Math.max(0, input.frame + opts.offset) });
  }
  return { inputs, removed };
}

// ---------- .cml версии 7 (xdBot Nako) ----------

class BitWriter {
  private out: number[] = [];
  private acc = 0;
  private count = 0;

  bit(value: number | boolean) {
    this.acc = (this.acc << 1) | (value ? 1 : 0);
    if (++this.count === 8) {
      this.out.push(this.acc);
      this.acc = 0;
      this.count = 0;
    }
  }
  bits(value: number, count: number) {
    for (let i = count - 1; i >= 0; i--) this.bit(Math.floor(value / 2 ** i) % 2);
  }
  float(value: number) {
    const buf = new DataView(new ArrayBuffer(4));
    buf.setFloat32(0, value);
    this.bits(buf.getUint32(0), 32);
  }
  uint(value: number) {
    do {
      const low = value % 128;
      value = Math.floor(value / 128);
      this.bit(value > 0);
      this.bits(low, 7);
    } while (value > 0);
  }
  int(value: number) {
    this.uint(value >= 0 ? value * 2 : -value * 2 - 1);
  }
  text(value: string) {
    const bytes = new TextEncoder().encode(value);
    this.uint(bytes.length);
    bytes.forEach((b, i) => this.bits(b ^ ((i * 0x3d + 0xa7 + (i >> 1) * 0x11) & 0xff), 8));
  }
  finish() {
    const out = [...this.out];
    if (this.count) out.push((this.acc << (8 - this.count)) & 0xff);
    return new Uint8Array(out);
  }
}

const SUBTICK = 1_000_000;
const GAME_VERSION = 2.2081;

export function buildCmlBody(inputs: MacroInput[], tps: number, name: string, author: string) {
  const lastFrame = inputs.length ? inputs[inputs.length - 1].frame : 0;
  const w = new BitWriter();
  w.text(author);
  w.text(""); // описание
  w.float(lastFrame / tps); // длительность
  w.float(GAME_VERSION);
  w.float(1); // версия макроса
  w.float(tps);
  w.int(0);
  w.int(0);
  w.bit(0);
  w.int(lastFrame);
  w.text("xdBot");
  w.text("v2.7-Nako");
  w.uint(0); // seed
  w.text(name);

  w.uint(inputs.length);
  let previous = 0;
  for (const input of inputs) {
    const subtick = input.frame * SUBTICK;
    const delta = subtick - previous;
    previous = subtick;
    if (delta === SUBTICK) w.bit(1);
    else {
      w.bit(0);
      w.int(delta);
    }
    w.bits((input.button << 2) | (input.player2 ? 2 : 0) | (input.down ? 1 : 0), 8);
  }
  w.uint(0); // frame fixes нет
  return w.finish();
}

export async function buildCml(inputs: MacroInput[], tps: number, name: string, author: string) {
  const body = buildCmlBody(inputs, tps, name, author);
  const stream = new Blob([body as BlobPart]).stream().pipeThrough(new CompressionStream("gzip"));
  const gzip = new Uint8Array(await new Response(stream).arrayBuffer());

  const header = [0xd7, 0x8a, 0x3e, 0x91, 7];
  let size = body.length;
  while (size >= 128) {
    header.push((size % 128) | 128);
    size = Math.floor(size / 128);
  }
  header.push(size);

  const file = new Uint8Array(header.length + gzip.length);
  file.set(header);
  file.set(gzip, header.length);
  return file;
}

// ---------- запасной вариант: .gdr.json ----------

export function buildGdrJson(inputs: MacroInput[], tps: number, name: string, author: string) {
  const lastFrame = inputs.length ? inputs[inputs.length - 1].frame : 0;
  return JSON.stringify({
    author,
    bot: { name: "xdBot", version: "v2.7-Nako" },
    coins: 0,
    description: "",
    duration: lastFrame / tps,
    framerate: tps,
    gameVersion: GAME_VERSION,
    inputs: inputs.map((i) => ({ "2p": i.player2, btn: i.button, down: i.down, frame: i.frame, subframe: 0 })),
    lastRecordedFrame: lastFrame,
    ldm: false,
    level: { id: 0, name },
    seed: 0,
    version: 1.0,
  });
}
