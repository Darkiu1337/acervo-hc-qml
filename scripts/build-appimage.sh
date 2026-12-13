#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
VERSION="${VERSION:-2.1.0}"
BUILD_DIR="${BUILD_DIR:-$ROOT_DIR/build}"
APPDIR="$ROOT_DIR/AppDir"
DIST_DIR="$ROOT_DIR/dist"
TOOLS_DIR="${APPIMAGE_TOOLS_DIR:-/tmp/acervo-appimage-tools}"

echo "==> Building Acervo H&C v${VERSION} (Release)..."
cmake -S "$ROOT_DIR" -B "$BUILD_DIR" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
cmake --build "$BUILD_DIR" -j"$(nproc)"
ctest --test-dir "$BUILD_DIR" --output-on-failure

rm -rf "$APPDIR"
mkdir -p "$APPDIR" "$DIST_DIR" "$TOOLS_DIR"
DESTDIR="$APPDIR" cmake --install "$BUILD_DIR"

# Fetch official linuxdeploy + Qt plugin if not cached
LD_BIN="$TOOLS_DIR/linuxdeploy-x86_64.AppImage"
LD_QT_BIN="$TOOLS_DIR/linuxdeploy-plugin-qt-x86_64.AppImage"
if [[ ! -x "$LD_BIN" ]]; then
    echo "==> Downloading linuxdeploy-x86_64.AppImage..."
    curl -fSL "https://github.com/linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-x86_64.AppImage" -o "$LD_BIN"
    chmod +x "$LD_BIN"
fi
if [[ ! -x "$LD_QT_BIN" ]]; then
    echo "==> Downloading linuxdeploy-plugin-qt-x86_64.AppImage..."
    curl -fSL "https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases/download/continuous/linuxdeploy-plugin-qt-x86_64.AppImage" -o "$LD_QT_BIN"
    chmod +x "$LD_QT_BIN"
fi

# Extract linuxdeploy & plugin once so nested execution works cleanly without FUSE requirements
LD_EXTRACT="$TOOLS_DIR/linuxdeploy-root"
QT_EXTRACT="$TOOLS_DIR/linuxdeploy-qt-root"
if [[ ! -x "$LD_EXTRACT/AppRun" ]]; then
    (cd "$TOOLS_DIR" && rm -rf squashfs-root "$LD_EXTRACT" && "$LD_BIN" --appimage-extract >/dev/null && mv squashfs-root "$LD_EXTRACT")
fi
if [[ ! -x "$QT_EXTRACT/AppRun" ]]; then
    (cd "$TOOLS_DIR" && rm -rf squashfs-root "$QT_EXTRACT" && "$LD_QT_BIN" --appimage-extract >/dev/null && mv squashfs-root "$QT_EXTRACT")
fi

# Put plugin wrapper on PATH so linuxdeploy discovers linuxdeploy-plugin-qt
PLUGIN_WRAP="$TOOLS_DIR/bin"
mkdir -p "$PLUGIN_WRAP"
cat > "$PLUGIN_WRAP/linuxdeploy-plugin-qt" <<EOF
#!/usr/bin/env bash
exec "$QT_EXTRACT/AppRun" "\$@"
EOF
chmod +x "$PLUGIN_WRAP/linuxdeploy-plugin-qt"

export PATH="$PLUGIN_WRAP:$PATH"
export QMAKE="${QMAKE:-$(command -v qmake6 || command -v qmake)}"
export QML_SOURCES_PATHS="$ROOT_DIR/qml"
export EXTRA_QT_PLUGINS="svg;imageformats;wayland-shell-integration;wayland-decoration-client;wayland-graphics-integration-client;tls;networkinformation;iconengines;platforminputcontexts"

# Auto-detect available Wayland/XCB/offscreen platform plugins (names vary across Qt 6.4 vs Qt 6.10+)
QT_PLUGINS_DIR="$("$QMAKE" -query QT_INSTALL_PLUGINS)"
EXTRA_PLATFORMS=""
for candidate in libqwayland.so libqwayland-generic.so libqwayland-egl.so libqxcb.so libqoffscreen.so; do
    if [[ -f "$QT_PLUGINS_DIR/platforms/$candidate" ]]; then
        EXTRA_PLATFORMS="${EXTRA_PLATFORMS:+$EXTRA_PLATFORMS;}$candidate"
    fi
done
export EXTRA_PLATFORM_PLUGINS="$EXTRA_PLATFORMS"
export NO_STRIP=1
export LDAI_OUTPUT="$DIST_DIR/AcervoHC-QML-${VERSION}-x86_64.AppImage"
export VERSION="$VERSION"

echo "==> Packaging AppImage with linuxdeploy + Qt6 plugin..."
"$LD_EXTRACT/AppRun" \
    --appdir "$APPDIR" \
    --desktop-file "$APPDIR/usr/share/applications/app.acervo.hc.desktop" \
    --icon-file "$APPDIR/usr/share/icons/hicolor/512x512/apps/app.acervo.hc.png" \
    --plugin qt

# Ensure Wayland EGL/Vulkan client buffer integrations and XCB GL integrations are always deployed
# (linuxdeploy-plugin-qt omits wayland-graphics-integration-client on newer Qt 6.10+ setups)
PATCHELF_BIN="$LD_EXTRACT/usr/bin/patchelf"
for pdir in wayland-graphics-integration-client xcbglintegrations; do
    if [[ -d "$QT_PLUGINS_DIR/$pdir" ]]; then
        mkdir -p "$APPDIR/usr/plugins/$pdir"
        cp -a "$QT_PLUGINS_DIR/$pdir"/*.so "$APPDIR/usr/plugins/$pdir/" 2>/dev/null || true
        if [[ -x "$PATCHELF_BIN" ]]; then
            for so in "$APPDIR/usr/plugins/$pdir"/*.so; do
                [[ -f "$so" ]] && "$PATCHELF_BIN" --set-rpath '$ORIGIN/../../lib' "$so" || true
            done
        fi
    fi
done

"$LD_EXTRACT/AppRun" \
    --appdir "$APPDIR" \
    --output appimage

# linuxdeploy may name the output in CWD; normalize to dist/
if [[ ! -f "$LDAI_OUTPUT" ]]; then
    FOUND="$(ls -1t "$ROOT_DIR"/Acervo*.AppImage "$DIST_DIR"/Acervo*.AppImage 2>/dev/null | head -n 1 || true)"
    if [[ -n "$FOUND" && "$FOUND" != "$LDAI_OUTPUT" ]]; then
        mv "$FOUND" "$LDAI_OUTPUT"
    fi
fi

chmod +x "$LDAI_OUTPUT"
(cd "$DIST_DIR" && sha256sum "$(basename "$LDAI_OUTPUT")" > "$(basename "$LDAI_OUTPUT").sha256")

echo "==> Built: $LDAI_OUTPUT ($(du -h "$LDAI_OUTPUT" | cut -f1))"
