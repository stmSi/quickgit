#!/usr/bin/env bash
set -euo pipefail
mkdir -p dist
case "$(uname -s)" in
  Darwin)
    codesign --verify --strict QuickGit.app
    ditto -c -k --keepParent QuickGit.app "dist/QuickGit-macOS-$(uname -m).zip"
    ;;
  Linux)
    tar -czf "dist/QuickGit-Linux-$(uname -m).tar.gz" -C build QuickGit
    ;;
  MINGW*|MSYS*)
    # Traverse the full UCRT64 dependency tree, excluding OS libraries.
    bundle() {
      local dll
      while read -r dll; do
        if [[ -f "/ucrt64/bin/$dll" && ! -f "build/QuickGit/$dll" ]]; then
          cp "/ucrt64/bin/$dll" build/QuickGit/
          bundle "build/QuickGit/$dll"
        fi
      done < <(objdump -p "$1" | awk '/DLL Name:/ {print $3}' | tr -d '\r')
    }
    bundle build/QuickGit/QuickGit.exe
    (cd build && zip -qr ../dist/QuickGit-Windows-x64.zip QuickGit)
    ;;
  *) exit 1 ;;
esac
