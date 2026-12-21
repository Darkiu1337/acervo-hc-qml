#include "AppController.h"
#include "../core/I18n.h"
#include "../core/Logger.h"
#include "../core/OmarchyTheme.h"
#include "../core/SettingsManager.h"
#include "../models/GalleryTypes.h"
#include "../network/ArchiveBotClient.h"
#include "../network/CookieJar.h"
#include "../network/EHClient.h"
#include "../network/XlecxClient.h"
#include "../reader/AcervoImageProvider.h"
#include "../reader/ImageCacheManager.h"
#include "../reader/ReaderController.h"
#include "BrowseController.h"
#include "DetailController.h"

#include <QClipboard>
#include <QDesktopServices>
#include <QGuiApplication>
#include <QUrl>

namespace acervo {

AppController::AppController(SettingsManager* settings, OmarchyTheme* theme, I18n* i18n,
                             CookieJar* cookies, EHClient* eh, XlecxClient* xlecx,
                             ArchiveBotClient* archiveBot, ImageCacheManager* imageCache,
                             BrowseController* browse, DetailController* detail,
                             ReaderController* reader, QObject* parent)
    : QObject(parent), m_settings(settings), m_theme(theme), m_i18n(i18n),
      m_cookies(cookies), m_eh(eh), m_xlecx(xlecx), m_archiveBot(archiveBot),
      m_imageCache(imageCache), m_browse(browse), m_detail(detail), m_reader(reader) {
    if (m_settings && m_theme) {
        m_theme->setThemeMode(m_settings->themeMode());
        m_theme->setCustomAccent(m_settings->customAccent());
        connect(m_settings, &SettingsManager::themeChanged, this, [this]() {
            m_theme->setThemeMode(m_settings->themeMode());
            m_theme->setCustomAccent(m_settings->customAccent());
        });
    }
    if (m_settings && m_i18n) {
        m_i18n->setLocale(m_settings->locale());
        connect(m_settings, &SettingsManager::localeChanged, this, [this]() {
            m_i18n->setLocale(m_settings->locale());
        });
    }
    if (m_imageCache) {
        connect(m_imageCache, &ImageCacheManager::diskCacheChanged, this, &AppController::imageCacheChanged);
    }
}

void AppController::setCurrentTab(const QString& tab) {
    if (m_currentTab == tab) return;
    m_currentTab = tab;
    emit currentTabChanged();
    if (m_browse) m_browse->ensureTabLoaded(tab);
}

void AppController::toggleEhSite() {
    if (!m_settings) return;
    if (m_settings->ehSite() == QLatin1String("EH")) {
        if (!m_cookies || !m_cookies->isEhLoggedIn()) {
            showToast(QStringLiteral("Faça login no E-Hentai para usar o ExHentai"), QStringLiteral("warn"));
            return;
        }
        m_settings->setEhSite(QStringLiteral("EX"));
        if (m_cookies) m_cookies->removeEhCookie(QStringLiteral("sp"));
        showToast(QStringLiteral("Alternado para ExHentai"), QStringLiteral("info"));
    } else {
        m_settings->setEhSite(QStringLiteral("EH"));
        if (m_cookies) m_cookies->removeEhCookie(QStringLiteral("sp"));
        showToast(QStringLiteral("Alternado para E-Hentai"), QStringLiteral("info"));
    }
    if (m_browse) m_browse->refreshCurrentFeed(m_currentTab);
}

void AppController::openGalleryUrl(const QString& url) {
    if (m_detail) m_detail->openByUrl(url);
}

void AppController::checkClipboard() {
    if (!m_settings || !m_settings->checkClipboard()) return;
    const QClipboard* cb = QGuiApplication::clipboard();
    if (!cb) return;
    const QString text = cb->text().trimmed();
    if (text.isEmpty() || text == m_lastSeenClipboard) return;
    if (ParsedGalleryUrl::tryParse(text).has_value()) {
        m_lastSeenClipboard = text;
        m_clipboardUrlPrompt = text;
        emit clipboardPromptChanged();
    }
}

void AppController::dismissClipboardPrompt() {
    if (!m_clipboardUrlPrompt.isEmpty()) {
        m_clipboardUrlPrompt.clear();
        emit clipboardPromptChanged();
    }
}

void AppController::copyText(const QString& text) {
    if (auto* cb = QGuiApplication::clipboard()) {
        cb->setText(text);
        showToast(QStringLiteral("Copiado para a área de transferência"));
    }
}

void AppController::openExternalUrl(const QString& url) {
    QDesktopServices::openUrl(QUrl(url));
}

void AppController::openInFileManager(const QString& path) {
    QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}

QString AppController::netImageUrl(const QString& url, const QString& source) const {
    return AcervoImageProvider::makeNetUrl(url, source);
}

QString AppController::fileImageUrl(const QString& path) const {
    return AcervoImageProvider::makeFileUrl(path);
}

QString AppController::spriteImageUrl(const QString& url, const QString& source, int x, int y, int w, int h) const {
    return AcervoImageProvider::makeSpriteUrl(url, source, x, y, w, h);
}

QString AppController::formatBytes(qint64 bytes) const {
    if (bytes < 1024) return QStringLiteral("%1 B").arg(bytes);
    if (bytes < 1024 * 1024) return QStringLiteral("%1 KB").arg(bytes / 1024.0, 0, 'f', 1);
    if (bytes < 1024LL * 1024 * 1024) return QStringLiteral("%1 MB").arg(bytes / (1024.0 * 1024.0), 0, 'f', 1);
    return QStringLiteral("%1 GB").arg(bytes / (1024.0 * 1024.0 * 1024.0), 0, 'f', 2);
}

void AppController::loginEh(const QString& user, const QString& pass) {
    if (!m_eh) return;
    m_eh->loginWithPassword(user, pass, [this](bool ok, QString err) {
        if (ok) {
            showToast(QStringLiteral("Login no E-Hentai realizado com sucesso"));
            fetchEhProfileAndLimit();
        } else {
            showToast(err, QStringLiteral("error"));
        }
    });
}

void AppController::importEhCookies(const QString& raw) {
    if (!m_cookies) return;
    if (m_cookies->importEhCookieString(raw)) {
        showToast(QStringLiteral("Cookies do E-Hentai importados"));
        fetchEhProfileAndLimit();
    } else {
        showToast(QStringLiteral("Formato inválido (necessário ipb_member_id e ipb_pass_hash)"), QStringLiteral("error"));
    }
}

void AppController::refreshIgneous() {
    if (!m_eh) return;
    m_eh->refreshIgneous([this](bool ok, QString err) {
        showToast(ok ? QStringLiteral("Cookie igneous atualizado com sucesso!") : err,
                  ok ? QStringLiteral("info") : QStringLiteral("error"));
    });
}

void AppController::fetchEhProfileAndLimit() {
    if (!m_eh) return;
    m_eh->fetchProfile([](EHProfileInfo, QString) {});
    m_eh->fetchImageLimit([this](EHImageLimitInfo info, QString err) {
        if (!err.isEmpty()) return;
        m_imageLimitInfo = {
            {QStringLiteral("current"), info.current},
            {QStringLiteral("limit"), info.limit},
            {QStringLiteral("resetCost"), info.resetCost},
        };
        emit imageLimitChanged();
    });
}

void AppController::resetEhImageLimit() {
    if (!m_eh) return;
    m_eh->resetImageLimit([this](bool ok, QString err) {
        showToast(ok ? QStringLiteral("Limite de imagens redefinido!") : err,
                  ok ? QStringLiteral("info") : QStringLiteral("error"));
        if (ok) fetchEhProfileAndLimit();
    });
}

void AppController::loginXlecx(const QString& user, const QString& pass) {
    if (!m_xlecx) return;
    m_xlecx->login(user, pass, [this](bool ok, QString err) {
        showToast(ok ? QStringLiteral("Conta Xlecx conectada!") : err,
                  ok ? QStringLiteral("info") : QStringLiteral("error"));
    });
}

void AppController::importXlecxCookies(const QString& raw) {
    if (!m_cookies) return;
    if (m_cookies->importXlecxCookieString(raw)) {
        showToast(QStringLiteral("Cookies do Xlecx importados"));
        if (m_xlecx) m_xlecx->verifySession([](bool, QString) {});
    } else {
        showToast(QStringLiteral("Cookies inválidos (necessário dle_user_id e dle_password)"), QStringLiteral("error"));
    }
}

void AppController::checkArchiveBotBalance() {
    if (!m_archiveBot) return;
    m_archiveBot->checkBalance([this](bool ok, int bal, QString err) {
        showToast(ok ? QStringLiteral("Saldo Archive Bot: %1 GP").arg(bal) : err,
                  ok ? QStringLiteral("info") : QStringLiteral("error"));
    });
}

void AppController::checkInArchiveBot() {
    if (!m_archiveBot) return;
    m_archiveBot->checkIn([this](bool ok, int reward, int bal, QString err) {
        showToast(ok ? QStringLiteral("Check-in: +%1 GP (saldo: %2 GP)").arg(reward).arg(bal) : err,
                  ok ? QStringLiteral("info") : QStringLiteral("error"));
    });
}

qint64 AppController::imageCacheBytes() const {
    return m_imageCache ? m_imageCache->cachedDiskCacheBytes() : 0;
}

void AppController::refreshImageCacheBytes() {
    if (m_imageCache) {
        m_imageCache->refreshDiskCacheBytesAsync();
    }
}

void AppController::clearImageCache() {
    if (m_imageCache) {
        m_imageCache->clearDiskCache();
        showToast(QStringLiteral("Cache de imagens limpo"));
    }
}

QStringList AppController::logFiles() const {
    return Logger::instance().listLogFiles();
}

QString AppController::readLogFile(const QString& relPath) const {
    return Logger::instance().readLogFile(relPath);
}

void AppController::clearLogs() {
    Logger::instance().clearLogs();
    showToast(QStringLiteral("Logs removidos"));
}

void AppController::showToast(const QString& message, const QString& kind) {
    emit toastTriggered(message, kind);
}

} // namespace acervo
