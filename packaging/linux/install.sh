#!/bin/sh
# Installs LNcleaner for the current user. Run "./install.sh remove" to uninstall.
set -eu
cd "$(dirname "$0")"
bin="$HOME/.local/bin"
rm -rf "$HOME/.vst3/LNcleaner.vst3" "$HOME/.lv2/LNcleaner.lv2" "$HOME/.clap/LNcleaner.clap" "$bin/LNcleaner"
if [ "${1:-}" = remove ]; then echo "LNcleaner removed."; exit 0; fi
mkdir -p "$HOME/.vst3" "$HOME/.lv2" "$HOME/.clap" "$bin"
cp -R LNcleaner.vst3 "$HOME/.vst3/"
cp -R LNcleaner.lv2 "$HOME/.lv2/"
cp LNcleaner.clap "$HOME/.clap/"
cp LNcleaner "$bin/"
echo "LNcleaner installed. Rescan plugins in your DAW, or run $bin/LNcleaner."
