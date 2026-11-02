#!/usr/bin/env python3
"""Synthétise mic_off (court, descendant, sec) et mic_on (court, montant) : 48 kHz, stéréo, 16 bits,
comme le pack. Usage : make_mic_sounds.py app/gui/console/sounds"""
import math
import struct
import sys
import wave

RATE = 48000


def tone(notes, level=0.42):
    out = []
    for start_ms, length_ms, f0, f1 in notes:
        begin, count = int(start_ms * RATE / 1000), int(length_ms * RATE / 1000)
        out += [0.0] * max(0, begin + count - len(out))
        phase = 0.0
        for i in range(count):
            t = i / count
            phase += 2 * math.pi * (f0 + (f1 - f0) * t) / RATE
            attack = min(1.0, i / (0.003 * RATE))
            decay = math.exp(-5.0 * t)
            out[begin + i] += level * attack * decay * (math.sin(phase) + 0.22 * math.sin(2 * phase))
    return out


def save(path, samples):
    tail = int(0.02 * RATE)
    samples = samples + [0.0] * tail
    with wave.open(path, "wb") as out:
        out.setnchannels(2)
        out.setsampwidth(2)
        out.setframerate(RATE)
        out.writeframes(b"".join(struct.pack("<hh", *([int(max(-1, min(1, s)) * 32000)] * 2)) for s in samples))


folder = sys.argv[1]
save(folder + "/mic_off.wav", tone([(0, 60, 880, 660), (55, 90, 587, 392)]))
save(folder + "/mic_on.wav", tone([(0, 60, 587, 659), (55, 110, 880, 988)]))
