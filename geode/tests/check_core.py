#!/usr/bin/env python3
"""Проверка C++ ядра против эталонов от TS-реализации.

Собирает geode/tests/core_test.cpp обычным g++ (Geode/GD не нужны) и сверяет:
  - parse sample.aml / stress.aml  <-> *.expected.json
  - cmlbody                        <-> fixtures/ts_cml_body.bin (байт-в-байт)
  - cmlfile                        <-> gzip-обёртка над тем же телом + заголовок
  - gdr                            <-> fixtures/ts_gdr.json (как JSON)
  - битые файлы                    <-> сообщения об ошибках как в TS

Запуск:  python3 geode/tests/check_core.py
Эталоны ts_* пересобираются оригинальным TS так (см. src/lib/convert.ts);
fixtures/*.aml — python3 geode/tests/fixtures/make_fixtures.py
"""
import binascii
import gzip
import json
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).parent
GEODE = HERE.parent
FIX = HERE / "fixtures"

failures = []


def check(label, ok, detail=""):
    print(("OK   " if ok else "FAIL ") + label + ((" — " + detail) if detail and not ok else ""))
    if not ok:
        failures.append(label)


def build():
    exe = HERE / "core_test_bin"
    cmd = [
        "g++", "-std=c++20", "-O2", "-Wall", "-Wextra",
        "-I", str(GEODE / "src"),
        str(HERE / "core_test.cpp"),
        str(GEODE / "src/core/aml.cpp"),
        str(GEODE / "src/core/convert.cpp"),
        "-o", str(exe),
    ]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        print(r.stdout, r.stderr)
        sys.exit("g++ build failed (see above)")
    return exe


def run(exe, *args):
    return subprocess.run([str(exe), *args], capture_output=True)


def check_parse(exe, name):
    r = run(exe, "parse", str(FIX / f"{name}.aml"))
    if r.returncode != 0:
        check(f"parse {name}", False, r.stderr.decode()[:300])
        return
    lines = r.stdout.decode().strip().splitlines()
    head, rows = lines[0], lines[1:]
    kv = dict(p.split("=", 1) for p in head.split())
    exp = json.loads((FIX / f"{name}.expected.json").read_text())
    ok_tps = abs(float(kv["tps"]) - exp["tps"]) <= 1e-9 * max(1.0, abs(exp["tps"]))
    ok_seed = int(kv["seed"]) == exp["seed"]
    got_inputs = []
    for row in rows:
        f, b, d, p = row.split(",")
        got_inputs.append({"frame": int(f), "button": int(b), "down": d == "1", "player2": p == "1"})
    ok_inputs = got_inputs == exp["inputs"] and int(kv["count"]) == len(exp["inputs"])
    check(f"parse {name} (tps/seed/inputs, {len(exp['inputs'])} событий)",
          ok_tps and ok_seed and ok_inputs,
          f"tps_ok={ok_tps} seed_ok={ok_seed} inputs_ok={ok_inputs}")


def check_cml_body(exe):
    expected = (FIX / "ts_cml_body.bin").read_bytes()
    r = run(exe, "cmlbody")
    check("cml body == TS (байт-в-байт)", r.returncode == 0 and r.stdout == expected,
          f"len got={len(r.stdout)} exp={len(expected)}")


def check_cml_file(exe):
    expected_body = (FIX / "ts_cml_body.bin").read_bytes()
    r = run(exe, "cmlfile")
    if r.returncode != 0:
        check("cml file", False, r.stderr.decode()[:300])
        return
    data = r.stdout
    ok_magic = data[:5] == bytes([0xD7, 0x8A, 0x3E, 0x91, 7])
    # заголовок: unsigned LEB128 длины тела
    size, pos = 0, 5
    shift = 0
    while True:
        b = data[pos]
        pos += 1
        size |= (b & 0x7F) << shift
        shift += 7
        if b < 0x80:
            break
    ok_size = size == len(expected_body)
    try:
        body = gzip.decompress(data[pos:])
        ok_gzip = body == expected_body and data[pos:pos + 2] == b"\x1f\x8b"
    except Exception as e:  # noqa: BLE001
        ok_gzip = False
        print("   gzip error:", e)
    check("cml file (magic + длина + gzip(stored) → то же тело)", ok_magic and ok_size and ok_gzip,
          f"magic={ok_magic} size={ok_size} gzip={ok_gzip}")


def check_gdr(exe):
    expected = json.loads((FIX / "ts_gdr.json").read_text())
    r = run(exe, "gdr")
    if r.returncode != 0:
        check("gdr json", False, r.stderr.decode()[:300])
        return
    got = json.loads(r.stdout.decode())
    check("gdr json == TS (как JSON)", got == expected)


def check_errors(exe):
    good = bytearray((FIX / "sample.aml").read_bytes())

    def with_crc(payload):
        return payload + struct.pack("<I", binascii.crc32(bytes(payload)) & 0xFFFFFFFF)

    cases = {}
    bad_magic = bytearray(good)
    bad_magic[0] = 0x58
    cases["bad magic"] = (with_crc(bytes(bad_magic[:-4])), "нет подписи")
    bad_ver = bytearray(good)
    bad_ver[3] = 2
    cases["bad version"] = (with_crc(bytes(bad_ver[:-4])), "Версия AML 2")
    corrupted = bytearray(good)
    corrupted[-6] ^= 0xFF
    cases["bad crc"] = (bytes(corrupted), "контрольная сумма")

    for label, (payload, needle) in cases.items():
        with tempfile.NamedTemporaryFile(suffix=".aml", delete=False) as tf:
            tf.write(payload)
            path = tf.name
        r = run(exe, "parse", path)
        ok = r.returncode != 0 and needle in r.stderr.decode()
        check(f"error case: {label}", ok, r.stderr.decode().strip()[:200])


def main():
    exe = build()
    check_parse(exe, "sample")
    check_parse(exe, "stress")
    check_cml_body(exe)
    check_cml_file(exe)
    check_gdr(exe)
    check_errors(exe)
    exe.unlink(missing_ok=True)
    if failures:
        print(f"\n{len(failures)} FAILURES:", failures)
        sys.exit(1)
    print("\nAll core checks passed.")


if __name__ == "__main__":
    main()
