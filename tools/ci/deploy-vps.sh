#!/usr/bin/env bash
set -euo pipefail

: "${VPS_HOST:?VPS_HOST is required}"
: "${VPS_USER:?VPS_USER is required}"
: "${VPS_SSH_KEY:?VPS_SSH_KEY is required}"
: "${VPS_KNOWN_HOSTS:?VPS_KNOWN_HOSTS is required}"
: "${GITHUB_SHA:?GITHUB_SHA is required}"

VPS_PORT="${VPS_PORT:-22}"
VPS_ROOT="${VPS_ROOT:-/srv/sparkle}"
VPS_ROOT="${VPS_ROOT%/}"
PUBLIC_URL="${VPS_PUBLIC_URL:-http://${VPS_HOST}}"
PUBLIC_URL="${PUBLIC_URL%/}"
COVERAGE_DIR="${COVERAGE_DIR:-deploy/coverage}"
VCPKG_CACHE_DIR="${VCPKG_CACHE_DIR:-deploy/vcpkg-cache}"
VCPKG_EXPORTS_DIR="${VCPKG_EXPORTS_DIR:-deploy/vcpkg-exports}"
REGISTRY_DIR="${REGISTRY_DIR:-$(pwd)/deploy/vcpkg-registry}"
STAGE_DIR="${STAGE_DIR:-$(pwd)/deploy/stage}"
TMP_DIR="${RUNNER_TEMP:-/tmp}"
KEY_FILE="${TMP_DIR}/sparkle-vps-key"
KNOWN_HOSTS_FILE="${TMP_DIR}/sparkle-vps-known-hosts"

if [[ ! -d "$VCPKG_EXPORTS_DIR" ]]; then
  echo "Missing exported vcpkg packages directory: $VCPKG_EXPORTS_DIR" >&2
  exit 1
fi

rm -rf "$STAGE_DIR"
mkdir -p "$STAGE_DIR/artifacts/$GITHUB_SHA" "$STAGE_DIR/vcpkg/exports"

umask 077
printf '%s\n' "$VPS_SSH_KEY" | tr -d '\r' > "$KEY_FILE"
chmod 600 "$KEY_FILE"
printf '%s\n' "$VPS_KNOWN_HOSTS" | tr -d '\r' > "$KNOWN_HOSTS_FILE"
chmod 644 "$KNOWN_HOSTS_FILE"

SSH_OPTIONS=(
  -i "$KEY_FILE"
  -p "$VPS_PORT"
  -o "UserKnownHostsFile=$KNOWN_HOSTS_FILE"
  -o StrictHostKeyChecking=yes
)
SSH_COMMAND=(ssh "${SSH_OPTIONS[@]}" "${VPS_USER}@${VPS_HOST}")
RSYNC_SSH="ssh -i ${KEY_FILE} -p ${VPS_PORT} -o UserKnownHostsFile=${KNOWN_HOSTS_FILE} -o StrictHostKeyChecking=yes"

if [[ -d "$COVERAGE_DIR" ]]; then
  index_file="$(find "$COVERAGE_DIR" -type f -name index.html | head -n 1 || true)"
  if [[ -n "$index_file" ]]; then
    mkdir -p "$STAGE_DIR/artifacts/$GITHUB_SHA/coverage"
    cp -a "$(dirname "$index_file")/." "$STAGE_DIR/artifacts/$GITHUB_SHA/coverage/"
  fi
fi

if [[ -d "$VCPKG_CACHE_DIR" ]]; then
  while IFS= read -r -d '' archive; do
    cp "$archive" "$STAGE_DIR/vcpkg/$(basename "$archive")"
  done < <(find "$VCPKG_CACHE_DIR" -type f -name '*.zip' -print0)
fi

cp -a "$VCPKG_EXPORTS_DIR/." "$STAGE_DIR/vcpkg/exports/"

cat > "$STAGE_DIR/artifacts/$GITHUB_SHA/build-info.json" <<EOF
{
  "commit": "$GITHUB_SHA",
  "ref": "${GITHUB_REF_NAME:-}",
  "run_id": "${GITHUB_RUN_ID:-}",
  "published_at": "$(date -u +%Y-%m-%dT%H:%M:%SZ)"
}
EOF

cat > "$STAGE_DIR/index.html" <<EOF
<!doctype html>
<html lang="en">
<head>
  <meta charset="utf-8">
  <title>Sparkle CI artifacts</title>
</head>
<body>
  <h1>Sparkle CI artifacts</h1>
  <p>Latest validated commit: <code>$GITHUB_SHA</code></p>
  <ul>
    <li><a href="./latest/">Latest validated artifacts (coverage report and build info)</a></li>
    <li><a href="./artifacts/">All validated artifacts</a></li>
    <li><a href="./vcpkg/">vcpkg binary cache</a></li>
    <li><a href="./vcpkg/exports/">vcpkg exported packages</a></li>
  </ul>
  <p>vcpkg binary cache:</p>
  <pre>VCPKG_BINARY_SOURCES=clear;http,$PUBLIC_URL/vcpkg/{sha}.zip,read</pre>
  <p>vcpkg exported packages: <a href="./vcpkg/exports/">./vcpkg/exports/</a></p>
</body>
</html>
EOF

"${SSH_COMMAND[@]}" "mkdir -p '$VPS_ROOT/artifacts/$GITHUB_SHA' '$VPS_ROOT/vcpkg'"
rsync -az --chmod=Du=rwx,Dg=rx,Do=rx,Fu=rw,Fg=r,Fo=r -e "$RSYNC_SSH" \
  "$STAGE_DIR/artifacts/$GITHUB_SHA/" \
  "$VPS_USER@$VPS_HOST:$VPS_ROOT/artifacts/$GITHUB_SHA/"
rsync -az --chmod=Du=rwx,Dg=rx,Do=rx,Fu=rw,Fg=r,Fo=r -e "$RSYNC_SSH" \
  "$STAGE_DIR/vcpkg/" \
  "$VPS_USER@$VPS_HOST:$VPS_ROOT/vcpkg/"
rsync -az --chmod=Du=rwx,Dg=rx,Do=rx,Fu=rw,Fg=r,Fo=r -e "$RSYNC_SSH" \
  "$STAGE_DIR/index.html" \
  "$VPS_USER@$VPS_HOST:$VPS_ROOT/index.html"
"${SSH_COMMAND[@]}" "ln -sfn 'artifacts/$GITHUB_SHA' '$VPS_ROOT/latest'"

REGISTRY_URL="ssh://${VPS_USER}@${VPS_HOST}:${VPS_PORT}${VPS_ROOT}/vcpkg-registry.git"
GIT_SSH_COMMAND="ssh -i ${KEY_FILE} -p ${VPS_PORT} -o UserKnownHostsFile=${KNOWN_HOSTS_FILE} -o StrictHostKeyChecking=yes"
export GIT_SSH_COMMAND
rm -rf "$REGISTRY_DIR"
if ! git clone "$REGISTRY_URL" "$REGISTRY_DIR"; then
  echo "Cannot clone the vcpkg registry repository at $REGISTRY_URL" >&2
  exit 1
fi
python3 tools/ci/vcpkg_registry.py update-registry \
  --repo "$(pwd)" \
  --ref "$GITHUB_SHA" \
  --registry "$REGISTRY_DIR"
git -C "$REGISTRY_DIR" add -A
if ! git -C "$REGISTRY_DIR" diff --cached --quiet; then
  git -C "$REGISTRY_DIR" \
    -c user.name="Sparkle CI" \
    -c user.email="sparkle-ci@erelia-studio.com" \
    commit -m "Publish erelia-sparkle for ${GITHUB_SHA}"
  git -C "$REGISTRY_DIR" push origin HEAD:main
else
  echo "vcpkg registry already up to date for $GITHUB_SHA"
fi
REGISTRY_BASELINE="$(git -C "$REGISTRY_DIR" rev-parse HEAD)"
echo "Published vcpkg registry baseline $REGISTRY_BASELINE"

echo "Published $GITHUB_SHA to $PUBLIC_URL/latest/"
