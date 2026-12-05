#!/usr/bin/env bash
# ORION Media Center - The art server on a Debian or Ubuntu machine: a service, and HTTPS in front of it.
# Copyright (C) 2026 BlackBearReloaded
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Usage, as root, from the folder this file is in:
#
#   bash setup.sh art.example.org [options]
#
#   --cloudflare      the domain is proxied by Cloudflare (else its DNS points straight here)
#   --browse          also serve /browse/, a page to look through what is kept,
#                     behind a name ("orion") and a password asked for here
#   --browse-public   the same page, open to anyone
#   --thegamesdb      ask for a TheGamesDB API key (a second source, for the
#                     backs ScreenScraper has not); once is enough
#
# It installs Python and Caddy, copies the server to /opt/orion-art, asks
# for the ScreenScraper login (kept in /etc/orion-art.env, readable by root
# only), and starts two services: orion-art (the server, on 127.0.0.1:8787)
# and caddy (HTTPS for the domain, passing /v1/ on). Run it again, with the
# same options, to update the server or change the domain; a login and a
# password already there are kept.
set -euo pipefail

domain="${1:-}"
proxied=no
browse=no
thegamesdb=no
for option in "${@:2}"; do
    case "$option" in
    --cloudflare) proxied=yes ;;
    --thegamesdb) thegamesdb=yes ;;
    --browse) browse=password ;;
    --browse-public) browse=public ;;
    *) domain="" ;;
    esac
done
if [ -z "$domain" ] || [ "$(id -u)" != 0 ]; then
    echo "usage (as root): bash setup.sh <domain> [--cloudflare] [--browse|--browse-public] [--thegamesdb]" >&2
    exit 1
fi
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
for file in art_server.py browse.html; do
    [ -f "$here/$file" ] || { echo "$file is not next to this file" >&2; exit 1; }
done

apt-get update -q
apt-get install -y -q python3 caddy

id orion-art >/dev/null 2>&1 || useradd --system --home /var/lib/orion-art --shell /usr/sbin/nologin orion-art
install -d -o root -g root -m 755 /opt/orion-art
install -o root -g root -m 644 "$here/art_server.py" "$here/browse.html" /opt/orion-art/
install -d -o orion-art -g orion-art -m 750 /var/lib/orion-art

# The login: asked for here, never an argument (arguments show in the
# process list and the shell's history). systemd reads the file as root.
env_file=/etc/orion-art.env
quoted() { printf '%s' "$1" | sed -e 's/\\/\\\\/g' -e 's/"/\\"/g'; }
if [ ! -s "$env_file" ]; then
    read -rp "ScreenScraper developer ID: " dev_id
    read -rsp "ScreenScraper developer password: " dev_password
    echo
    read -rp "ScreenScraper member name (empty for none): " member
    member_password=""
    if [ -n "$member" ]; then
        read -rsp "ScreenScraper member password: " member_password
        echo
    fi
    umask 077
    {
        printf 'SCREENSCRAPER_DEVID="%s"\n' "$(quoted "$dev_id")"
        printf 'SCREENSCRAPER_DEVPASSWORD="%s"\n' "$(quoted "$dev_password")"
        if [ -n "$member" ]; then
            printf 'SCREENSCRAPER_USER="%s"\n' "$(quoted "$member")"
            printf 'SCREENSCRAPER_PASSWORD="%s"\n' "$(quoted "$member_password")"
        fi
    } >"$env_file"
    chmod 600 "$env_file"
fi

# TheGamesDB's key, for the backs ScreenScraper has not: asked for the same
# way, and kept beside the login.
if [ "$thegamesdb" = yes ]; then
    read -rsp "TheGamesDB API key: " games_key
    echo
    [ -n "$games_key" ] || { echo "no key given" >&2; exit 1; }
    sed -i '/^THEGAMESDB_KEY=/d' "$env_file"
    printf 'THEGAMESDB_KEY="%s"\n' "$(quoted "$games_key")" >>"$env_file"
    chmod 600 "$env_file"
fi

# The browser's password: only its hash is kept.
hash_file=/etc/orion-art.browse
if [ "$browse" = password ] && [ ! -s "$hash_file" ]; then
    read -rsp "A password for the browser (its name is orion): " browse_password
    echo
    [ -n "$browse_password" ] || { echo "no password given" >&2; exit 1; }
    (umask 077 && printf '%s\n' "$browse_password" | caddy hash-password >"$hash_file")
    [ -s "$hash_file" ] || { echo "the password could not be hashed" >&2; exit 1; }
fi

browse_flag=""
[ "$browse" = no ] || browse_flag=" --browse"
cat >/etc/systemd/system/orion-art.service <<UNIT
[Unit]
Description=ORION art server
After=network-online.target
Wants=network-online.target

[Service]
User=orion-art
Group=orion-art
EnvironmentFile=/etc/orion-art.env
ExecStart=/usr/bin/python3 /opt/orion-art/art_server.py --cache /var/lib/orion-art --port 8787 --trust-proxy$browse_flag
Restart=on-failure
RestartSec=5
NoNewPrivileges=true
ProtectSystem=strict
ProtectHome=true
PrivateTmp=true
ReadWritePaths=/var/lib/orion-art

[Install]
WantedBy=multi-user.target
UNIT

# The player's address, for the hourly limit: the one that connected, or,
# behind Cloudflare, the one Cloudflare says connected to it. (Someone who
# finds this machine's own address can name any address there and so pass
# the limit; ScreenScraper's own daily limit still holds.)
asker='{remote_host}'
[ "$proxied" = yes ] && asker='{http.request.header.CF-Connecting-IP}'
browse_block=""
if [ "$browse" != no ]; then
    guard=""
    # "basicauth" is the spelling every Caddy 2 knows.
    [ "$browse" = password ] && guard="
        basicauth {
            orion $(tr -d '\n' <"$hash_file")
        }"
    browse_block="
    handle /browse* {$guard
        reverse_proxy 127.0.0.1:8787
    }"
fi
cat >/etc/caddy/Caddyfile <<CADDY
$domain {
    handle /v1/* {
        reverse_proxy 127.0.0.1:8787 {
            header_up X-Forwarded-For $asker
        }
    }$browse_block
    handle {
        respond 404
    }
}
CADDY

systemctl daemon-reload
systemctl enable --now orion-art
systemctl restart orion-art
systemctl enable --now caddy
systemctl reload caddy || systemctl restart caddy

sleep 2
echo "--- the server itself:"
curl -s -m 10 http://127.0.0.1:8787/v1/health || echo "not answering: journalctl -u orion-art"
echo "--- through HTTPS (the certificate can take a minute the first time):"
curl -s -m 20 "https://$domain/v1/health" || echo "not yet: journalctl -u caddy"
