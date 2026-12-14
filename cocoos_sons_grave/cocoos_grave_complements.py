# Sons de CocoOS absents du pack « Mat C Grave », dans la même recette (outils de
# cocoos_grave.py : g, gch, gl, thump, room, finish). Écrit dans sons/, à côté du pack, et
# résumé dans COMPLEMENTS.md. Les boucles (pc_connexion_boucle, amb_*) se raccordent sans
# couture : la traîne de la fin est repliée sur le début.
#   python3 cocoos_grave_complements.py
import os
os.chdir(os.path.dirname(os.path.abspath(__file__)))
exec(open('cocoos_grave.py').read().split('L={')[0])   # outils de la version grave (sans rien générer)

# nom : (déclencheur, événements, crête dB, durée maximale en s ou None)
C = {
'nav_favori_ajout': ('X : jeu épinglé en favori',
    [(0, thump(150, .015), .6), (0, g(69, .03), .7), (.06, g(74, .04), .8), (.12, g(78, .08), 1)], -12, None),
'nav_favori_retrait': ('X : jeu retiré des favoris',
    [(0, thump(140, .015), .6), (0, g(74, .03), .8), (.07, g(66, .06), .9)], -13, None),
'reg_maintien_charge': ('A maintenu (action destructive) : monte pendant 0,9 s, coupé au relâché',
    [(0, gl(57, 74, .6, .08, .45), 1)], -16, 1.0),
'reg_maintien_valide': ('Appui maintenu allé au bout',
    [(0, thump(110, .025), .8), (.02, gch([62, 69, 74], .08, .008, strum=.015), 1)], -11, None),
'pc_reveil_envoye': ('Demande de réveil envoyée au PC',
    [(0, g(62, .04), .7), (.15, g(69, .05), .8), (.3, g(74, .09), .6)], -13, None),
'pc_en_ligne': ('Le PC répond (réveillé, retrouvé)',
    [(0, thump(120, .02), .6), (.03, gch([62, 66, 69], .1, .01, strum=.04), 1)], -12, None),
'pc_injoignable': ('Le PC ne répond pas',
    [(0, gl(62, 55, .08, .01), 1), (.16, g(50, .08), .7)], -12, None),
'pc_appairage_reussi': ('Console liée au PC (son signature)',
    [(0, thump(70, .05), .8), (.05, gch([50, 57, 62, 66, 69], .25, .05, strum=.05), .8)], -10, 2.0),
'sys_bibliotheque_prete': ('Bibliothèque chargée, l accueil apparaît',
    [(0, gch([62, 69, 74], .12, .03, strum=.06), 1)], -13, None),
}

# Boucles : (déclencheur, durée, événements, crête dB)
def pad(ms, at, dec=2.2, att=1.4):
    return [(at, gch(ms, dec, att, strum=.08), .9)]
LOOPS = {
'pc_connexion_boucle': ('Connexion au PC en cours (en boucle)', 4.8,
    [(t, g(62, .05, .02), .8) for t in (0, 2.4)] + [(t, g(69, .04, .02), .5) for t in (1.2, 3.6)], -20),
'amb_appairage': ('Ambiance de la première configuration (en boucle)', 32.0,
    pad([50, 57, 62, 66], 0) + pad([47, 54, 59, 62], 8) + pad([43, 50, 55, 59], 16) + pad([45, 52, 57, 61], 24), -20),
'amb_veille': ('Ambiance de l écran de veille (en boucle)', 48.0,
    pad([38, 50, 57, 62], 0, 3.5, 3) + pad([35, 47, 54, 59], 12, 3.5, 3)
    + pad([31, 43, 50, 55], 24, 3.5, 3) + pad([33, 45, 52, 57], 36, 3.5, 3), -22),
}

def loop(events, duration, peak):
    y = mix(events)
    s = room(lp(y, 900), .3, 2.5)
    n = int(duration * SR)
    out = s[:n].copy()
    tail = s[n:]
    while len(tail):                 # la traîne revient au début : aucune couture à la reprise
        k = min(len(tail), n); out[:k] += tail[:k]; tail = tail[k:]
    return out * (10 ** (peak / 20) / np.abs(out).max())

def save(p, s):                       # (celle de cocoos_grave.py, définie après son catalogue)
    with wave.open(p, 'wb') as w:
        w.setnchannels(2); w.setsampwidth(2); w.setframerate(SR)
        w.writeframes((np.clip(s, -1, 1) * 32767).astype('<i2').tobytes())

os.makedirs('sons', exist_ok=True)
rows = []
for k, (trig, ev, pk, cap) in C.items():
    s = finish(mix(ev), pk, .05, .22, 900)
    if cap and len(s) > int(cap * SR):
        s = s[:int(cap * SR)].copy(); F = int(.15 * SR); s[-F:] *= (np.linspace(1, 0, F) ** 2)[:, None]
    assert np.isfinite(s).all(); save(f'sons/{k}.wav', s)
    rows.append(f'| `{k}.wav` | {trig} | {len(s)/SR:.2f} s | {pk} dBFS |')
for k, (trig, d, ev, pk) in LOOPS.items():
    s = loop(ev, d, pk)
    assert np.isfinite(s).all(); save(f'sons/{k}.wav', s)
    rows.append(f'| `{k}.wav` | {trig} | {len(s)/SR:.2f} s | {pk} dBFS |')
md = ("# CocoOS : sons complémentaires, style Mat C Grave\n\nCe que la console joue et que le pack "
      "n'avait pas (cocoos_grave_complements.py). 48 kHz, stéréo, 16 bits.\n\n"
      "| Fichier | Déclencheur | Durée | Crête |\n|---|---|---|---|\n" + "\n".join(rows) + "\n")
open('COMPLEMENTS.md', 'w').write(md)
print(md)
