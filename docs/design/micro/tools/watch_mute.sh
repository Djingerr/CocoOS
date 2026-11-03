#!/usr/bin/env bash
# Pendant <secondes>, note chaque changement de coupure de la source par défaut (ce que lit
# CocoOS), de la LED micro et de l'instance CocoOS. Lecture seule : ne coupe jamais rien.
#   watch_mute.sh 600 > journal
secs="${1:-600}"
end=$(( $(date +%s) + secs ))
last=""
while [ "$(date +%s)" -lt "$end" ]; do
    mute=$(wpctl get-volume @DEFAULT_AUDIO_SOURCE@ 2>/dev/null | grep -q MUTED && echo coupé || echo ouvert)
    led=$(cat /sys/class/leds/platform::micmute/brightness 2>/dev/null || echo ?)
    pid=$(pgrep -x moonlight | head -1)
    exe=""
    [ -n "$pid" ] && exe=$(readlink "/proc/$pid/exe")
    now="source=$mute led=$led cocoos=${pid:-absent} ${exe##*/CONSOLE DIY}"
    if [ "$now" != "$last" ]; then
        echo "$(date +%T.%N | cut -c1-12) $now"
        last="$now"
    fi
    sleep 0.2
done
echo "fin"
