#!/usr/bin/env bash
# demo_publish.sh – sender testdata til brokeren, så Sense HAT og CSV-log kan vises uden ESP32'erne.
#
#   Telefon "demo-1" går rundt langs kanten af kvadratet (ét felt pr. sekund).
#   Telefon "demo-2" står stille i midten.
#   Status hvert 5. sekund: anker 3 skifter mellem hørt (grøn) og ikke hørt (rød) hvert 20. sekund.
#
# Brug:  ./demo_publish.sh            (spørger om password for brugeren gateway)
#        MQTT_HOST=simoncasper-pi.local MQTT_PORT=8883 MQTT_CAFILE=ca.crt ./demo_publish.sh   (fra en PC)
# Stop:  Ctrl+C

set -euo pipefail

HOST=${MQTT_HOST:-localhost}
PORT=${MQTT_PORT:-1883}
USER_NAME=${MQTT_USER:-gateway}
BASE=${MQTT_BASE:-elever/casper/positioning/lokale1}
TLS_ARGS=()
if [ -n "${MQTT_CAFILE:-}" ]; then TLS_ARGS=(--cafile "$MQTT_CAFILE"); fi

if [ -z "${MQTT_PASS:-}" ]; then
    read -rsp "Password for MQTT-brugeren $USER_NAME: " MQTT_PASS
    echo
fi

pub() {
    mosquitto_pub -h "$HOST" -p "$PORT" "${TLS_ARGS[@]}" -u "$USER_NAME" -P "$MQTT_PASS" -q 1 \
        -t "$BASE/$1" -m "$2"
}

# Ruten for demo-1: midten af felterne langs kanten af et 4 x 4 m kvadrat
ROUTE=("0.25 0.25" "1.25 0.25" "2.25 0.25" "3.25 0.25" "3.75 0.25" "3.75 1.25" "3.75 2.25" "3.75 3.25"
       "3.75 3.75" "2.75 3.75" "1.75 3.75" "0.75 3.75" "0.25 3.75" "0.25 2.75" "0.25 1.75" "0.25 0.75")

echo "Sender testdata til $HOST:$PORT ($BASE/...). Stop med Ctrl+C."
i=0
while true; do
    ts=$(date -u +%Y-%m-%dT%H:%M:%SZ)
    read -r x y <<< "${ROUTE[$((i % ${#ROUTE[@]}))]}"

    pub position "{\"id\":\"demo-1\",\"ts\":\"$ts\",\"x\":$x,\"y\":$y,\"anchors\":4,\"err\":0.3}"
    pub position "{\"id\":\"demo-2\",\"ts\":\"$ts\",\"x\":2.1,\"y\":2.1,\"anchors\":4,\"err\":0.2}"
    echo "$ts  demo-1 ($x, $y)  demo-2 (2.1, 2.1)"

    if (( i % 5 == 0 )); then
        a3=$(( (i / 20) % 2 == 0 ? 0 : 45 ))  # 45 s = ikke hørt for nylig -> rød
        pub status "{\"node\":\"demo\",\"ts\":\"$ts\",\"devices\":2,\"tracked\":2,\"anchor_age_s\":[0,1,$a3,0]}"
        echo "$ts  status: 2 telefoner, anker 3 sidst hørt for $a3 s siden"
    fi

    i=$((i + 1))
    sleep 1
done
