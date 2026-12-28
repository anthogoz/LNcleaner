#!/bin/bash
# LNcleaner - AGPL-3.0-only
# package.sh <LNcleaner_artefacts/Release> <version> <dossier de sortie>
set -euo pipefail
artefacts=$1; version=$2; out=$3
here=$(cd "$(dirname "$0")/../.." && pwd)
name="LNcleaner-$version-Linux-x86_64"
root=$(mktemp -d); trap 'rm -rf "$root"' EXIT
mkdir -p "$root/$name" "$out"
cp -R "$artefacts/VST3/LNcleaner.vst3" "$artefacts/LV2/LNcleaner.lv2" "$artefacts/CLAP/LNcleaner.clap" "$artefacts/Standalone/LNcleaner" "$root/$name/"
cp "$here/packaging/linux/install.sh" "$here/LICENSE" "$here/THIRD-PARTY-NOTICES.txt" "$root/$name/"
chmod +x "$root/$name/install.sh" "$root/$name/LNcleaner"
tar -C "$root" -czf "$out/$name.tar.gz" "$name"
