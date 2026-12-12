#!/usr/bin/env python3
"""Régénère reference/html et reference/png à partir de reference/dc-source.

Les captures montrent des ÉTATS posés (transitions CSS désactivées), pas des images
intermédiaires : les durées et ressorts sont dans SPEC.md §4.
Usage (depuis docs/design/mixer/) : python3 tools/capture_reference.py
Nécessite : pip install playwright && python3 -m playwright install chromium
"""
import pathlib
import subprocess
import sys

from playwright.sync_api import sync_playwright

HERE = pathlib.Path(__file__).resolve().parent.parent
SRC, HTML, PNG = HERE / "reference/dc-source", HERE / "reference/html", HERE / "reference/png"

SHOTS = [
    ("TransitionPlongee", "P1_centre_de_controle", "t=300"),
    ("TransitionPlongee", "P2_appui_maintenu", "t=900"),
    ("TransitionPlongee", "P3_mixeur_focus_console", "t=1500"),
    ("TransitionPlongee", "P4_focus_application", "t=2600"),
    ("TransitionPlongee", "P5_volume_baisse", "t=3400"),
    ("MixeurFaders", "F1_appli_coupee_en_focus", "focus=Spotify&coupe=Spotify"),
    ("MixeurFaders", "F2_focus_console_casque", "focus=Console&sortie=casque"),
]

fonts = sys.argv[1] if len(sys.argv) > 1 else "../../../../../app/gui/console/fonts"
for src in sorted(SRC.glob("*.dc.html")):
    subprocess.run([sys.executable, str(HERE / "tools/dc_to_standalone.py"), str(src),
                    str(HTML / (src.name.replace(".dc.html", ".html"))), fonts], check=True)

with sync_playwright() as p:
    browser = p.chromium.launch()
    page = browser.new_page(viewport={"width": 1280, "height": 800})
    for board, name, query in SHOTS:
        page.goto(f"{(HTML / (board + '.html')).as_uri()}?{query}")
        page.wait_for_function("window.__ready === true")
        page.wait_for_timeout(150)
        page.screenshot(path=str(PNG / f"{name}.png"))
        print(f"reference/png/{name}.png")
    browser.close()
