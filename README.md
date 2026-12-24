<div align="center">

<img src="assets/icon/acervo-hc_512.png" alt="Acervo H&C" width="72" />

# Acervo H&C

**Fast, native Linux reader for E-Hentai/ExHentai, Xlecx, and nhentai — C++20, Qt 6 Quick, and Vulkan neural upscaling.**

[![CI](https://img.shields.io/github/actions/workflow/status/Darkiu1337/acervo-hc-qml/ci.yml?branch=main&style=flat-square&label=CI)](https://github.com/Darkiu1337/acervo-hc-qml/actions)
[![Stack](https://img.shields.io/badge/stack-C%2B%2B20%20%C2%B7%20Qt%206%20%C2%B7%20Vulkan-c8323c?style=flat-square)](#install)
[![License: Apache-2.0](https://img.shields.io/badge/license-Apache--2.0-6e7681?style=flat-square)](LICENSE)

[Features](#features) · [Install](#install) · [Shortcuts](#shortcuts)

</div>

<p align="center">
  <img src="docs/screenshot.png" alt="Acervo H&C gallery view" width="100%" />
</p>

## Features

| Area | Highlights |
|---|---|
| **3 Unified Sources** | **E-Hentai / ExHentai** (multi-tab search, tag autocomplete, favorites, watched, torrents, Archive Bot), **Xlecx** (filters & session login), and **nhentai** (API v2, `#id` lookup, cross-search). |
| **Native Reader** | 9 reading modes (single, fit-width, double-column with cover isolation, vertical webtoon, horizontal strip), wide-page splitting, cursor-anchored zoom, auto-mode, and docked settings drawer. |
| **Vulkan Upscaling** | On-demand neural upscaling with 6 models (**Real-CUGAN SE/Pro**, **ModernSpanimation**, **AnimeJaNai**, **HFA2k**, **Real-ESRGAN AnimeVideo**) and quick per-gallery toggle (`U`). |
| **Performance** | Compiled Qt 6 Quick UI (`qmlcachegen`), off-thread image decoding & sprite cropping, SQLite WAL storage, and 256 MB LRU cache. |
| **Library & Sync** | 3-way read tracking with perceptual cover hashing, Google Drive sync (`appDataFolder` OAuth PKCE), single-instance CLI (`-g <url>`), privacy blur, and password lock. |
| **Themes** | Dark/light themes with live system palette support, compact/detailed grid and list layouts, and collapsible navigation rail. |

## Install

```sh
git clone https://github.com/Darkiu1337/acervo-hc-qml.git
cd acervo-hc-qml
./install.sh
```

Or use the **Arch package** ([`packaging/PKGBUILD`](packaging/PKGBUILD)) or download an **AppImage** from [Releases](https://github.com/Darkiu1337/acervo-hc-qml/releases/latest).

<details>
<summary><b>Dependencies & options</b></summary>

- **Arch Linux:** `sudo pacman -S --needed base-devel cmake ninja pkgconf qt6-base qt6-declarative qt6-svg qt6-imageformats qt6-wayland sqlite libarchive zlib`
- **Optional runtime:** `vulkan-icd-loader` (neural upscaling), `nomacs` / `imv` (external viewer)

| Command | Effect |
|---|---|
| `./install.sh --prefix <dir>` | Install to a custom prefix (default: `~/.local`, or `$PREFIX`) |
| `./install.sh --uninstall` | Remove installed files |
| `./bin/build && ./bin/test -V` | Build and run unit + QML smoke tests |
| `./scripts/build-appimage.sh` | Build a portable AppImage locally |

</details>

## Shortcuts

| Key | Action | Key | Action |
|---|---|---|---|
| `Ctrl+F` / `Ctrl+T` | Search / new search tab | `F5` / `Ctrl+R` | Refresh feed |
| `Arrows` | Turn page or pan when zoomed | `Ctrl+Arrows` | Force page turn while zoomed |
| `Ctrl+Scroll` / `+` `-` / `0` | Zoom / reset | `Space` / `M` / `U` | HUD / solo cover / Vulkan upscale |
| `G` / `F11` / `Esc` | Jump to page / fullscreen / back | `Ctrl+,` | Settings |

## License

Apache-2.0 — see [LICENSE](LICENSE).
