#!/usr/bin/env bash
#
# make_certs.sh – Laver CA og servercertifikat til Mosquitto (TLS) på Raspberry Pi'en.
#
# Brug:   ./make_certs.sh <værtsnavn> [ip ...]
# Eks.:   ./make_certs.sh simoncasper-pi.local
#         ./make_certs.sh simoncasper-pi.local 192.168.0.50     (navn + fast IP)
#
# Certifikatet udstedes til VÆRTSNAVNET, så det gælder, selvom Pi'en får en ny IP via DHCP.
# Gatewayen skal bruge præcis samme navn i MQTT_HOST (secrets.h).
# IP-adresser er valgfrie – kun nødvendige hvis nogen forbinder med IP i stedet for navn.
#
# Resultat i ./out/:
#   ca.key      CA'ens private nøgle    – HEMMELIG, forlader aldrig Pi'en
#   ca.crt      CA-certifikat           – kopieres til gatewayen (secrets.h) og til klienter
#   server.key  Serverens private nøgle – HEMMELIG, bruges kun af Mosquitto
#   server.crt  Servercertifikat med værtsnavn (og evt. IP)
#
# Køres scriptet igen, genbruges CA'en (så gatewayen ikke skal have nyt certifikat),
# og der laves kun et nyt servercertifikat – f.eks. hvis værtsnavnet ændres.
#
set -euo pipefail

HOST="${1:?Brug: ./make_certs.sh <værtsnavn> [ip ...]   f.eks. ./make_certs.sh simoncasper-pi.local}"
shift
IPS=("$@")

CA_DAYS=3650      # CA gyldig i 10 år
SERVER_DAYS=825   # Servercertifikat gyldigt i ca. 2 år

# subjectAltName: navnet (og navnet uden .local), plus evt. IP-adresser
SAN="DNS:$HOST"
SHORT="${HOST%.local}"
[[ "$SHORT" != "$HOST" ]] && SAN="$SAN, DNS:$SHORT"
for ip in "${IPS[@]}"; do
    SAN="$SAN, IP:$ip"
done

OUT="$(cd "$(dirname "$0")" && pwd)/out"
mkdir -p "$OUT"
cd "$OUT"
umask 077  # Nye filer kan kun læses af ejeren

# ---------- CA (kun første gang) ----------
if [[ ! -f ca.key ]]; then
    echo "Laver ny CA ..."
    openssl genrsa -out ca.key 4096
    openssl req -x509 -new -key ca.key -sha256 -days "$CA_DAYS" \
        -subj "/CN=Positioning MQTT CA" -out ca.crt
else
    echo "Genbruger eksisterende CA (ca.key/ca.crt)."
fi

# ---------- Servercertifikat ----------
echo "Laver servercertifikat til: $SAN"
openssl genrsa -out server.key 2048
openssl req -new -key server.key -subj "/CN=$HOST" -out server.csr

cat > server.ext <<EOF
basicConstraints = CA:FALSE
keyUsage = digitalSignature, keyEncipherment
extendedKeyUsage = serverAuth
subjectAltName = $SAN
EOF

openssl x509 -req -in server.csr -CA ca.crt -CAkey ca.key -CAcreateserial \
    -out server.crt -days "$SERVER_DAYS" -sha256 -extfile server.ext
rm -f server.csr server.ext

chmod 600 ca.key server.key
chmod 644 ca.crt server.crt

echo
echo "Færdig. Filer i $OUT"
echo
echo "=== Indsæt dette i include/secrets.h på PC'en (erstatter det gamle MQTT_CA_CERT) ==="
echo "#define MQTT_HOST     \"$HOST\""
echo "#define MQTT_CA_CERT \\"
# Hver linje i certifikatet bliver til "....\n" \ – den sidste uden \
sed -e 's/.*/"&\\n" \\/' -e '$ s/ \\$//' ca.crt
