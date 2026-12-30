# AML → CML Converter (Geode mod)

Мод-конвертер макросов AmelliaBot (`.aml`) в формат xdBot (`.cml` / `.gdr.json`)
для **GD 2.2091**, **Geode 6.1.0**. Веб-версия конвертера лежит в корне репозитория
и этим модом не затрагивается.

## Как пользоваться (задумка MVP)

1. Кидаешь `.aml` файлы в `<save dir мода>/aml/` (путь виден в попапе конвертера
   и в логе при загрузке мода; на Windows это примерно
   `%LOCALAPPDATA%\GeometryDash\geode\config\ditebyou.aml-to-cml\aml\`).
2. В главном меню жмёшь кнопку **AML to CML** (слева внизу).
3. **Convert** рядом с файлом или **Convert All** — результат в `<save dir>/output/`.

Настройки мода (Geode → Mods → AML to CML → Settings): сдвиг кадров (+1 как в
вебе), чистка висячих отпусканий, автор макроса, формат на выходе (.cml включён,
.gdr.json выключен по умолчанию).

## Сборка

```bash
geode sdk install        # один раз, SDK 6.1.0
cd geode
geode build              # или cmake -B build && cmake --build build
```

Готовый `ditebyou.aml-to-cml.geode` падает в `build/` (с профилем CLI сам
устанавливается в игру).

## Структура

- `src/core/` — чистое C++ ядро без Geode: парсер AML (range-декодер,
  порт `src/lib/aml.ts`) и писатель CML/GDR (порт `src/lib/convert.ts`).
  gzip для `.cml` пишется stored-блоками DEFLATE без zlib.
- `src/ui/ConverterPopup.*` — попап со списком файлов из папки `aml/`.
- `src/main.cpp` — кнопка в главном меню + создание папок при загрузке.
- `mod.json` — метаданные и настройки мода (SettingV3).

## Тесты ядра (без GD и Geode)

```bash
python3 geode/tests/check_core.py
```

Собирает `tests/core_test.cpp` обычным g++ и сверяет C++ ядро с эталонами от
TS-реализации: парсинг фикстурных макросов (`tests/fixtures/*.aml`, генерируются
`make_fixtures.py`), тело `.cml` байт-в-байт, gzip-обёртка, `.gdr.json` и
сообщения об ошибках.

## Открытые вопросы / варианты развития

- В `.cml` пишется `gameVersion = 2.2081` (как в веб-версии). Для GD 2.2091
  стоит подтвердить по установленной версии xdBot, надо ли поднять до 2.2091.
- Нужен `logo.png` для карточки мода.
- Варианты функционала — см. обсуждение в задаче: авто-конверт при загрузке,
  нативный файловый диалог Windows, проигрывание макросов в игре без xdBot.
