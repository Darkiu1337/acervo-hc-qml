#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
prefix="${PREFIX:-$HOME/.local}"
do_uninstall=0

usage() {
  cat <<'EOF'
Usage: ./install.sh [options]

Build and install Acervo H&C QML, desktop launcher, and icon cache.

Options:
  --prefix <dir>  Install prefix (default: ~/.local, or $PREFIX)
  --uninstall     Remove installed files from the selected prefix
  -h, --help      Show this help message
EOF
}

while [[ $# -gt 0 ]]; do
  case "$1" in
    --prefix)
      [[ $# -ge 2 ]] || { echo "Error: --prefix requires a directory argument" >&2; exit 1; }
      prefix="$2"
      shift 2
      ;;
    --uninstall)
      do_uninstall=1
      shift
      ;;
    -h|--help)
      usage
      exit 0
      ;;
    *)
      echo "Unknown option: $1" >&2
      usage >&2
      exit 1
      ;;
  esac
done

refresh_caches() {
  local apps_dir="$prefix/share/applications"
  local icons_dir="$prefix/share/icons/hicolor"
  if command -v update-desktop-database >/dev/null 2>&1 && [[ -d "$apps_dir" ]]; then
    update-desktop-database "$apps_dir" || true
  fi
  if command -v gtk-update-icon-cache >/dev/null 2>&1 && [[ -d "$icons_dir" ]]; then
    gtk-update-icon-cache -f -t "$icons_dir" >/dev/null 2>&1 || true
  fi
}

check_dependencies() {
  local missing=() tool
  for tool in cmake ninja pkg-config; do
    command -v "$tool" >/dev/null 2>&1 || missing+=("$tool")
  done
  if command -v pkg-config >/dev/null 2>&1; then
    for pc in Qt6Core Qt6Quick Qt6Svg sqlite3 libarchive zlib; do
      pkg-config --exists "$pc" 2>/dev/null || missing+=("$pc")
    done
  fi
  if [[ "${#missing[@]}" -gt 0 ]]; then
    {
      echo "Missing build dependencies:"
      printf '  - %s\n' "${missing[@]}"
      echo ""
      echo "On Arch/Omarchy install them with:"
      echo "  sudo pacman -S --needed base-devel cmake ninja pkgconf qt6-base qt6-declarative qt6-svg qt6-imageformats qt6-wayland sqlite libarchive zlib"
    } >&2
    exit 1
  fi
}

if [[ "$do_uninstall" -eq 1 ]]; then
  echo "Uninstalling Acervo H&C QML from $prefix..."
  if [[ -f "$root/build/install_manifest.txt" ]]; then
    while IFS= read -r file; do
      if [[ -n "$file" && "$file" == "$prefix/"* ]]; then
        if [[ -L "$file" ]]; then
          echo "  preserving symlink $file"
        elif [[ -e "$file" ]]; then
          rm -f "$file"
          echo "  removed $file"
        fi
      fi
    done < "$root/build/install_manifest.txt"
  else
    rm -f "$prefix/bin/acervo-hc" \
          "$prefix/share/applications/app.acervo.hc.desktop" \
          "$prefix/share/icons/hicolor/512x512/apps/app.acervo.hc.png"
  fi
  if [[ -L "$prefix/share/icons/hicolor/scalable/apps/app.acervo.hc.svg" ]]; then
    echo "  preserving symlink $prefix/share/icons/hicolor/scalable/apps/app.acervo.hc.svg"
  fi
  refresh_caches
  echo "Done."
  exit 0
fi

check_dependencies

echo "Building Acervo H&C QML..."
"$root/bin/build"

echo "Installing Acervo H&C QML to $prefix..."
installed_icon="$prefix/share/icons/hicolor/scalable/apps/app.acervo.hc.svg"
saved_icon_symlink=""
if [[ -L "$installed_icon" ]]; then
  saved_icon_symlink="$(readlink "$installed_icon")"
fi
cmake --install "$root/build" --prefix "$prefix"
if [[ -n "$saved_icon_symlink" ]]; then
  ln -sfn -- "$saved_icon_symlink" "$installed_icon"
  echo "Preserved symlinked icon $installed_icon -> $saved_icon_symlink"
fi

installed_desktop="$prefix/share/applications/app.acervo.hc.desktop"
if [[ -f "$installed_desktop" ]]; then
  python3 - "$installed_desktop" "$prefix/bin/acervo-hc" <<'PY'
import sys
path, binary = sys.argv[1], sys.argv[2]
with open(path, encoding="utf-8") as f:
    lines = f.read().splitlines()
out = []
for line in lines:
    if line.startswith("Exec=acervo-hc"):
        out.append(f"Exec={binary}" + line[len("Exec=acervo-hc"):])
    else:
        out.append(line)
with open(path, "w", encoding="utf-8") as f:
    f.write("\n".join(out) + "\n")
PY
fi

echo "Refreshing desktop & icon caches..."
refresh_caches
echo "Done! Acervo H&C QML is installed at $prefix/bin/acervo-hc."
