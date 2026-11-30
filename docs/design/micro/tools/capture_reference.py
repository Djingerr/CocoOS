#!/usr/bin/env python3
"""Régénère reference/html et reference/png à partir de reference/dc-source.

Chaque capture est la maquette figée à un instant de sa ligne de temps (?t=… en ms),
avec éventuellement des props (états du panneau). 1280 × 800, la définition de l'écran.

Usage (depuis docs/design/micro/) : python3 tools/capture_reference.py
Nécessite : pip install playwright && python3 -m playwright install chromium
"""
import pathlib
import subprocess
import sys

from playwright.sync_api import sync_playwright

HERE = pathlib.Path(__file__).resolve().parent.parent
SRC, HTML, PNG = HERE / "reference/dc-source", HERE / "reference/html", HERE / "reference/png"

# (maquette, nom de la capture, paramètres d'URL)
SHOTS = [
    ("MicroIle", "B1_ile_avant", "t=400"),
    ("MicroIle", "B2_ile_coupe", "t=1800"),
    ("MicroIle", "B3_ile_temoin_compact", "t=4000"),
    ("MicroIle", "B4_ile_active", "t=6200"),
    ("MicroIle", "B5_ile_apres", "t=8300"),
    ("MicroAlertes", "E_alertes", "t=0"),
    ("MicroTemoin", "F_temoins", "t=0"),
    ("MicroControle", "D1_centre_micro_active", "t=800"),
    ("MicroControle", "D2_centre_micro_coupe", "t=2600"),
    ("MicroAppuiLong", "H01_centre", "t=300"),
    ("MicroAppuiLong", "H02_appui_simple_coupe", "t=1200"),
    ("MicroAppuiLong", "H03_appui_maintenu", "t=2700"),
    ("MicroAppuiLong", "H04_panneau_ouvert", "t=3700"),
    ("MicroAppuiLong", "H05_niveau_bon", "t=5200"),
    ("MicroAppuiLong", "H06_niveau_fort", "t=6400"),
    ("MicroAppuiLong", "H07_niveau_trop_fort", "t=7600"),
    ("MicroAppuiLong", "H08_volume_baisse", "t=9400"),
    ("MicroAppuiLong", "H09_fermeture_retour_arrete", "t=10900"),
    ("MicroAppuiLong", "H10_retour_jeu", "t=13400"),
    ("MicroPanneau", "G1_panneau_bon", "t=0"),
    ("MicroPanneau", "G2_panneau_fort", "t=0&niveau=fort"),
    ("MicroPanneau", "G3_panneau_trop_fort", "t=0&niveau=trop%20fort"),
    ("MicroPanneau", "G4_panneau_trop_faible", "t=0&niveau=trop%20faible"),
    ("MicroPanneau", "G5_panneau_sans_casque", "t=0&casque=absent"),
    ("MicroPanneau", "G6_panneau_micro_coupe", "t=0&micro=coup%C3%A9"),
    ("MicroPanneau", "G7_panneau_ecoute_off_pastille_off", "t=0&retour=d%C3%A9sactiv%C3%A9&pastille=d%C3%A9sactiv%C3%A9e"),
    ("ReglagesMicro", "R1_reglages_bon", "t=1000"),
    ("ReglagesMicro", "R2_reglages_fort", "t=4000"),
    ("ReglagesMicro", "R3_reglages_trop_fort", "t=7200"),
]

fonts = sys.argv[1] if len(sys.argv) > 1 else "../../../../../app/gui/console/fonts"
HTML.mkdir(parents=True, exist_ok=True)
PNG.mkdir(parents=True, exist_ok=True)
for src in sorted(SRC.glob("*.dc.html")):
    subprocess.run([sys.executable, str(HERE / "tools/dc_to_standalone.py"), str(src),
                    str(HTML / (src.name.replace(".dc.html", ".html"))), fonts], check=True)

with sync_playwright() as p:
    browser = p.chromium.launch()
    page = browser.new_page(viewport={"width": 1280, "height": 800})
    for board, name, query in SHOTS:
        page.goto(f"{(HTML / (board + '.html')).as_uri()}?{query}")
        page.wait_for_function("window.__ready === true")
        page.wait_for_timeout(120)
        page.screenshot(path=str(PNG / f"{name}.png"))
        print(f"reference/png/{name}.png")
    browser.close()
