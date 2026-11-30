#!/usr/bin/env python3
"""Porte 3 : écart de l'île, des alertes et des témoins (B, E, F) à leurs maquettes.

Les alertes E et les témoins F sont planches : la capture de référence est décalée pour amener
l'élément à sa place à l'écran. Le fond est ajusté hors des éléments, comme compare_panel.py.

  measure_islands.py <shot> <dossier de sortie>
"""
import pathlib
import subprocess
import sys

import numpy as np
from PIL import Image

HERE = pathlib.Path(__file__).resolve().parent
REF = HERE.parent / "reference/png"
HARNESS = HERE.parent.parent.parent / "ui/ambiant/harness"


# nom, référence, boîte de l'élément dans la référence, boîte à l'écran, zones hors du fond, options
ITEMS = [
    ("B2", "B2_ile_coupe", (439, 22, 402, 66), (439, 22, 402, 66), [(420, 10, 440, 110), (1090, 720, 170, 60)], ["island=off"]),
    ("B4", "B4_ile_active", (439, 22, 402, 66), (439, 22, 402, 66), [(420, 10, 440, 110), (1090, 720, 170, 60)], ["island=on"]),
    ("E_voix", "E_alertes", (640, 171, 486, 66), (397, 22, 486, 66), 1200, ["island=voice"]),
    ("E_casque", "E_alertes", (640, 298, 438, 66), (421, 22, 438, 66), 1200, ["island=casque"]),
    ("E_echec", "E_alertes", (640, 425, 460, 66), (410, 22, 460, 66), 1200, ["island=failed"]),
    ("E_retabli", "E_alertes", (640, 552, 343, 66), (468, 22, 343, 66), 1200, ["island=back"]),
    ("F_pastille", "F_temoins", (84, 106, 34, 34), (20, 18, 34, 34), 200, ["micBadge=1"]),
    ("F_rappel", "F_temoins", (239, 482, 210, 42), (535, 22, 210, 42), 560, ["reminder=1"]),
]


def fit(ref, zones):
    height, width, _ = ref.shape
    keep = np.ones((height, width), dtype=bool)
    for x, y, w, h in zones:
        keep[y:y + h, x:x + w] = False
    ys, xs = np.mgrid[0:height, 0:width]
    u, v = xs / width, ys / height
    terms = [u ** i * v ** j for i in range(7) for j in range(7 - i)]
    design = np.stack([t[keep] for t in terms], axis=1)
    out = np.zeros_like(ref)
    for c in range(3):
        coef, *_ = np.linalg.lstsq(design[::7], ref[keep, c][::7], rcond=None)
        out[..., c] = sum(k * t for k, t in zip(coef, terms))
    return np.clip(out, 0, 255)


def background(ref, zones):
    # Un entier : la colonne de référence, recopiée (fonds que le polynôme ne suit pas).
    if isinstance(zones, int):
        return np.repeat(ref[:, zones:zones + 1], ref.shape[1], axis=1)
    return fit(ref, zones)


def main(shot, out):
    worst = 0
    for name, ref_name, src, dst, zones, options in ITEMS:
        ref = np.asarray(Image.open(REF / f"{ref_name}.png").convert("RGB"), dtype=np.float64)
        shift = (dst[1] - src[1], dst[0] - src[0])
        back = np.roll(background(ref, zones), shift, axis=(0, 1))
        game = out / f"game_{name}.png"
        Image.fromarray(back.astype(np.uint8)).save(game)
        capture = out / f"{name}.png"
        subprocess.run([shot, str(capture), "page=overlay", f"game={game}", *options],
                       cwd=HARNESS, check=True, env={"QT_QPA_PLATFORM": "offscreen"})
        moved = np.roll(ref, shift, axis=(0, 1))
        x, y, w, h = dst
        a = np.asarray(Image.fromarray(moved.astype(np.uint8)).convert("L"), dtype=np.float32)[y:y + h, x:x + w]
        whole = np.asarray(Image.open(capture).convert("L"), dtype=np.float32)
        # La planche place l'élément au pixel entier ; centré à l'écran, il peut tomber à ±1 px.
        b, d = min(((c, np.abs(a - c)) for c in (whole[y:y + h, x + k:x + w + k] for k in (-1, 0, 1))),
                   key=lambda pair: pair[1].mean())
        Image.fromarray(np.clip(d * 4, 0, 255).astype(np.uint8)).save(out / f"{name}_diff.png")
        side = np.concatenate([a, b], axis=0).astype(np.uint8)
        Image.fromarray(side).resize((side.shape[1] * 2, side.shape[0] * 2)).save(out / f"{name}_side.png")
        worst = max(worst, d.mean())
        print(f"{name} {d.mean():.2f}")
    print(f"pire {worst:.2f}")


main(str(pathlib.Path(sys.argv[1]).resolve()), pathlib.Path(sys.argv[2]).resolve())
