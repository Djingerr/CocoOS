#!/usr/bin/env python3
"""Convertit une maquette .dc.html (canevas de design) en page HTML autonome, figée à un instant.

Les maquettes du micro sont animées par une ligne de temps JavaScript (state.t, en ms),
pas par des animations CSS. La page générée n'a besoin d'aucun runtime : elle pose
state.t, évalue renderVals() une fois, déroule les <sc-for> et remplit les {{trous}}.

Paramètres d'URL de la page générée :
  ?t=2500                instant de la ligne de temps, en ms (0 par défaut)
  ?niveau=fort           n'importe quelle prop déclarée dans data-props
  ?now=2026-11-02T21:47  horloge figée (facultatif)

Usage : python3 dc_to_standalone.py source.dc.html sortie.html [chemin_polices]
chemin_polices : dossier des TTF de Sora, relatif à la page générée
(par défaut : ../../../../../app/gui/console/fonts, la place des polices dans le dépôt).
"""
import html
import json
import re
import sys

FONT_CSS = """
@font-face{{font-family:'Sora';font-weight:400;font-display:block;src:url({f}/Sora-Regular.ttf) format('truetype');}}
@font-face{{font-family:'Sora';font-weight:500;font-display:block;src:url({f}/Sora-Medium.ttf) format('truetype');}}
@font-face{{font-family:'Sora';font-weight:600;font-display:block;src:url({f}/Sora-SemiBold.ttf) format('truetype');}}
@font-face{{font-family:'Sora';font-weight:700;font-display:block;src:url({f}/Sora-Bold.ttf) format('truetype');}}
"""

RUNTIME = r"""
(function(){
  const P = new URLSearchParams(location.search);
  if (P.get('now')) { const fixed = Date.parse(P.get('now')); Date.now = () => fixed; }
  window.DCLogic = class { constructor(props){ this.props = props; this.state = null; }
    setState(s){ this.state = Object.assign({}, this.state, s); } forceUpdate(){} };
})();
"""

BOOT = r"""
(function(){
  const P = new URLSearchParams(location.search);
  const props = {};
  for (const [k, spec] of Object.entries(PROPS)) {
    if (k.startsWith('$')) continue;
    props[k] = P.has(k) ? P.get(k) : spec.default;
  }
  const comp = new Component(props);
  comp.state = { t: Number(P.get('t') || 0) };
  const vals = comp.renderVals();
  const get = (scope, path) => path.split('.').reduce((o, k) => (o == null ? o : o[k]), scope);
  const fill = (text, scope) => text.replace(/\{\{\s*([\w.$]+)\s*\}\}/g, (m, p) => {
    const v = get(scope, p); return v == null ? '' : String(v); });
  let tpl = document.getElementById('tpl').innerHTML;
  tpl = tpl.replace(/<sc-for\s+list="\{\{\s*([\w.$]+)\s*\}\}"\s+as="(\w+)"[^>]*>([\s\S]*?)<\/sc-for>/g,
    (m, list, as, inner) => (get(vals, list) || []).map(item => {
      const scope = Object.assign({}, vals); scope[as] = item; return fill(inner, scope); }).join(''));
  document.getElementById('root').innerHTML = fill(tpl, vals);
  document.fonts.ready.then(() => { window.__ready = true; });
})();
"""


def convert(src_path, out_path, fonts):
    src = open(src_path, encoding="utf-8").read()
    title = re.search(r"<title>(.*?)</title>", src, re.S).group(1)
    helmet = re.search(r"<helmet>(.*?)</helmet>", src, re.S).group(1)
    helmet = re.sub(r"<link[^>]+fonts\.googleapis\.com[^>]*>", "", helmet)
    xdc = re.search(r"<x-dc>(.*?)</x-dc>", src, re.S).group(1)
    markup = re.sub(r"<helmet>.*?</helmet>", "", xdc, flags=re.S).strip()
    m = re.search(r"<script type=\"text/x-dc\"[^>]*data-props='(.*?)'>(.*?)</script>", src, re.S)
    props = json.loads(html.unescape(m.group(1)))
    logic = m.group(2)
    page = f"""<!doctype html>
<html lang="fr">
<head>
<meta charset="utf-8">
<title>{title}</title>
<style>{FONT_CSS.format(f=fonts)}</style>
{helmet}
<style>*{{transition:none!important}}</style>
</head>
<body>
<template id="tpl">{markup}</template>
<div id="root"></div>
<script>{RUNTIME}</script>
<script>const PROPS = {json.dumps(props, ensure_ascii=False)};
{logic}
{BOOT}</script>
</body>
</html>
"""
    open(out_path, "w", encoding="utf-8").write(page)


if __name__ == "__main__":
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    convert(sys.argv[1], sys.argv[2], sys.argv[3] if len(sys.argv) > 3 else "../../../../../app/gui/console/fonts")
