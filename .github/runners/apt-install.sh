#!/usr/bin/env bash
# Installs the Ubuntu packages a CI job needs that the runner does not have yet, and returns at once when they
# are all present. A runner's own archive mirror can list files it does not have yet (404 on the amd64v3 builds of
# 26.04 in ap-south-2) or serve them so slowly that the job runs into its time limit (azure.archive.ubuntu.com at
# 40 kB/s, where 8 MB/s and more is usual). So the package lists and the packages each get LIMIT seconds from it, and
# what is missing then comes from the main archive. Only downloads are cut short: apt continues a partly loaded file,
# but an install stopped halfway leaves broken packages.
set -euo pipefail
LIMIT=${APT_LIMIT:-180}

missing=()
for package in "$@"; do
  dpkg-query -W -f='${Status}' "$package" 2>/dev/null | grep -q 'install ok installed' || missing+=("$package")
done
if [ ${#missing[@]} -eq 0 ]; then
  echo "all $# packages are installed"
  exit 0
fi
echo "installing ${missing[*]}"

if ! { sudo timeout "$LIMIT" apt-get update &&
  sudo timeout "$LIMIT" apt-get install -y --no-install-recommends --download-only "${missing[@]}"; }; then
  echo "::warning::the runner's Ubuntu mirror failed or took over $LIMIT s; trying the main archive"
  for f in /etc/apt/apt-mirrors.txt /etc/apt/sources.list /etc/apt/sources.list.d/*.sources /etc/apt/sources.list.d/*.list; do
    [ -f "$f" ] && sudo sed -i -E 's#https?://(azure|[a-z0-9.-]+\.ec2)\.archive\.ubuntu\.com/ubuntu#http://archive.ubuntu.com/ubuntu#g' "$f"
  done
  sudo apt-get update
fi
sudo apt-get install -y --no-install-recommends "${missing[@]}"
