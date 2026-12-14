#!/usr/bin/env python3
"""Rapport de friction : par lancement, combien de temps le PC a été visible à la place du jeu.

    scripts/dev/launch-report.py [AAAA-MM-JJ] [--host djing@pc-djinger | --companion fichier.log]

Fusionne les repères « [launch] » du journal de la console et le journal du Companion (lu par
SSH, en lecture seule). Les deux horloges concordent à ~0,2 s près, la vidéo ajoute ~0,05 s :
une valeur sous 0,2 s ne se distingue pas de zéro.
"""
import argparse
import datetime
import re
import subprocess

SHELL = ("steam.exe", "steamwebhelper.exe", "explorer.exe", "playnite.desktopapp.exe",
         "playnite.fullscreenapp.exe", "epicgameslauncher.exe")


def console_launches(day):
    """Un dict par « A sur … » : les instants (s, epoch) des repères de la console."""
    out = subprocess.run(["journalctl", "--user", "-o", "cat", "--no-pager", "--since", day + " 00:00",
                          "--until", day + " 23:59:59"], capture_output=True, text=True).stdout
    launches = []
    marks = (("ready", "PC prêt"), ("frame", "première image"), ("lift", "rideau levé"),
             ("drop", "rideau retombé"), ("end", "session finie"))
    for m in re.finditer(r"\[launch\] t=(\d+)(?: \+\d+ ms)? : (.*)", out):
        at, text = int(m.group(1)) / 1000, m.group(2)
        if text.startswith("A sur "):
            launches.append({"game": text[6:], "a": at})
        elif launches:
            for key, start in marks:
                if text.startswith(start):
                    launches[-1].setdefault(key, at)
    return launches


def companion_sessions(text):
    """Un dict par session : lancement, jeu au premier plan, puis départ du jeu."""
    sessions = {}
    line = re.compile(r"^(\S+ [\d:.]+) .*?: Lancement (\w+) \+\d+ ms : (.*)$", re.M)
    for when, ident, what in line.findall(text.replace("\r", "")):
        at = datetime.datetime.strptime(when, "%Y-%m-%d %H:%M:%S.%f").timestamp()
        s = sessions.setdefault(ident, {})
        if what.startswith("CHECKING"):
            s["start"] = at
        elif what.startswith("premier plan "):
            exe = what[13:].split(" «")[0].rsplit("\\", 1)[-1].lower()
            s["foreground"] = at
            if "game" in s and exe in SHELL:
                s.setdefault("left", at)
        elif what == "jeu à l'écran":
            s.setdefault("game", s.get("foreground", at))
        elif what == "jeu hors écran" or what.startswith("TEARDOWN"):
            if "game" in s:
                s.setdefault("left", at)
    return [s for s in sessions.values() if "start" in s]


def main():
    args = argparse.ArgumentParser(description=__doc__)
    args.add_argument("day", nargs="?", default=datetime.date.today().isoformat())
    args.add_argument("--host", default="djing@pc-djinger")
    args.add_argument("--companion", help="journal du Companion déjà copié")
    args = args.parse_args()

    if args.companion:
        with open(args.companion, encoding="utf-8") as f:
            text = f.read()
    else:
        name = f"companion-{args.day.replace('-', '')}.log"
        command = ('powershell -NoProfile -Command "[Console]::OutputEncoding=[Text.Encoding]::UTF8; '
                   f'Get-Content $env:LOCALAPPDATA\\HostCompanion\\logs\\{name} -Encoding UTF8"')
        text = subprocess.run(["ssh", "-o", "ConnectTimeout=10", args.host, command],
                              capture_output=True, encoding="utf-8", errors="replace", check=True).stdout
    sessions = companion_sessions(text)

    def seconds(value):
        return "    -" if value is None else f"{value:5.1f}"

    print(f"{'heure':8}  {'A→prêt':>6} {'A→image':>7} {'A→jeu':>6}  {'PC vu lancement':>15} {'PC vu sortie':>12}  jeu")
    for c in console_launches(args.day):
        s = next((s for s in sessions if -1 < s["start"] - c["a"] < 3), {})
        game, left, lift = s.get("game"), s.get("left"), c.get("lift")
        seen_in = max(0, game - lift) if game and lift else None
        covers = [c[k] for k in ("drop", "end") if k in c and left and c[k] > left - 0.5]
        seen_out = max(0, min(covers) - left) if covers else None
        since = lambda at: None if at is None else at - c["a"]
        shown = max(game, lift) if game and lift else None
        print(f"{datetime.datetime.fromtimestamp(c['a']):%H:%M:%S}  {seconds(since(c.get('ready'))):>6} "
              f"{seconds(since(c.get('frame'))):>7} {seconds(since(shown)):>6}  {seconds(seen_in):>15} "
              f"{seconds(seen_out):>12}  {c['game']}")


if __name__ == "__main__":
    main()
