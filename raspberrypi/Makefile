# Makefile - installerer og styrer programmerne på Raspberry Pi'en.
#
#   sudo make all        Broker + NTP + programmer + start (alt på én gang)
#   make help            Viser alle targets
#
# Kør fra mappen raspberrypi/ (f.eks. /opt/positioning/raspberrypi).
# Targets der ændrer systemet, skal køres med sudo.

PREFIX   ?= /usr/local
BINDIR   := $(PREFIX)/bin
MANDIR   := $(PREFIX)/share/man/man1
UNITDIR  := /etc/systemd/system
APPDIR   := $(CURDIR)/app
SERVICES := positioning-csv positioning-display

.PHONY: all help broker ntp install install-bin install-man install-services \
        start stop restart status uninstall demo check-root check-config

all: broker ntp install start ## Alt: broker, NTP-server, programmer og start af services

help: ## Viser denne hjælp
	@grep -E '^[a-z-]+:.*## ' $(MAKEFILE_LIST) | awk -F':.*## ' '{printf "  %-18s %s\n", $$1, $$2}'

check-root:
	@if [ "$$(id -u)" -ne 0 ]; then echo "Fejl: kør med sudo, f.eks. 'sudo make $(MAKECMDGOALS)'"; exit 1; fi

check-config:
	@if [ ! -f $(APPDIR)/config.toml ]; then \
	  echo "OBS: $(APPDIR)/config.toml mangler - kopier config.example.toml og udfyld passwords (README trin 7)"; fi

# ---------- Broker og NTP ----------

broker: check-root ## Installerer Mosquitto med TLS-konfiguration og ACL
	apt-get install -y mosquitto mosquitto-clients
	install -m 644 mosquitto/positioning.conf /etc/mosquitto/conf.d/positioning.conf
	install -m 640 -o root -g mosquitto mosquitto/acl.example /etc/mosquitto/acl
	systemctl enable mosquitto
	@if [ ! -f /etc/mosquitto/passwd ] || [ ! -f /etc/mosquitto/certs/server.crt ]; then \
	  echo "OBS: brugere (README trin 5) eller certifikater (trin 4) mangler - mosquitto genstartes ikke."; \
	else systemctl restart mosquitto && echo "Mosquitto kører."; fi

ntp: check-root ## Installerer chrony som NTP-server for gatewayen
	apt-get install -y chrony
	install -m 644 chrony/positioning.conf /etc/chrony/conf.d/positioning.conf
	systemctl enable chrony
	systemctl restart chrony

# ---------- Programmerne ----------

install: install-bin install-man install-services check-config ## Installerer kommandoer, man pages og services

install-bin: check-root ## Kommandoerne positioning-display og positioning-csv i /usr/local/bin
	chmod 755 $(APPDIR)/sense_display.py $(APPDIR)/csv_logger.py
	install -d $(BINDIR)
	ln -sf $(APPDIR)/sense_display.py $(BINDIR)/positioning-display
	ln -sf $(APPDIR)/csv_logger.py $(BINDIR)/positioning-csv

install-man: check-root ## Man pages (man positioning-display / man positioning-csv)
	install -d $(MANDIR)
	install -m 644 man/positioning-display.1 man/positioning-csv.1 $(MANDIR)/
	-mandb -q

install-services: check-root ## systemd-services (startes automatisk ved boot)
	install -m 644 systemd/positioning-csv.service systemd/positioning-display.service $(UNITDIR)/
	systemctl daemon-reload
	systemctl enable $(SERVICES)

# ---------- Styring ----------

start: check-root check-config ## Starter services
	systemctl start $(SERVICES)

stop: check-root ## Stopper services (displayet viser "Stop" og slukker)
	systemctl stop $(SERVICES)

restart: check-root ## Genstarter services (f.eks. efter git pull eller ændret config.toml)
	systemctl restart $(SERVICES)

status: ## Viser status for broker og services
	-systemctl --no-pager status mosquitto $(SERVICES)

uninstall: check-root ## Fjerner services, kommandoer og man pages (ikke broker, data eller config)
	-systemctl disable --now $(SERVICES)
	rm -f $(UNITDIR)/positioning-csv.service $(UNITDIR)/positioning-display.service
	systemctl daemon-reload
	rm -f $(BINDIR)/positioning-display $(BINDIR)/positioning-csv
	rm -f $(MANDIR)/positioning-display.1 $(MANDIR)/positioning-csv.1
	-mandb -q

# ---------- Test ----------

demo: ## Sender testdata (positioner og status) uden ESP32'erne - spørger om gateway-password
	./tools/demo_publish.sh
