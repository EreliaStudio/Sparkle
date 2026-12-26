#!/usr/bin/env bash
set -euo pipefail

: "${VPS_HOST:?VPS_HOST is required}"
: "${VPS_USER:?VPS_USER is required}"
: "${VPS_PORT:?VPS_PORT is required}"
: "${VPS_ROOT:?VPS_ROOT is required}"
: "${VPS_SSH_KEY:?VPS_SSH_KEY is required}"
: "${VPS_KNOWN_HOSTS:?VPS_KNOWN_HOSTS is required}"

root="${VPS_ROOT%/}"
key="$RUNNER_TEMP/sparkle_vps_key"
known="$RUNNER_TEMP/sparkle_vps_known_hosts"
umask 077
printf '%s\n' "$VPS_SSH_KEY" | tr -d '\r' > "$key"
printf '%s\n' "$VPS_KNOWN_HOSTS" | tr -d '\r' > "$known"
ssh_opts=(-i "$key" -p "$VPS_PORT" -o "UserKnownHostsFile=$known" -o StrictHostKeyChecking=yes)

flat=deploy/vcpkg-cache-flat
rm -rf "$flat"
mkdir -p "$flat"
find deploy/vcpkg-cache -type f -name '*.zip' -exec cp {} "$flat/" \;

# shellcheck disable=SC2029 # $root is intentionally expanded to the remote path
ssh "${ssh_opts[@]}" "$VPS_USER@$VPS_HOST" "mkdir -p '$root/vcpkg'"
rsync -az --chmod=Du=rwx,Dg=rx,Do=rx,Fu=rw,Fg=r,Fo=r \
    -e "ssh -i $key -p $VPS_PORT -o UserKnownHostsFile=$known -o StrictHostKeyChecking=yes" \
    "$flat/" "$VPS_USER@$VPS_HOST:$root/vcpkg/"
