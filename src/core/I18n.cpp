#include "I18n.h"

#include <QDir>
#include <QFile>

namespace acervo {

I18n::I18n(QObject* parent) : QObject(parent) {
    loadCatalogs();
    // Respect Omarchy language file if present.
    QFile langFile(QDir::homePath() + QStringLiteral("/.config/omarchy/language"));
    if (langFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        const QString lang = QString::fromUtf8(langFile.readAll()).trimmed();
        if (lang.startsWith(QStringLiteral("en"), Qt::CaseInsensitive)) {
            m_locale = QStringLiteral("en-US");
        } else {
            m_locale = QStringLiteral("pt-BR");
        }
    }
}

void I18n::setLocale(const QString& loc) {
    const QString norm = loc.startsWith(QStringLiteral("en"), Qt::CaseInsensitive)
                             ? QStringLiteral("en-US")
                             : QStringLiteral("pt-BR");
    if (m_locale == norm) return;
    m_locale = norm;
    ++m_revision;
    emit localeChanged();
}

QString I18n::t(const QString& key) const {
    const auto& primary = (m_locale == QLatin1String("en-US")) ? m_enUs : m_ptBr;
    auto it = primary.find(key);
    if (it != primary.end()) return it.value();
    auto fb = m_ptBr.find(key);
    if (fb != m_ptBr.end()) return fb.value();
    return key;
}

void I18n::loadCatalogs() {
    auto add = [&](const char* k, const char* pt, const char* en) {
        const QString key = QString::fromUtf8(k);
        m_ptBr.insert(key, QString::fromUtf8(pt));
        m_enUs.insert(key, QString::fromUtf8(en));
    };

    // Navigation
    add("nav.explore", "Explorar", "Explore");
    add("nav.library", "Biblioteca", "Library");
    add("nav.home", "Início", "Home");
    add("nav.search", "Busca", "Search");
    add("nav.popular", "Popular", "Popular");
    add("nav.ranklist", "Ranking", "Ranklist");
    add("nav.xlecx", "Xlecx", "Xlecx");
    add("nav.nhentai", "nhentai", "nhentai");
    add("nav.favorites", "Favoritos", "Favorites");
    add("nav.watched", "Acompanhados", "Watched");
    add("nav.downloads", "Downloads", "Downloads");
    add("nav.history", "Histórico", "History");
    add("nav.alreadyRead", "Já Lidos", "Already Read");
    add("nav.settings", "Configurações", "Settings");

    // Common actions
    add("action.read", "Ler", "Read");
    add("action.resume", "Continuar", "Resume");
    add("action.download", "Baixar", "Download");
    add("action.pause", "Pausar", "Pause");
    add("action.favorite", "Favoritar", "Favorite");
    add("action.unfavorite", "Desfavoritar", "Unfavorite");
    add("action.alreadyRead", "Já lido", "Already read");
    add("action.markUnread", "Desmarcar lido", "Mark unread");
    add("action.rate", "Avaliar", "Rate");
    add("action.archive", "Arquivo", "Archive");
    add("action.torrent", "Torrents", "Torrents");
    add("action.hath", "H@H", "H@H");
    add("action.similar", "Similares", "Similar");
    add("action.refresh", "Atualizar", "Refresh");
    add("action.filter", "Filtros", "Filters");
    add("action.apply", "Aplicar", "Apply");
    add("action.reset", "Limpar", "Reset");
    add("action.cancel", "Cancelar", "Cancel");
    add("action.save", "Salvar", "Save");
    add("action.close", "Fechar", "Close");
    add("action.delete", "Excluir", "Delete");
    add("action.copy", "Copiar", "Copy");
    add("action.copyUrl", "Copiar link", "Copy link");
    add("action.openBrowser", "Abrir no navegador", "Open in browser");
    add("action.externalViewer", "Visualizador externo", "External viewer");
    add("action.searchEh", "Buscar no E-Hentai", "Search on E-Hentai");
    add("action.addBookmark", "Marcar posição", "Bookmark position");
    add("action.openFolder", "Abrir pasta", "Open folder");
    add("action.jumpDate", "Ir para data", "Jump to date");
    add("action.jumpPage", "Ir para página", "Jump to page");
    add("action.loadMore", "Carregar mais", "Load more");
    add("action.login", "Entrar", "Sign in");
    add("action.logout", "Sair", "Sign out");
    add("action.syncNow", "Sincronizar agora", "Sync now");

    // Reader
    add("reader.singleLtr", "Página única (E→D)", "Single page (L→R)");
    add("reader.singleRtl", "Página única (D→E)", "Single page (R→L)");
    add("reader.fitWidthLtr", "Ajustar largura (E→D)", "Fit width (L→R)");
    add("reader.fitWidthRtl", "Ajustar largura (D→E)", "Fit width (R→L)");
    add("reader.doubleLtr", "Duas colunas (E→D)", "Double column (L→R)");
    add("reader.doubleRtl", "Duas colunas (D→E)", "Double column (R→L)");
    add("reader.vertical", "Rolagem vertical", "Vertical scroll");
    add("reader.horizontalLtr", "Faixa horizontal (E→D)", "Horizontal strip (L→R)");
    add("reader.horizontalRtl", "Faixa horizontal (D→E)", "Horizontal strip (R→L)");
    add("reader.splitWide", "Dividir páginas largas", "Split wide pages");
    add("reader.firstPageAlone", "Capa isolada", "First page alone");
    add("reader.autoMode", "Leitura automática", "Auto mode");
    add("reader.upscale", "Upscale neural", "Neural upscale");
    add("reader.reloadPage", "Recarregar página", "Reload page");
    add("reader.saveResampled", "Salvar imagem", "Save image");
    add("reader.saveOriginal", "Salvar original", "Save original");
    add("reader.copyImage", "Copiar imagem", "Copy image");

    // Settings sections
    add("settings.appearance", "Aparência e Omarchy", "Appearance & Omarchy");
    add("settings.font", "Fonte da Interface", "Interface Font");
    add("settings.fontSystemDefault", "Padrão do sistema (%1)", "System default (%1)");
    add("settings.reader", "Leitor", "Reader");
    add("settings.shortcuts", "Atalhos e Zonas", "Shortcuts & Tap Zones");
    add("settings.upscale", "Upscale Neural (Vulkan)", "Neural Upscale (Vulkan)");
    add("settings.downloads", "Downloads e Arquivos", "Downloads & Archives");
    add("settings.accounts", "Contas e E-Hentai", "Accounts & E-Hentai");
    add("settings.network", "Rede e Proxy", "Network & Proxy");
    add("settings.blocking", "Regras de Bloqueio", "Block Rules");
    add("settings.sync", "Google Drive Sync", "Google Drive Sync");
    add("settings.security", "Segurança", "Security");
    add("settings.advanced", "Avançado e Logs", "Advanced & Logs");

    // Misc
    add("empty.noResults", "Nenhuma galeria encontrada", "No galleries found");
    add("empty.selectGallery", "Selecione uma galeria para ver detalhes", "Select a gallery to view details");
    add("status.loading", "Carregando...", "Loading...");
}

} // namespace acervo
