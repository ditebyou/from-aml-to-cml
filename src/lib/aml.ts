// Чтение макросов AmelliaBot (.aml, версия 3).
// Заголовок: "AML" 03 | режим TPS | TPS | seed | число событий | range coder | CRC32

export interface MacroInput {
  frame: number;
  button: number; // 1 — прыжок, 2 — влево, 3 — вправо
  down: boolean;
  player2: boolean;
}

export interface Macro {
  tps: number;
  seed: bigint;
  inputs: MacroInput[];
}

const MAX_INPUTS = 2_000_000;

function crc32(data: Uint8Array): number {
  let crc = 0xffffffff;
  for (let i = 0; i < data.length; i++) {
    crc ^= data[i];
    for (let k = 0; k < 8; k++) crc = (crc >>> 1) ^ (0xedb88320 & -(crc & 1));
  }
  return (crc ^ 0xffffffff) >>> 0;
}

export function parseAml(data: Uint8Array): Macro {
  if (data.length < 8 || data[0] !== 0x41 || data[1] !== 0x4d || data[2] !== 0x4c) {
    throw new Error("Это не AML-макрос: в начале файла нет подписи «AML».");
  }
  if (data[3] !== 3) {
    throw new Error(`Версия AML ${data[3]} не поддерживается (нужна 3). Перезапиши макрос в свежем AmelliaBot.`);
  }
  const end = data.length - 4;
  const view = new DataView(data.buffer, data.byteOffset, data.byteLength);
  if (crc32(data.subarray(0, end)) !== view.getUint32(end, true)) {
    throw new Error("Файл повреждён или обрезан: не сходится контрольная сумма.");
  }

  let pos = 4;
  const byte = () => (pos < end ? data[pos++] : (pos++, 0));
  const varint = () => {
    let value = 0n;
    for (let shift = 0n; shift < 70n; shift += 7n) {
      const b = byte();
      value |= BigInt(b & 0x7f) << shift;
      if (b < 0x80) return value;
    }
    throw new Error("Файл повреждён: слишком длинное число.");
  };

  let tps: number;
  if (byte() === 1) {
    tps = Number(varint());
  } else {
    tps = view.getFloat64(pos, true);
    pos += 8;
  }
  const seed = varint();
  const count = Number(varint());
  if (count > MAX_INPUTS) throw new Error("Файл повреждён: неправдоподобно много нажатий.");

  // ---- range decoder (как в LZMA) ----
  let code = 0;
  let range = 0xffffffff;
  for (let i = 0; i < 5; i++) code = (code * 256 + byte()) >>> 0;

  const normalize = () => {
    while (range < 0x1000000) {
      range = (range * 256) >>> 0;
      code = (code * 256 + byte()) >>> 0;
    }
  };

  // адаптивные вероятности: [p (12 бит), счётчик]
  const models = new Map<string, [number, number]>();
  const bit = (key: string): number => {
    let m = models.get(key);
    if (!m) models.set(key, (m = [2048, 0]));
    const [p, n] = m;
    const bound = (range >>> 12) * p;
    let result: number;
    if (code < bound) {
      range = bound;
      result = 0;
      m[0] = p + Math.floor((4096 - p) / (n + 2));
    } else {
      code -= bound;
      range -= bound;
      result = 1;
      m[0] = p - Math.floor(p / (n + 2));
    }
    m[1] = Math.min(n + 1, 30);
    normalize();
    return result;
  };
  const direct = (bits: number) => {
    let value = 0;
    for (let i = 0; i < bits; i++) {
      range >>>= 1;
      let b = 0;
      if (code >= range) {
        code -= range;
        b = 1;
      }
      value = value * 2 + b;
      normalize();
    }
    return value;
  };
  const tree = (key: string, bits: number) => {
    let node = 1;
    for (let i = 0; i < bits; i++) node = node * 2 + bit(`${key}:${node}`);
    return node - (1 << bits);
  };

  const inputs: MacroInput[] = [];
  let frame = 0;
  let lastPlayer = 0;
  const lastButton = [0, 0];
  const lastDown: number[] = [];

  for (let i = 0; i < count; i++) {
    const player = bit(`p${lastPlayer}`);
    const button = tree(`b${lastButton[player]}`, 2) + 1;
    if (button > 3) throw new Error("Файл повреждён: неизвестная кнопка.");
    const ctx = 3 * player + button - 1;
    const down = bit(`d${ctx}`) ^ (lastDown[ctx] ?? 0);
    const group = ctx + 6 * down;
    const length = tree(`L${group}`, 6);
    if (length > 40) throw new Error("Файл повреждён: слишком большой интервал.");

    let delta = 0;
    if (length > 0) {
      const modelled = Math.min(2, length - 1);
      const top = modelled ? tree(`m${group}_${length}`, modelled) : 0;
      const rest = length - 1 - modelled;
      delta = ((1 << modelled) | top) * 2 ** rest + direct(rest);
    }
    frame += delta;
    inputs.push({ frame, button, down: down === 1, player2: player === 1 });
    lastPlayer = player;
    lastButton[player] = button;
    lastDown[ctx] = down;
  }

  return { tps, seed, inputs };
}
