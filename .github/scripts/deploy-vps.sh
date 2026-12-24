#!/usr/bin/env bash
set -euo pipefail

host="${VPS_HOST:-217.182.162.137}"
user="${VPS_USER:-sparkle-ci}"
port="${VPS_PORT:-22}"
root="${VPS_ROOT:-/srv/sparkle}"
root="${root%/}"
key="$RUNNER_TEMP/sparkle_vps_key"
known="$RUNNER_TEMP/sparkle_vps_known_hosts"
umask 077
printf '%s\n' "$VPS_SSH_KEY" | tr -d '\r' > "$key"
printf '%s\n' "$VPS_KNOWN_HOSTS" | tr -d '\r' > "$known"
ssh_opts="-i $key -p $port -o UserKnownHostsFile=$known -o StrictHostKeyChecking=yes"
export GIT_SSH_COMMAND="ssh $ssh_opts"

flat=deploy/vcpkg-cache-flat
rm -rf "$flat"
mkdir -p "$flat"
find deploy/vcpkg-cache -type f -name '*.zip' -exec cp {} "$flat/" \;

ssh $ssh_opts "$user@$host" "mkdir -p '$root/vcpkg'"
rsync -az --chmod=Du=rwx,Dg=rx,Do=rx,Fu=rw,Fg=r,Fo=r -e "ssh $ssh_opts" "$flat/" "$user@$host:$root/vcpkg/"

git clone "ssh://$user@$host:$port$root/vcpkg-registry.git" deploy/vcpkg-registry
python3 .github/scripts/vcpkg_registry.py update-registry --repo "$GITHUB_WORKSPACE" --ref "$GITHUB_SHA" --registry deploy/vcpkg-registry
git -C deploy/vcpkg-registry add -A
if ! git -C deploy/vcpkg-registry diff --cached --quiet; then
  git -C deploy/vcpkg-registry -c user.name="Sparkle CI" -c user.email="sparkle-ci@erelia-studio.com" commit -m "Publish erelia-sparkle for $GITHUB_SHA"
  git -C deploy/vcpkg-registry push origin HEAD:main
fi
git -C deploy/vcpkg-registry rev-parse HEAD
