#!/bin/sh
# Puts a finished build into dist/: the download, the sounds and the update information the plugin reads.
# Usage: linux/package.sh <build folder>
set -eu
root=$(cd "$(dirname "$0")/.." && pwd); build=$(cd "$1" && pwd); art="$build/ToneShelf_artefacts/Release"
version=$(sed -n 's/^project(ToneShelf VERSION \([0-9.]*\).*/\1/p' "$root/CMakeLists.txt")
rm -rf "$root/dist"; d="$root/dist/Tone Shelf"; mkdir -p "$d"
cp -r "$art/VST3/Tone Shelf.vst3" "$art/Standalone/Tone Shelf" "$root/linux/install.sh" "$root/README.md" "$root/LICENSE" "$d/"
mkdir -p "$d/Tone Shelf.vst3/Contents/Resources"; echo "$version" > "$d/Tone Shelf.vst3/Contents/Resources/version.txt"
strip "$d/Tone Shelf" "$d/Tone Shelf.vst3/Contents/x86_64-linux/Tone Shelf.so"
chmod 755 "$d/install.sh" "$d/Tone Shelf"
cd "$root/dist"; zip -qr Tone-Shelf-Linux.zip "Tone Shelf"; rm -rf "Tone Shelf"; cp "$root/presets/presets.json" .
VERSION=$version NOTES="$(cat "$root/NOTES.txt")" python3 - <<'EOF'
import hashlib, json, os
h = lambda f: hashlib.sha256(open(f, "rb").read()).hexdigest()
json.dump({"version": os.environ["VERSION"], "notes": os.environ["NOTES"],
           "sounds": {"revision": json.load(open("presets.json"))["revision"], "sha256": h("presets.json")},
           "linux": {"sha256": h("Tone-Shelf-Linux.zip"), "size": os.path.getsize("Tone-Shelf-Linux.zip")}}, open("update.json", "w"), indent=1)
EOF
ls -l
