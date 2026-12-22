#!/usr/bin/env bash
set -euo pipefail

# Provisions the nginx static host and the unprivileged deployment account used
# by the Sparkle CI export job. Run on the VPS with sudo access.

if [[ $# -ne 1 ]]; then
  echo "Usage: $0 <path-to-ci-public-key>" >&2
  exit 1
fi
PUBLIC_KEY="$1"

sudo apt-get update
sudo apt-get install -y nginx rsync zip

if ! id -u sparkle-ci >/dev/null 2>&1; then
  sudo useradd --create-home --shell /bin/bash sparkle-ci
fi
sudo install -d -m 700 -o sparkle-ci -g sparkle-ci /home/sparkle-ci/.ssh
sudo touch /home/sparkle-ci/.ssh/authorized_keys
sudo chown sparkle-ci:sparkle-ci /home/sparkle-ci/.ssh/authorized_keys
sudo chmod 600 /home/sparkle-ci/.ssh/authorized_keys
if ! sudo grep -Fqx "$(cat "$PUBLIC_KEY")" /home/sparkle-ci/.ssh/authorized_keys; then
  sudo tee -a /home/sparkle-ci/.ssh/authorized_keys < "$PUBLIC_KEY" >/dev/null
fi

sudo install -d -m 755 -o sparkle-ci -g sparkle-ci \
  /srv/sparkle /srv/sparkle/artifacts /srv/sparkle/vcpkg

if [ ! -d /srv/sparkle/vcpkg-registry.git ]; then
  sudo -u sparkle-ci git init --bare --initial-branch=main /srv/sparkle/vcpkg-registry.git
fi
sudo git --git-dir=/srv/sparkle/vcpkg-registry.git config http.receivepack true
if ! sudo git config --system --get-all safe.directory | grep -Fxq /srv/sparkle/vcpkg-registry.git; then
  sudo git config --system --add safe.directory /srv/sparkle/vcpkg-registry.git
fi

sudo tee /etc/nginx/sites-available/sparkle >/dev/null <<'EOF'
server {
    listen 80;
    listen [::]:80;
    server_name _;

    root /srv/sparkle;
    index index.html;
    autoindex on;
    autoindex_exact_size off;

    location /vcpkg/ {
        types { application/zip zip; }
        default_type application/octet-stream;
        autoindex on;
    }

    location ~ ^/vcpkg/[^/]+\.zip$ {
        types { application/zip zip; }
        add_header Cache-Control "public, max-age=31536000, immutable";
    }

    location / {
        try_files $uri $uri/ =404;
    }
}
EOF

sudo ln -sfn /etc/nginx/sites-available/sparkle /etc/nginx/sites-enabled/sparkle
sudo rm -f /etc/nginx/sites-enabled/default
sudo nginx -t
sudo systemctl enable --now nginx
sudo systemctl reload nginx

echo "Sparkle VPS hosting is ready under /srv/sparkle."
