#!/usr/bin/env python3
"""Porte des phases 2, 3 et 5 : écart à une capture de référence, hors fond du jeu.

Le fond des maquettes (dégradés flous en CSS) n'a rien à voir avec le code : il est ajusté sur la
référence autour de la zone étudiée, puis servi au harnais (rawBackdrop=), et l'écart n'est mesuré
que dans la zone.

  compare_panel.py fond  ref.png zone x,y,w,h [x,y,w,h…] > écrit fond.png
  compare_panel.py ecart ref.png capture.png x,y,w,h [diff.png]
"""
import sys

import numpy as np
from PIL import Image


def rect(text):
    return tuple(int(v) for v in text.split(","))


def fond(ref_path, out_path, zones):
    ref = np.asarray(Image.open(ref_path).convert("RGB"), dtype=np.float64)
    height, width, _ = ref.shape
    keep = np.ones((height, width), dtype=bool)
    for x, y, w, h in zones:
        keep[y:y + h, x:x + w] = False
    ys, xs = np.mgrid[0:height, 0:width]
    u, v = xs / width, ys / height
    terms = [u ** i * v ** j for i in range(6) for j in range(6 - i)]
    design = np.stack([t[keep] for t in terms], axis=1)
    out = np.zeros_like(ref)
    for c in range(3):
        coef, *_ = np.linalg.lstsq(design[::7], ref[keep, c][::7], rcond=None)
        out[..., c] = sum(k * t for k, t in zip(coef, terms))
    Image.fromarray(np.clip(out, 0, 255).astype(np.uint8)).save(out_path)


def ecart(ref_path, cap_path, zone, diff_path=None):
    x, y, w, h = zone
    a = np.asarray(Image.open(ref_path).convert("L"), dtype=np.float32)[y:y + h, x:x + w]
    b = np.asarray(Image.open(cap_path).convert("L"), dtype=np.float32)[y:y + h, x:x + w]
    d = np.abs(a - b)
    print(f"{d.mean():.2f}")
    if diff_path:
        Image.fromarray(np.clip(d * 4, 0, 255).astype(np.uint8)).save(diff_path)


if sys.argv[1] == "fond":
    fond(sys.argv[2], sys.argv[3], [rect(z) for z in sys.argv[4:]])
else:
    ecart(sys.argv[2], sys.argv[3], rect(sys.argv[4]), sys.argv[5] if len(sys.argv) > 5 else None)
