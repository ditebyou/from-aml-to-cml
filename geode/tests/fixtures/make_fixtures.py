#!/usr/bin/env python3
"""Генератор тестовых .aml макросов (энкодер, обратный декодеру в src/lib/aml.ts).

Пишет sample.aml / stress.aml и рядом *.expected.json с тем, что должен
вернуть парсер. Перегенерировать: python3 make_fixtures.py
"""
import binascii
import json
import struct
from pathlib import Path

HERE = Path(__file__).parent


class RangeEncoder:
    """Зеркало range-декодера из aml.ts (LZMA-стиль, адаптивные вероятности)."""

    def __init__(self):
        self.out = bytearray()
        self.low = 0
        self.range = 0xFFFFFFFF
        self.cache = 0
        self.cache_size = 1
        self.models = {}

    def _shift_low(self):
        if self.low < 0xFF000000 or (self.low >> 32) != 0:
            temp = self.cache
            while True:
                self.out.append((temp + (self.low >> 32)) & 0xFF)
                temp = 0xFF
                self.cache_size -= 1
                if self.cache_size == 0:
                    break
            self.cache = (self.low >> 24) & 0xFF
        self.cache_size += 1
        self.low = ((self.low & 0xFFFFFF) << 8) & 0xFFFFFFFF

    def _normalize(self):
        while self.range < 0x1000000:
            self.range = (self.range << 8) & 0xFFFFFFFF
            self._shift_low()

    def bit(self, key, b):
        m = self.models.get(key)
        if m is None:
            m = self.models[key] = [2048, 0]
        p, n = m
        bound = (self.range >> 12) * p
        if b == 0:
            self.range = bound
            m[0] = p + (4096 - p) // (n + 2)
        else:
            self.low += bound
            self.range -= bound
            m[0] = p - (p // (n + 2))
        m[1] = min(n + 1, 30)
        self._normalize()

    def direct(self, value, bits):
        for i in range(bits - 1, -1, -1):
            self.range >>= 1
            if (value >> i) & 1:
                self.low += self.range
            self._normalize()

    def tree(self, key, value, bits):
        node = 1
        for i in range(bits - 1, -1, -1):
            b = (value >> i) & 1
            self.bit(f"{key}:{node}", b)
            node = node * 2 + b

    def flush(self):
        for _ in range(5):
            self._shift_low()


def varint(v):
    out = bytearray()
    while True:
        b = v & 0x7F
        v >>= 7
        if v:
            out.append(b | 0x80)
        else:
            out.append(b)
            return bytes(out)


def encode_file(inputs, tps, tps_as_float, seed):
    enc = RangeEncoder()
    last_player = 0
    last_button = [0, 0]
    last_down = {}
    frame = 0
    for inp in inputs:
        player = 1 if inp["player2"] else 0
        button = inp["button"]
        down = 1 if inp["down"] else 0
        delta = inp["frame"] - frame
        frame = inp["frame"]
        assert delta >= 0
        enc.bit(f"p{last_player}", player)
        enc.tree(f"b{last_button[player]}", button - 1, 2)
        ctx = 3 * player + button - 1
        enc.bit(f"d{ctx}", down ^ last_down.get(ctx, 0))
        group = ctx + 6 * down
        length = 0 if delta == 0 else delta.bit_length()
        assert length <= 40, "delta too large for AML length field"
        enc.tree(f"L{group}", length, 6)
        if length > 0:
            modelled = min(2, length - 1)
            rest = length - 1 - modelled
            top = (delta >> rest) - (1 << modelled)
            if modelled:
                enc.tree(f"m{group}_{length}", top, modelled)
            if rest:
                enc.direct(delta & ((1 << rest) - 1), rest)
        last_player = player
        last_button[player] = button
        last_down[ctx] = down
    enc.flush()

    body = bytearray(b"AML\x03")
    if tps_as_float:
        body += b"\x00" + struct.pack("<d", tps)
    else:
        body += b"\x01" + varint(int(tps))
    body += varint(seed)
    body += varint(len(inputs))
    body += enc.out
    crc = binascii.crc32(bytes(body)) & 0xFFFFFFFF
    body += struct.pack("<I", crc)
    return bytes(body)


def save(name, inputs, tps, tps_as_float, seed):
    data = encode_file(inputs, tps, tps_as_float, seed)
    (HERE / f"{name}.aml").write_bytes(data)
    expected = {"tps": tps, "seed": seed, "inputs": inputs}
    (HERE / f"{name}.expected.json").write_text(
        json.dumps(expected, indent=1), encoding="utf-8"
    )
    print(f"{name}.aml: {len(data)} bytes, {len(inputs)} inputs, tps={tps}")


def main():
    sample = [
        {"frame": 0, "button": 1, "down": True, "player2": False},
        {"frame": 10, "button": 1, "down": False, "player2": False},
        {"frame": 11, "button": 1, "down": True, "player2": False},
        {"frame": 11, "button": 1, "down": False, "player2": False},
        {"frame": 25, "button": 3, "down": True, "player2": False},
        {"frame": 40, "button": 3, "down": False, "player2": False},
        {"frame": 41, "button": 2, "down": True, "player2": True},
        {"frame": 100, "button": 2, "down": False, "player2": True},
        {"frame": 999, "button": 1, "down": True, "player2": True},
        {"frame": 100000, "button": 1, "down": False, "player2": True},
        {"frame": 100001, "button": 1, "down": True, "player2": False},
    ]
    save("sample", sample, tps=240, tps_as_float=False, seed=123456789)

    # Стресс: детерминированный псевдослучайный макрос, float-режим TPS.
    state = 42

    def rnd(mod):
        nonlocal state
        state = (state * 1103515245 + 12345) & 0x7FFFFFFF
        return state % mod

    deltas = [0, 0, 1, 1, 1, 1, 2, 3, 5, 9, 17, 60, 250, 7000, 123456]
    stress = []
    frame = 5
    for _ in range(3000):
        frame += deltas[rnd(len(deltas))]
        stress.append(
            {
                "frame": frame,
                "button": 1 + rnd(3),
                "down": rnd(2) == 0,
                "player2": rnd(5) == 0,
            }
        )
    save("stress", stress, tps=239.94, tps_as_float=True, seed=9876543210123456789)


if __name__ == "__main__":
    main()
