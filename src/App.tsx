import { useMemo, useRef, useState } from "react";
import { parseAml, type Macro } from "./lib/aml";
import { buildCml, buildGdrJson, prepareInputs, type Options } from "./lib/convert";

type Format = "cml" | "gdr.json";

interface Item {
  id: number;
  name: string;
  macro?: Macro;
  error?: string;
}

const readStorage = (key: string) => {
  try {
    return localStorage.getItem(key) ?? "";
  } catch {
    return "";
  }
};

function save(data: BlobPart, fileName: string) {
  const url = URL.createObjectURL(new Blob([data], { type: "application/octet-stream" }));
  const link = document.createElement("a");
  link.href = url;
  link.download = fileName;
  link.click();
  setTimeout(() => URL.revokeObjectURL(url), 10_000);
}

let nextId = 0;

export default function App() {
  const [items, setItems] = useState<Item[]>([]);
  const [format, setFormat] = useState<Format>("cml");
  const [author, setAuthor] = useState(() => readStorage("author"));
  const [offset, setOffset] = useState(1);
  const [cleanReleases, setClean] = useState(true);
  const [dragging, setDragging] = useState(false);
  const [failure, setFailure] = useState("");
  const fileInput = useRef<HTMLInputElement>(null);

  const options: Options = { offset, cleanReleases, author };
  const ready = items.filter((i) => i.macro);

  async function addFiles(list: FileList | null) {
    if (!list) return;
    const added = await Promise.all(
      Array.from(list).map(async (file): Promise<Item> => {
        const item = { id: nextId++, name: file.name.replace(/\.aml$/i, "") };
        try {
          return { ...item, macro: parseAml(new Uint8Array(await file.arrayBuffer())) };
        } catch (e) {
          return { ...item, error: (e as Error).message };
        }
      }),
    );
    setItems((old) => [...added, ...old]);
  }

  async function download(item: Item) {
    if (!item.macro) return;
    setFailure("");
    try {
      const { inputs } = prepareInputs(item.macro, options);
      const build = format === "cml" ? buildCml : buildGdrJson;
      const data = await build(inputs, item.macro.tps, item.name, author);
      save(data as BlobPart, `${item.name}.${format}`);
    } catch (e) {
      setFailure(`Не получилось сохранить «${item.name}»: ${(e as Error).message}`);
    }
  }

  async function downloadAll() {
    for (const item of ready) {
      await download(item);
      await new Promise((r) => setTimeout(r, 300));
    }
  }

  return (
    <main className="min-h-screen bg-slate-950 px-4 py-10 text-slate-200">
      <div className="mx-auto max-w-2xl">
        <h1 className="text-3xl font-bold text-white">
          .aml <span className="text-emerald-400">→</span> .cml
        </h1>
        <p className="mt-2 text-slate-400">
          Макросы AmelliaBot в формат xdBot для Geometry Dash. Файлы обрабатываются прямо в браузере и никуда не отправляются.
        </p>

        <div
          role="button"
          tabIndex={0}
          onClick={() => fileInput.current?.click()}
          onKeyDown={(e) => (e.key === "Enter" || e.key === " ") && fileInput.current?.click()}
          onDragOver={(e) => {
            e.preventDefault();
            setDragging(true);
          }}
          onDragLeave={() => setDragging(false)}
          onDrop={(e) => {
            e.preventDefault();
            setDragging(false);
            addFiles(e.dataTransfer.files);
          }}
          className={`mt-6 cursor-pointer rounded-2xl border-2 border-dashed p-10 text-center transition ${
            dragging ? "border-emerald-400 bg-emerald-400/10" : "border-slate-700 bg-slate-900 hover:border-slate-500"
          }`}
        >
          <p className="text-lg font-semibold text-white">Перетащи сюда .aml файлы</p>
          <p className="mt-1 text-sm text-slate-400">или нажми, чтобы выбрать (можно сразу много)</p>
          <input
            ref={fileInput}
            type="file"
            accept=".aml"
            multiple
            hidden
            onChange={(e) => {
              addFiles(e.target.files);
              e.target.value = "";
            }}
          />
        </div>

        <details className="mt-4 rounded-xl bg-slate-900 p-4">
          <summary className="cursor-pointer font-medium text-white">Настройки</summary>
          <div className="mt-4 grid gap-4 sm:grid-cols-2">
            <label className="text-sm">
              Формат на выходе
              <select
                value={format}
                onChange={(e) => setFormat(e.target.value as Format)}
                className="mt-1 w-full rounded-lg border border-slate-700 bg-slate-950 p-2"
              >
                <option value="cml">.cml</option>
                <option value="gdr.json">.gdr.json (запасной)</option>
              </select>
            </label>
            <label className="text-sm">
              Автор макроса (необязательно)
              <input
                value={author}
                onChange={(e) => {
                  setAuthor(e.target.value);
                  try {
                    localStorage.setItem("author", e.target.value);
                  } catch {
                    /* без сохранения */
                  }
                }}
                className="mt-1 w-full rounded-lg border border-slate-700 bg-slate-950 p-2"
              />
            </label>
            <label className="text-sm">
              Сдвиг кадров
              <input
                type="number"
                value={offset}
                onChange={(e) => setOffset(Math.trunc(Number(e.target.value)) || 0)}
                className="mt-1 w-full rounded-lg border border-slate-700 bg-slate-950 p-2"
              />
              <span className="mt-1 block text-xs text-slate-500">+1 совпадает с записью xdBot</span>
            </label>
            <label className="flex items-center gap-2 text-sm">
              <input type="checkbox" checked={cleanReleases} onChange={(e) => setClean(e.target.checked)} />
              Убирать лишние отпускания
            </label>
          </div>
        </details>

        {failure && <p className="mt-4 rounded-xl bg-red-950 p-4 text-red-300">{failure}</p>}

        {items.length > 0 && (
          <div className="mt-6 flex items-center justify-between">
            <button onClick={() => setItems([])} className="text-sm text-slate-400 hover:text-white">
              Очистить список
            </button>
            {ready.length > 1 && (
              <button
                onClick={downloadAll}
                className="rounded-lg bg-emerald-500 px-4 py-2 text-sm font-semibold text-slate-950 hover:bg-emerald-400"
              >
                Скачать все ({ready.length})
              </button>
            )}
          </div>
        )}

        <ul className="mt-3 space-y-3">
          {items.map((item) => (
            <Card key={item.id} item={item} options={options} format={format} onDownload={() => download(item)} />
          ))}
        </ul>
      </div>
    </main>
  );
}

function Card({ item, options, format, onDownload }: { item: Item; options: Options; format: Format; onDownload: () => void }) {
  const result = useMemo(
    () => (item.macro ? prepareInputs(item.macro, options) : null),
    [item.macro, options.offset, options.cleanReleases],
  );

  if (!item.macro || !result) {
    return (
      <li className="rounded-xl border border-red-900 bg-red-950/50 p-4">
        <p className="font-semibold text-white">{item.name}</p>
        <p className="text-sm text-red-300">{item.error}</p>
      </li>
    );
  }

  const clicks = result.inputs.filter((i) => i.down).length;

  return (
    <li className="rounded-xl bg-slate-900 p-4">
      <div className="flex items-center justify-between gap-3">
        <div className="min-w-0">
          <p className="truncate font-semibold text-white">{item.name}</p>
          <p className="text-sm text-slate-400">
            {item.macro.tps} TPS · нажатий: {clicks} · событий: {result.inputs.length}
            {result.removed > 0 && ` · убрано лишних: ${result.removed}`}
          </p>
        </div>
        <button
          onClick={onDownload}
          className="shrink-0 rounded-lg bg-emerald-500 px-4 py-2 text-sm font-semibold text-slate-950 hover:bg-emerald-400"
        >
          Скачать .{format}
        </button>
      </div>
      {result.inputs.length === 0 ? (
        <p className="mt-2 text-sm text-amber-300">В этом макросе нет нажатий.</p>
      ) : (
        <details className="mt-2 text-sm">
          <summary className="cursor-pointer text-slate-400">Показать кадры</summary>
          <div className="mt-2 max-h-56 overflow-auto rounded-lg bg-slate-950 p-3 font-mono">
            {result.inputs.slice(0, 500).map((input, i) => (
              <div key={i} className="flex gap-4">
                <span className="w-20 text-right">{input.frame}</span>
                <span className={input.down ? "text-emerald-400" : "text-slate-500"}>{input.down ? "нажал" : "отпустил"}</span>
                <span className="text-slate-500">
                  {["", "прыжок", "влево", "вправо"][input.button]}
                  {input.player2 && " · игрок 2"}
                </span>
              </div>
            ))}
            {result.inputs.length > 500 && <p className="mt-2 text-slate-500">…показаны первые 500</p>}
          </div>
        </details>
      )}
    </li>
  );
}
