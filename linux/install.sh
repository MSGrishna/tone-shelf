#!/bin/sh
# Installs Tone Shelf for the current user only. Run "./install.sh remove" to uninstall.
# The plugin's own updater runs this script too, so each part is swapped in only once it is fully copied.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
vst="$HOME/.vst3/Tone Shelf.vst3"
app="$HOME/.local/bin/tone-shelf"
menu="$HOME/.local/share/applications/tone-shelf.desktop"
if [ "${1:-}" = remove ]; then rm -rf "$vst"; rm -f "$app" "$menu"; echo "Tone Shelf was removed."; exit 0; fi
missing=$(ldd "$here/Tone Shelf" "$here/Tone Shelf.vst3/Contents/x86_64-linux/Tone Shelf.so" 2>&1 | grep -E "not found" || true)
if [ -n "$missing" ]; then echo "$missing"; echo "On Fedora: sudo dnf install freetype fontconfig alsa-lib libX11 libXext libXcursor libXinerama libXrandr"; echo "Some system libraries are missing or too old."; exit 1; fi
mkdir -p "$HOME/.vst3" "$HOME/.local/bin" "$HOME/.local/share/applications"
new="$HOME/.local/share/tone-shelf-new"; rm -rf "$new"; mkdir -p "$new"; trap 'rm -rf "$new"' EXIT
cp -r "$here/Tone Shelf.vst3" "$new/plugin"
install -m 755 "$here/Tone Shelf" "$new/app"
mv -f "$new/app" "$app"
rm -rf "$vst"; mv "$new/plugin" "$vst"
cat > "$menu" <<EOF
[Desktop Entry]
Type=Application
Name=Tone Shelf
Comment=Guitar sounds by artist
Exec="$app"
Categories=AudioVideo;Audio;
EOF
echo "Installed. Rescan plugins in your DAW, or open Tone Shelf from the applications menu."
