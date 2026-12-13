<div align="center">

<img src="assets/icon/acervo-hc_512.png" alt="Acervo H&C" width="96" />

# Acervo H&C (QML — Native C++20 / Qt6 Quick)

**Hentai & Comics no mesmo acervo — reescrito nativamente para Linux.**  
Leitor leve e rápido em **C++20 + Qt6 Quick (QML)** para **E-Hentai / ExHentai**, **Xlecx** e **nhentai**, com integração ao vivo ao tema do **Omarchy**, upscale neural via Vulkan sob demanda e interface em português do Brasil.

</div>

---

## 📦 Download & Instalação

### Arch Linux / Omarchy (recomendado — nativo, ~9 MB)

Instale usando o [`packaging/PKGBUILD`](packaging/PKGBUILD) (ou direto do Release):

```bash
makepkg -si -p packaging/PKGBUILD
```

Ou compile e instale em `~/.local` sem `sudo`:

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
cmake --install build --prefix ~/.local
```

### Outras distros Linux (AppImage)

Baixe o `.AppImage` mais recente em **[Releases](https://github.com/Darkiu1337/acervo-hc-qml/releases/latest)**:

```bash
chmod +x AcervoHC-QML-*.AppImage
./AcervoHC-QML-*.AppImage
```

---

## ✨ Destaques da Reescrita Nativa

- **⚡ Performance real no Linux**: binário único nativo (~9.5 MB) com QML compilado AOT (`qmlcachegen`), GPU scene graph nativo (Wayland/OpenGL/Vulkan RHI), SQLite WAL direto e decodificação de imagens 100% assíncrona fora da thread de UI (`QQuickAsyncImageProvider` + LRU 256 MB).
- **🎨 Estilo Omarchy ao vivo**: observa `~/.local/state/omarchy/current/theme/colors.toml` e `theme.generation` em tempo real — troca de tema no Omarchy atualiza o app instantaneamente (com modos *Obsidian* e *Paper* embutidos como fallback).
- **🗂️ Layout desktop-first**: navegação em rail recolhível, grade de capas ocupando 100% da tela ao explorar (com alternância rápida entre Grade Compacta, Grade Detalhada e Lista) e painel inspetor de detalhes redimensionável à direita (`Esc` fecha e devolve largura total).
- **🌐 3 Fontes Unificadas**:
  - **E-Hentai / ExHentai**: Início, Busca multi-abas com autocompletar de tags, Popular e Ranking com filtro local, Favoritos (10 slots + notas + ordenação), Acompanhados (progresso, vistos e marcadores), Detalhes (avaliação, comentários, votos, versões, torrents, arquivos/H@H, Archive Bot), Domain Fronting e Proxy.
  - **Xlecx (`xlecx.one`)**: 5 listagens, 13 categorias, catálogo de tags, filtros `/f/` incluir/excluir, filtro automático de vídeos e login/cookies de sessão.
  - **nhentai (API v2)**: busca, ordenação (*Recentes / Popular Hoje / Semana / Geral*), chips de idioma, salto direto por `#código`, relacionados e busca cruzada no E-Hentai.
- **📖 Leitor Nativo**:
  - 9 modos de leitura (Página Única LTR/RTL, Ajustar Largura LTR/RTL, Duas Colunas LTR/RTL com capa isolada e spreads automáticos, Rolagem Vertical Webtoon, Faixa Horizontal LTR/RTL).
  - **Divisão de páginas largas** (*Split Wide Pages*), **zoom ancorado no cursor** (`Ctrl` + roda do mouse), zoom contínuo preservado entre páginas, alinhamento ao topo ao virar página, leitura automática, tira de miniaturas, zonas de clique e envio para visualizador externo (`nomacs`, `imv`, `qView`, `gwenview`, etc.).
- **🪄 Upscale Neural via Vulkan (6 modelos)**: **Real-CUGAN SE**, **Real-CUGAN Pro**, **ModernSpanimation V2 (SPAN 2×)**, **AnimeJaNai V3 Sharp (2×)**, **HFA2k Multi-JPG (2×)** e **Real-ESRGAN AnimeVideo v3**, com gerenciador de download automático, detecção de GPUs Vulkan, fila priorizada pelo foco e toggle rápido por galeria (`U`).
- **✅ Já Lidos 3-vias & Compatibilidade de Dados**: deduplicação cross-provider multi-sinal + hash perceptual 128-bit de capas; lê diretamente o banco SQLite existente em `~/.local/share/app.acervo.hc/db.sqlite` (importando de forma não-destrutiva dados legados de `acervo_hc.gs`).
- **☁️ Google Drive Sync (`appDataFolder`)**: OAuth 2.0 PKCE + servidor loopback local, backup gzip e merge determinístico por categoria.
- **🖥️ Integração Desktop**: instância única via IPC local (`acervo-hc -g "<url>"` foca a janela aberta e abre a galeria), detecção de links no clipboard, bloqueio por senha e desfoque de privacidade.

---

## 🛠️ Compilar Localmente (Arch / Omarchy / Linux)

Dependências: `cmake`, `ninja`, `gcc` (C++20), `qt6-base`, `qt6-declarative`, `qt6-svg`, `sqlite`, `libarchive`, `zlib`.

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)

# Executar testes unitários
ctest --test-dir build --output-on-failure

# Executar o app
./build/acervo-hc

# Abrir uma galeria direto via CLI (ou enviar à instância já aberta)
./build/acervo-hc -g "https://e-hentai.org/g/1234567/abcdef1234/"
./build/acervo-hc --gallery="https://nhentai.net/g/699178/"
```

### Gerar AppImage localmente

```bash
./scripts/build-appimage.sh
```

### Instalar no sistema / App Launcher (Omarchy)

```bash
cmake --install build --prefix ~/.local
```

---

## ⌨️ Atalhos Principais

- **Navegação**: `Ctrl+F` (busca), `Ctrl+T` (nova aba de busca), `F5` / `Ctrl+R` (atualizar), `Ctrl+,` (configurações), `F11` (tela cheia), `Esc` (fechar detalhes/diálogo).
- **Leitor**: `←`/`→` (virar página ou mover com zoom), `Ctrl`/`Alt` + `←`/`→` (forçar troca de página com zoom), `↑`/`↓` (mover com zoom), `Ctrl` + scroll (zoom no cursor), `+`/`-`/`0` (zoom), `Space` (HUD), `M` (capa isolada), `U` (upscale neural Vulkan), `G` (ir para página), `Esc` (sair do leitor).

---

## 📄 Licença

Distribuído sob a **Apache License 2.0** — veja [LICENSE](LICENSE).
