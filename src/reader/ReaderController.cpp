#include "ReaderController.h"
#include "../core/AppPaths.h"
#include "../core/DatabaseManager.h"
#include "../core/SettingsManager.h"
#include "../network/EHClient.h"
#include "../services/ExternalViewerService.h"
#include "../services/NeuralUpscaleService.h"
#include "../services/ReadProgressService.h"
#include "AcervoImageProvider.h"
#include "ImageCacheManager.h"

#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPointer>
#include <QtConcurrent>

namespace acervo {

ReaderController::ReaderController(DatabaseManager* db, SettingsManager* settings, EHClient* eh,
                                   ImageCacheManager* imageCache, ReadProgressService* readProgress,
                                   NeuralUpscaleService* neural, ExternalViewerService* externalViewer,
                                   QObject* parent)
    : QObject(parent), m_db(db), m_settings(settings), m_eh(eh), m_imageCache(imageCache),
      m_readProgress(readProgress), m_neural(neural), m_externalViewer(externalViewer) {
    connect(&m_autoTimer, &QTimer::timeout, this, &ReaderController::nextSlot);
    m_progressTimer.setInterval(5000);
    connect(&m_progressTimer, &QTimer::timeout, this, &ReaderController::flushProgress);

    connect(&m_pageModel, &QAbstractItemModel::dataChanged, this,
            [this](const QModelIndex& topLeft, const QModelIndex& bottomRight) {
                if (m_currentSlot >= topLeft.row() && m_currentSlot <= bottomRight.row()) {
                    emit activeSlotChanged();
                }
            });
    connect(&m_pageModel, &QAbstractItemModel::modelReset, this, &ReaderController::activeSlotChanged);

    if (m_settings) {
        connect(m_settings, &SettingsManager::readerSettingsChanged, this, [this]() {
            if (!m_active) return;
            rebuildSlots();
            emit layoutChanged();
        });
        connect(m_settings, &SettingsManager::neuralSettingsChanged, this, [this]() {
            if (!m_active) return;
            for (auto& p : m_pages) p.upscaledPath.clear();
            rebuildSlots();
            emit upscaleStateChanged();
            if (neuralEffectiveEnabled()) preloadAround(m_currentPage);
        });
    }
}

ReaderController::~ReaderController() {
    if (m_active) {
        flushProgress();
        saveSpreadFlags();
    }
}

int ReaderController::effectiveReadDirection() const {
    if (m_sessionDirectionOverride >= 0) return m_sessionDirectionOverride;
    return m_settings ? m_settings->readDirection() : 0;
}

bool ReaderController::isRtl() const {
    const int d = effectiveReadDirection();
    return d == 1 || d == 3 || d == 5 || d == 8;
}

bool ReaderController::isVertical() const {
    return effectiveReadDirection() == 6;
}

bool ReaderController::isDoubleColumn() const {
    const int d = effectiveReadDirection();
    return d == 4 || d == 5;
}

bool ReaderController::isHorizontalList() const {
    const int d = effectiveReadDirection();
    return d == 7 || d == 8;
}

bool ReaderController::isFitWidth() const {
    const int d = effectiveReadDirection();
    return d == 2 || d == 3;
}

bool ReaderController::neuralEffectiveEnabled() const {
    if (!m_settings || !m_neural) return false;
    const QString perGallery = m_settings->galleryNeuralMode(m_gid);
    bool enabled = m_settings->enableNeuralUpscale();
    if (perGallery == QLatin1String("on")) enabled = true;
    else if (perGallery == QLatin1String("off")) enabled = false;
    return enabled && m_neural->isModelInstalled(m_settings->neuralUpscaleModel());
}

QString ReaderController::neuralBadgeText() const {
    if (!m_settings) return {};
    if (!neuralEffectiveEnabled()) return QStringLiteral("Upscale: Off");
    const auto models = NeuralUpscaleService::allModels();
    const int idx = qBound(0, m_settings->neuralUpscaleModel(), static_cast<int>(models.size()) - 1);
    return QStringLiteral("Vulkan: %1").arg(models.at(idx).label);
}

QVariantMap ReaderController::activeSlotVariant() const {
    const auto& list = m_pageModel.slotsList();
    if (list.isEmpty()) return {};
    const int idx = qBound(0, m_currentSlot, static_cast<int>(list.size()) - 1);
    const auto& s = list.at(idx);
    return {
        {QStringLiteral("pageIndex"), s.pageIndex},
        {QStringLiteral("secondPageIndex"), s.secondPageIndex},
        {QStringLiteral("splitHalf"), s.splitHalf},
        {QStringLiteral("imageUrl"), s.imageUrl},
        {QStringLiteral("secondImageUrl"), s.secondImageUrl},
        {QStringLiteral("thumbUrl"), s.thumbUrl},
        {QStringLiteral("status"), s.status},
        {QStringLiteral("errorMessage"), s.errorMessage},
        {QStringLiteral("width"), s.width},
        {QStringLiteral("height"), s.height},
        {QStringLiteral("isSpread"), s.isSpread},
        {QStringLiteral("isUpscaled"), s.isUpscaled},
    };
}

QVariantList ReaderController::thumbnailsVariant() const {
    QVariantList out;
    out.reserve(m_pages.size());
    for (const auto& p : m_pages) {
        out.append(QVariantMap{
            {QStringLiteral("pageIndex"), p.pageIndex},
            {QStringLiteral("thumbUrl"), p.thumbProviderUrl},
        });
    }
    return out;
}

void ReaderController::loadSpreadFlags() {
    m_spreadPages.clear();
    if (!m_db || m_gid <= 0) return;
    if (const auto raw = m_db->getConfig(QStringLiteral("isSpreadPage"), QString::number(m_gid)); raw.has_value()) {
        for (const auto& v : QJsonDocument::fromJson(raw->toUtf8()).array()) {
            m_spreadPages.insert(v.toInt());
        }
    }
}

void ReaderController::saveSpreadFlags() {
    if (!m_db || m_gid <= 0) return;
    QJsonArray arr;
    for (int idx : m_spreadPages) arr.append(idx);
    m_db->setConfig(QStringLiteral("isSpreadPage"),
                    QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact)),
                    QString::number(m_gid), false);
}

void ReaderController::openOnline(const GalleryDetail& detail, int startPage) {
    ++m_generation;
    m_autoTimer.stop();
    m_autoModeActive = false;

    m_gid = detail.gallery.gid;
    m_source = detail.gallery.source;
    m_galleryUrl = detail.gallery.galleryUrl;
    m_title = detail.gallery.title;
    m_readMode = QStringLiteral("online");
    m_totalPages = qMax(detail.gallery.pageCount, static_cast<int>(detail.thumbnails.size()));
    m_rawThumbs = detail.thumbnails;
    m_thumbsPerPage = (detail.thumbnailsPageCount > 1 && m_totalPages > 0 &&
                       detail.thumbnailsPageCount <= (m_totalPages + 39) / 40)
                          ? 40
                          : 20;
    m_fetchedThumbPages.clear();
    m_pendingThumbWaiters.clear();
    m_fetchedThumbPages.insert(detail.thumbnailsCurrentPage);
    m_sessionDirectionOverride = -1;

    // Auto-detect webtoon tag per-session (without mutating global Settings::readDirection)
    if (m_settings && m_settings->autoDetectWebtoon()) {
        for (const auto& t : detail.fullTags) {
            if (t.key.compare(QStringLiteral("webtoon"), Qt::CaseInsensitive) == 0) {
                m_sessionDirectionOverride = 6;
                break;
            }
        }
    }

    loadSpreadFlags();
    m_pages.clear();
    m_pages.resize(m_totalPages);
    const QString srcStr = sourceName(m_source);
    for (int i = 0; i < m_totalPages; ++i) {
        m_pages[i].pageIndex = i;
        m_pages[i].isSpread = m_spreadPages.contains(i);
    }
    for (const auto& th : detail.thumbnails) {
        if (th.pageIndex >= 0 && th.pageIndex < m_totalPages) {
            auto& pe = m_pages[th.pageIndex];
            pe.href = th.href;
            pe.resolvedImageUrl = th.fullUrl;
            pe.thumbProviderUrl = (!th.isLarge && th.width > 0 && th.height > 0)
                                      ? AcervoImageProvider::makeSpriteUrl(th.thumbUrl, srcStr, th.offsetX, th.offsetY, th.width, th.height)
                                      : AcervoImageProvider::makeNetUrl(th.thumbUrl, srcStr);
            if (th.width > 0 && th.height > 0 && th.isLarge) {
                pe.width = th.width;
                pe.height = th.height;
                if (th.width > th.height) {
                    pe.isSpread = true;
                    m_spreadPages.insert(th.pageIndex);
                }
            }
        }
    }

    int target = startPage;
    if (target < 0 && m_readProgress) target = m_readProgress->getProgress(m_gid);
    m_currentPage = qBound(0, target, qMax(0, m_totalPages - 1));
    m_zoomScale = 1.0;

    if (m_neural) {
        m_neural->setSessionGeneration(m_generation);
        m_neural->setFocusPage(m_currentPage);
    }

    m_active = true;
    rebuildSlots();
    m_currentSlot = m_pageModel.slotIndexForPage(m_currentPage);
    m_progressTimer.start();

    emit activeChanged();
    emit sessionChanged();
    emit thumbnailsChanged();
    emit layoutChanged();
    emit upscaleStateChanged();
    emit zoomChanged();
    emit currentPageChanged();
    emit activeSlotChanged();

    preloadAround(m_currentPage);
}

void ReaderController::openLocalFiles(qint64 gid, const QString& title, const QString& mode,
                                      const QStringList& filePaths, int startPage) {
    if (filePaths.isEmpty()) {
        emit toastMessage(QStringLiteral("Nenhuma imagem encontrada para leitura"));
        return;
    }

    if (m_settings && m_settings->useExternalViewer() && m_externalViewer) {
        const int idx = qBound(0, startPage >= 0 ? startPage : (m_readProgress ? m_readProgress->getProgress(gid) : 0),
                               static_cast<int>(filePaths.size()) - 1);
        if (m_externalViewer->openLocalFile(filePaths.at(idx))) return;
    }

    ++m_generation;
    m_autoTimer.stop();
    m_autoModeActive = false;

    m_gid = gid;
    m_source = sourceFromGid(gid);
    m_galleryUrl.clear();
    m_title = title;
    m_readMode = mode;
    m_totalPages = static_cast<int>(filePaths.size());
    m_rawThumbs.clear();
    m_fetchedThumbPages.clear();
    m_pendingThumbWaiters.clear();
    m_sessionDirectionOverride = -1;

    loadSpreadFlags();
    m_pages.clear();
    m_pages.resize(m_totalPages);
    for (int i = 0; i < m_totalPages; ++i) {
        auto& pe = m_pages[i];
        pe.pageIndex = i;
        pe.localPath = filePaths.at(i);
        pe.thumbProviderUrl = AcervoImageProvider::makeFileUrl(pe.localPath);
        pe.status = QStringLiteral("ready");
        pe.isSpread = m_spreadPages.contains(i);
    }

    int target = startPage;
    if (target < 0 && m_readProgress) target = m_readProgress->getProgress(m_gid);
    m_currentPage = qBound(0, target, qMax(0, m_totalPages - 1));
    m_zoomScale = 1.0;

    if (m_neural) {
        m_neural->setSessionGeneration(m_generation);
        m_neural->setFocusPage(m_currentPage);
    }

    m_active = true;
    rebuildSlots();
    m_currentSlot = m_pageModel.slotIndexForPage(m_currentPage);
    m_progressTimer.start();

    emit activeChanged();
    emit sessionChanged();
    emit thumbnailsChanged();
    emit layoutChanged();
    emit upscaleStateChanged();
    emit zoomChanged();
    emit currentPageChanged();
    emit activeSlotChanged();

    preloadAround(m_currentPage);

    // Probe image dimensions off the main thread so opening large local galleries is instant
    const int gen = m_generation;
    const int focusIdx = m_currentPage;
    QPointer<ReaderController> self(this);
    (void)QtConcurrent::run([self, gen, filePaths, focusIdx]() {
        struct DimResult { int index; int w; int h; };
        QList<int> order;
        order.reserve(filePaths.size());
        const int total = static_cast<int>(filePaths.size());
        const int start = qBound(0, focusIdx, qMax(0, total - 1));
        for (int i = start; i < total; ++i) order.append(i);
        for (int i = start - 1; i >= 0; --i) order.append(i);

        QList<DimResult> results;
        results.reserve(total);
        for (int idx : order) {
            if (!self || self->m_generation != gen) return;
            QImageReader ir(filePaths.at(idx));
            ir.setDecideFormatFromContent(true);
            ir.setAutoTransform(true);
            const QSize sz = ir.size();
            if (sz.isValid()) {
                const bool swapDims = (ir.transformation() & QImageIOHandler::TransformationRotate90) != 0;
                results.append({idx, swapDims ? sz.height() : sz.width(), swapDims ? sz.width() : sz.height()});
            }
        }

        if (!self) return;
        QMetaObject::invokeMethod(self, [self, gen, results]() {
            if (!self || self->m_generation != gen) return;
            bool anySpreadChanged = false;
            for (const auto& r : results) {
                if (r.index < 0 || r.index >= self->m_pages.size()) continue;
                auto& pe = self->m_pages[r.index];
                pe.width = r.w;
                pe.height = r.h;
                const bool nowSpread = (r.w > r.h);
                if (nowSpread != pe.isSpread) {
                    pe.isSpread = nowSpread;
                    if (nowSpread) self->m_spreadPages.insert(r.index);
                    else self->m_spreadPages.remove(r.index);
                    anySpreadChanged = true;
                }
                self->m_pageModel.updatePageState(r.index, QString(), pe.status, pe.error, r.w, r.h, !pe.upscaledPath.isEmpty());
            }
            if (anySpreadChanged && self->m_settings && (self->m_settings->splitWidePages() || self->isDoubleColumn())) {
                self->rebuildSlots();
            }
        }, Qt::QueuedConnection);
    });
}

void ReaderController::close() {
    if (!m_active) return;
    flushProgress();
    saveSpreadFlags();
    m_autoTimer.stop();
    m_progressTimer.stop();
    m_autoModeActive = false;
    if (m_neural) m_neural->cancelAllJobs();
    m_active = false;
    emit activeChanged();
    emit autoModeChanged();
}

void ReaderController::rebuildSlots() {
    QList<ReaderPageSlot> slotsList;
    const bool splitWide = m_settings && m_settings->splitWidePages() && !isDoubleColumn();
    const bool reverseSplit = m_settings && m_settings->reverseSplitWidePages();
    const bool firstHalfRight = (isRtl() || isVertical()) ? !reverseSplit : reverseSplit;
    const bool firstAlone = !m_settings || m_settings->displayFirstPageAlone();

    auto effectiveUrlFor = [this](const PageEntry& p) -> QString {
        if (!p.upscaledPath.isEmpty() && neuralEffectiveEnabled()) {
            return AcervoImageProvider::makeFileUrl(p.upscaledPath);
        }
        if (!p.localPath.isEmpty()) return AcervoImageProvider::makeFileUrl(p.localPath);
        if (!p.resolvedImageUrl.isEmpty()) return AcervoImageProvider::makeNetUrl(p.resolvedImageUrl, sourceName(m_source));
        return {};
    };

    if (isDoubleColumn()) {
        int i = 0;
        bool isolateNext = firstAlone;
        while (i < m_pages.size()) {
            const auto& p1 = m_pages.at(i);
            ReaderPageSlot slot;
            slot.pageIndex = p1.pageIndex;
            slot.imageUrl = effectiveUrlFor(p1);
            slot.thumbUrl = p1.thumbProviderUrl;
            slot.status = p1.status;
            slot.errorMessage = p1.error;
            slot.width = p1.width;
            slot.height = p1.height;
            slot.isSpread = p1.isSpread;
            slot.isUpscaled = !p1.upscaledPath.isEmpty();

            if (p1.isSpread) {
                slotsList.append(std::move(slot));
                // Do not re-isolate subsequent pages after mid-chapter spreads;
                // firstPageAlone applies only to page 0 (cover).
                isolateNext = false;
                ++i;
                continue;
            }
            if (isolateNext) {
                slotsList.append(std::move(slot));
                isolateNext = false;
                ++i;
                continue;
            }
            if (i + 1 < m_pages.size() && !m_pages.at(i + 1).isSpread) {
                const auto& p2 = m_pages.at(i + 1);
                slot.secondPageIndex = p2.pageIndex;
                slot.secondImageUrl = effectiveUrlFor(p2);
                slotsList.append(std::move(slot));
                i += 2;
            } else {
                slotsList.append(std::move(slot));
                ++i;
            }
        }
    } else {
        for (const auto& p : m_pages) {
            const QString baseUrl = effectiveUrlFor(p);
            if (splitWide && p.isSpread) {
                const QString h1 = firstHalfRight ? QStringLiteral("right") : QStringLiteral("left");
                const QString h2 = firstHalfRight ? QStringLiteral("left") : QStringLiteral("right");
                for (const QString& half : {h1, h2}) {
                    ReaderPageSlot s;
                    s.pageIndex = p.pageIndex;
                    s.splitHalf = half;
                    s.imageUrl = baseUrl.isEmpty() ? QString() : (baseUrl + QStringLiteral("&split=") + half);
                    s.thumbUrl = p.thumbProviderUrl;
                    s.status = p.status;
                    s.errorMessage = p.error;
                    s.width = p.width / 2;
                    s.height = p.height;
                    s.isSpread = true;
                    s.isUpscaled = !p.upscaledPath.isEmpty();
                    slotsList.append(std::move(s));
                }
            } else {
                ReaderPageSlot s;
                s.pageIndex = p.pageIndex;
                s.imageUrl = baseUrl;
                s.thumbUrl = p.thumbProviderUrl;
                s.status = p.status;
                s.errorMessage = p.error;
                s.width = p.width;
                s.height = p.height;
                s.isSpread = p.isSpread;
                s.isUpscaled = !p.upscaledPath.isEmpty();
                slotsList.append(std::move(s));
            }
        }
    }

    // Preserve current splitHalf across background spread rebuilds
    QString prevHalf;
    if (m_currentSlot >= 0 && m_currentSlot < m_pageModel.slotsList().size()) {
        prevHalf = m_pageModel.slotsList().at(m_currentSlot).splitHalf;
    }
    const int oldSlot = m_currentSlot;
    m_pageModel.setSlots(slotsList);
    int newSlot = m_pageModel.slotIndexForPage(m_currentPage);
    if (!prevHalf.isEmpty()) {
        const auto& sl = m_pageModel.slotsList();
        for (int i = 0; i < sl.size(); ++i) {
            if (sl.at(i).pageIndex == m_currentPage && sl.at(i).splitHalf == prevHalf) {
                newSlot = i;
                break;
            }
        }
    }
    m_currentSlot = newSlot;
    if (m_currentSlot != oldSlot) {
        emit currentPageChanged();
        emit activeSlotChanged();
    }
}

void ReaderController::goToPage(int pageIndex) {
    if (m_totalPages <= 0) return;
    const int clamped = qBound(0, pageIndex, m_totalPages - 1);
    const int slot = m_pageModel.slotIndexForPage(clamped);
    m_currentPage = clamped;
    m_currentSlot = slot;
    if (m_neural) m_neural->setFocusPage(m_currentPage);
    emit currentPageChanged();
    emit activeSlotChanged();
    preloadAround(m_currentPage);
}

void ReaderController::goToSlot(int slotIndex) {
    if (m_pageModel.count() <= 0) return;
    const int clamped = qBound(0, slotIndex, m_pageModel.count() - 1);
    m_currentSlot = clamped;
    m_currentPage = m_pageModel.slotsList().at(clamped).pageIndex;
    if (m_neural) m_neural->setFocusPage(m_currentPage);
    emit currentPageChanged();
    emit activeSlotChanged();
    preloadAround(m_currentPage);
}

void ReaderController::nextSlot() {
    if (m_currentSlot + 1 < m_pageModel.count()) {
        goToSlot(m_currentSlot + 1);
    } else if (m_autoModeActive) {
        toggleAutoMode();
    }
}

void ReaderController::prevSlot() {
    if (m_currentSlot > 0) goToSlot(m_currentSlot - 1);
}

void ReaderController::setZoomScale(double s) {
    const double clamped = qBound(1.0, s, 4.0);
    if (qFuzzyCompare(m_zoomScale, clamped)) return;
    m_zoomScale = clamped;
    emit zoomChanged();
}

void ReaderController::zoomIn() {
    const double step = (m_settings ? m_settings->zoomStepPercent() : 8) / 100.0;
    setZoomScale(m_zoomScale * (1.0 + step));
}

void ReaderController::zoomOut() {
    const double step = (m_settings ? m_settings->zoomStepPercent() : 8) / 100.0;
    setZoomScale(m_zoomScale / (1.0 + step));
}

void ReaderController::resetZoom() {
    setZoomScale(1.0);
}

void ReaderController::toggleAutoMode() {
    m_autoModeActive = !m_autoModeActive;
    if (m_autoModeActive) {
        const double sec = m_settings ? qBound(0.5, m_settings->autoModeInterval(), 30.0) : 2.5;
        m_autoTimer.start(static_cast<int>(sec * 1000));
    } else {
        m_autoTimer.stop();
    }
    emit autoModeChanged();
}

void ReaderController::toggleGalleryNeuralUpscale() {
    if (!m_settings) return;
    if (m_neural && !m_neural->isModelInstalled(m_settings->neuralUpscaleModel())) {
        emit toastMessage(QStringLiteral("Instale um modelo neural em Configurações → Upscale Neural"));
        return;
    }
    const bool currentlyOn = neuralEffectiveEnabled();
    m_settings->setGalleryNeuralMode(m_gid, currentlyOn ? QStringLiteral("off") : QStringLiteral("on"));
    rebuildSlots();
    emit upscaleStateChanged();
    if (!currentlyOn) preloadAround(m_currentPage);
    emit toastMessage(!currentlyOn ? QStringLiteral("Upscale neural ativado nesta galeria")
                                   : QStringLiteral("Upscale neural desativado nesta galeria"));
}

void ReaderController::toggleFirstPageAlone() {
    if (!m_settings) return;
    m_settings->setDisplayFirstPageAlone(!m_settings->displayFirstPageAlone());
}

void ReaderController::toggleSplitWidePages() {
    if (!m_settings) return;
    m_settings->setSplitWidePages(!m_settings->splitWidePages());
}

void ReaderController::setReadDirection(int dir) {
    m_sessionDirectionOverride = -1;
    if (m_settings) {
        const bool same = (m_settings->readDirection() == dir);
        m_settings->setReadDirection(dir);
        if (same && m_active) {
            rebuildSlots();
            emit layoutChanged();
        }
    }
}

void ReaderController::preloadAround(int centerPage) {
    if (m_totalPages <= 0) return;
    const int ahead = m_settings ? qBound(1, m_settings->preloadPageCount(), 10) : 3;
    const int start = qMax(0, centerPage - 1);
    const int end = qMin(m_totalPages - 1, centerPage + ahead);

    // Load current page first, then ahead, then behind
    ensurePageLoaded(centerPage);
    for (int i = centerPage + 1; i <= end; ++i) ensurePageLoaded(i);
    for (int i = centerPage - 1; i >= start; --i) ensurePageLoaded(i);

    // Proactively prefetch the next thumbnail batch in the background so the bottom HUD strip
    // is already populated past page 20 when opened.
    if (m_source == GallerySource::EH && !m_galleryUrl.isEmpty() && m_totalPages > m_thumbsPerPage) {
        const int nextBatchIdx = qMin(m_totalPages - 1, ((centerPage / m_thumbsPerPage) + 1) * m_thumbsPerPage);
        if (!m_fetchedThumbPages.contains(nextBatchIdx / m_thumbsPerPage)) {
            const int gen = m_generation;
            QTimer::singleShot(500, this, [this, gen, nextBatchIdx]() {
                if (m_active && gen == m_generation) {
                    ensureThumbnailsForPage(nextBatchIdx, false);
                }
            });
        }
    }
}

void ReaderController::requestThumbnailsForPage(int pageIndex) {
    ensureThumbnailsForPage(pageIndex, false);
}

void ReaderController::ensureThumbnailsForPage(int pageIndex, bool loadPageAfter) {
    if (m_source != GallerySource::EH || !m_eh || m_galleryUrl.isEmpty()) return;
    if (pageIndex < 0 || pageIndex >= m_pages.size()) return;
    const int perPage = qMax(20, m_thumbsPerPage);
    const int thumbPage = pageIndex / perPage;
    if (loadPageAfter) {
        m_pendingThumbWaiters[thumbPage].insert(pageIndex);
    }
    if (m_fetchedThumbPages.contains(thumbPage)) return;
    m_fetchedThumbPages.insert(thumbPage);

    const int gen = m_generation;
    m_eh->fetchDetail(m_galleryUrl, thumbPage, false, false, [this, gen, thumbPage](std::optional<GalleryDetail> det, QString) {
        if (gen != m_generation) return;
        const QSet<int> waiters = m_pendingThumbWaiters.take(thumbPage);
        if (!det.has_value()) {
            // Allow future retries instead of permanently bricking this thumbnail batch
            m_fetchedThumbPages.remove(thumbPage);
            for (int pIdx : waiters) {
                if (pIdx >= 0 && pIdx < m_pages.size() && m_pages[pIdx].status == QLatin1String("loading")) {
                    m_pages[pIdx].status = QStringLiteral("error");
                    m_pages[pIdx].error = QStringLiteral("Falha ao carregar índice de páginas");
                    m_pageModel.updatePageState(pIdx, {}, m_pages[pIdx].status, m_pages[pIdx].error, 0, 0, false);
                }
            }
            return;
        }
        bool updated = false;
        for (const auto& th : det->thumbnails) {
            if (th.pageIndex >= 0 && th.pageIndex < m_pages.size()) {
                m_pages[th.pageIndex].href = th.href;
                m_pages[th.pageIndex].thumbProviderUrl =
                    (!th.isLarge && th.width > 0 && th.height > 0)
                        ? AcervoImageProvider::makeSpriteUrl(th.thumbUrl, QStringLiteral("eh"), th.offsetX, th.offsetY, th.width, th.height)
                        : AcervoImageProvider::makeNetUrl(th.thumbUrl, QStringLiteral("eh"));
                updated = true;
            }
        }
        if (updated) emit thumbnailsChanged();
        for (int pIdx : waiters) {
            ensurePageLoaded(pIdx);
        }
    });
}

void ReaderController::ensurePageLoaded(int pageIndex, bool forceReload) {
    if (pageIndex < 0 || pageIndex >= m_pages.size()) return;
    auto& pe = m_pages[pageIndex];

    if (!pe.localPath.isEmpty()) {
        requestNeuralIfNeeded(pageIndex);
        return;
    }

    if (!forceReload && (pe.status == QLatin1String("loading") || pe.status == QLatin1String("ready"))) {
        if (pe.status == QLatin1String("ready")) requestNeuralIfNeeded(pageIndex);
        return;
    }

    if (pe.href.isEmpty() && pe.resolvedImageUrl.isEmpty()) {
        ensureThumbnailsForPage(pageIndex);
        return;
    }

    const int gen = m_generation;
    pe.status = QStringLiteral("loading");
    pe.error.clear();
    m_pageModel.updatePageState(pageIndex, {}, pe.status, {}, pe.width, pe.height, false);

    auto finishWithImageUrl = [this, gen, pageIndex](const QString& imgUrl, const QString& origUrl, const QString& nl, int w, int h) {
        if (gen != m_generation || pageIndex >= m_pages.size()) return;
        auto& p = m_pages[pageIndex];
        p.resolvedImageUrl = imgUrl;
        if (!origUrl.isEmpty()) p.originalImageUrl = origUrl;
        if (!nl.isEmpty()) p.reloadKey = nl;
        if (w > 0 && h > 0) {
            p.width = w;
            p.height = h;
            const bool nowSpread = (w > h);
            if (nowSpread != p.isSpread) {
                p.isSpread = nowSpread;
                if (nowSpread) m_spreadPages.insert(pageIndex);
                if (m_settings && m_settings->splitWidePages() && !isDoubleColumn() && nowSpread) {
                    const bool reverseSplit = m_settings->reverseSplitWidePages();
                    const bool firstHalfRight = (isRtl() || isVertical()) ? !reverseSplit : reverseSplit;
                    const QString h1 = firstHalfRight ? QStringLiteral("right") : QStringLiteral("left");
                    const QString h2 = firstHalfRight ? QStringLiteral("left") : QStringLiteral("right");
                    QString prevHalf;
                    if (m_currentSlot >= 0 && m_currentSlot < m_pageModel.slotsList().size()) {
                        prevHalf = m_pageModel.slotsList().at(m_currentSlot).splitHalf;
                    }
                    if (!m_pageModel.splitPageSlot(pageIndex, h1, h2, w, h)) {
                        rebuildSlots();
                    } else {
                        const auto& sl = m_pageModel.slotsList();
                        for (int i = 0; i < sl.size(); ++i) {
                            if (sl.at(i).pageIndex == m_currentPage && (prevHalf.isEmpty() || sl.at(i).splitHalf == prevHalf)) {
                                if (m_currentSlot != i) {
                                    m_currentSlot = i;
                                    emit currentPageChanged();
                                    emit activeSlotChanged();
                                }
                                break;
                            }
                        }
                    }
                } else if (m_settings && (m_settings->splitWidePages() || isDoubleColumn())) {
                    rebuildSlots();
                }
            }
        }

        // Pre-download image bytes to disk cache so QML display + neural upscale are instant
        if (m_imageCache) {
            QPointer<ReaderController> self(this);
            m_imageCache->fetchToDisk(imgUrl, m_source, [self, gen, pageIndex, imgUrl](bool ok, const QString& diskPath, const QString& err) {
                if (!self || gen != self->m_generation || pageIndex >= self->m_pages.size()) return;
                auto& p2 = self->m_pages[pageIndex];
                if (!ok) {
                    p2.status = QStringLiteral("error");
                    p2.error = err.isEmpty() ? QStringLiteral("Falha ao baixar imagem") : err;
                    self->m_pageModel.updatePageState(pageIndex, {}, p2.status, p2.error, p2.width, p2.height, false);
                    return;
                }
                p2.localPath = diskPath;
                p2.status = QStringLiteral("ready");
                self->m_pageModel.updatePageState(pageIndex, AcervoImageProvider::makeFileUrl(diskPath),
                                                  p2.status, {}, p2.width, p2.height, false);
                self->requestNeuralIfNeeded(pageIndex);

                // Probe actual image dimensions off the main thread
                (void)QtConcurrent::run([self, gen, pageIndex, diskPath]() {
                    QImageReader ir(diskPath);
                    ir.setDecideFormatFromContent(true);
                    ir.setAutoTransform(true);
                    const QSize sz = ir.size();
                    if (!sz.isValid() || !self) return;
                    const bool swapDims = (ir.transformation() & QImageIOHandler::TransformationRotate90) != 0;
                    const int rw = swapDims ? sz.height() : sz.width();
                    const int rh = swapDims ? sz.width() : sz.height();
                    QMetaObject::invokeMethod(self, [self, gen, pageIndex, rw, rh]() {
                        if (!self || gen != self->m_generation || pageIndex >= self->m_pages.size()) return;
                        auto& p3 = self->m_pages[pageIndex];
                        p3.width = rw;
                        p3.height = rh;
                        const bool nowSpread = (rw > rh);
                        if (nowSpread != p3.isSpread) {
                            p3.isSpread = nowSpread;
                            if (nowSpread) self->m_spreadPages.insert(pageIndex);
                            if (self->m_settings && self->m_settings->splitWidePages() && !self->isDoubleColumn() && nowSpread) {
                                const bool reverseSplit = self->m_settings->reverseSplitWidePages();
                                const bool firstHalfRight = (self->isRtl() || self->isVertical()) ? !reverseSplit : reverseSplit;
                                const QString h1 = firstHalfRight ? QStringLiteral("right") : QStringLiteral("left");
                                const QString h2 = firstHalfRight ? QStringLiteral("left") : QStringLiteral("right");
                                QString prevHalf;
                                if (self->m_currentSlot >= 0 && self->m_currentSlot < self->m_pageModel.slotsList().size()) {
                                    prevHalf = self->m_pageModel.slotsList().at(self->m_currentSlot).splitHalf;
                                }
                                if (!self->m_pageModel.splitPageSlot(pageIndex, h1, h2, rw, rh)) {
                                    self->rebuildSlots();
                                } else {
                                    const auto& sl = self->m_pageModel.slotsList();
                                    for (int i = 0; i < sl.size(); ++i) {
                                        if (sl.at(i).pageIndex == self->m_currentPage && (prevHalf.isEmpty() || sl.at(i).splitHalf == prevHalf)) {
                                            if (self->m_currentSlot != i) {
                                                self->m_currentSlot = i;
                                                emit self->currentPageChanged();
                                                emit self->activeSlotChanged();
                                            }
                                            break;
                                        }
                                    }
                                }
                                return;
                            }
                            if (self->m_settings && (self->m_settings->splitWidePages() || self->isDoubleColumn())) {
                                self->rebuildSlots();
                                return;
                            }
                        }
                        self->m_pageModel.updatePageState(pageIndex, QString(), p3.status, {}, rw, rh, !p3.upscaledPath.isEmpty());
                    }, Qt::QueuedConnection);
                });
            });
        }
    };

    if (!pe.resolvedImageUrl.isEmpty() && (!forceReload || m_source != GallerySource::EH)) {
        if (forceReload && m_imageCache) m_imageCache->evictUrl(pe.resolvedImageUrl);
        finishWithImageUrl(pe.resolvedImageUrl, pe.originalImageUrl, pe.reloadKey, pe.width, pe.height);
        return;
    }

    if (m_source == GallerySource::EH && m_eh) {
        const QString nl = forceReload ? pe.reloadKey : QString();
        m_eh->fetchImagePage(pe.href, nl, forceReload, [this, gen, pageIndex, finishWithImageUrl](EHImagePageInfo info, QString err) {
            if (gen != m_generation || pageIndex >= m_pages.size()) return;
            if (!err.isEmpty() || info.imageUrl.isEmpty()) {
                m_pages[pageIndex].status = QStringLiteral("error");
                m_pages[pageIndex].error = err;
                m_pageModel.updatePageState(pageIndex, {}, QStringLiteral("error"), err, 0, 0, false);
                return;
            }
            finishWithImageUrl(info.imageUrl, info.originalImageUrl, info.reloadKey, info.width, info.height);
        });
    } else {
        pe.status = QStringLiteral("error");
        pe.error = QStringLiteral("URL da imagem indisponível");
        m_pageModel.updatePageState(pageIndex, {}, pe.status, pe.error, 0, 0, false);
    }
}

void ReaderController::requestNeuralIfNeeded(int pageIndex) {
    if (!neuralEffectiveEnabled() || !m_neural || pageIndex < 0 || pageIndex >= m_pages.size()) return;
    const auto& pe = m_pages.at(pageIndex);
    if (pe.localPath.isEmpty()) return;

    const int gen = m_generation;
    const QString srcKey = QStringLiteral("%1_%2_%3_%4").arg(m_gid).arg(pageIndex).arg(m_reloadSalt).arg(QFileInfo(pe.localPath).fileName());
    m_neural->enqueuePage(gen, pageIndex, srcKey, pe.localPath, QImage(), [this, gen, pageIndex](const QString& outPath) {
        if (gen != m_generation || pageIndex >= m_pages.size() || outPath.isEmpty()) return;
        m_pages[pageIndex].upscaledPath = outPath;
        if (neuralEffectiveEnabled()) {
            m_pageModel.updatePageState(pageIndex, AcervoImageProvider::makeFileUrl(outPath),
                                        QStringLiteral("ready"), {}, m_pages[pageIndex].width, m_pages[pageIndex].height, true);
        }
    });
}

void ReaderController::reloadPage(int pageIndex) {
    if (pageIndex < 0 || pageIndex >= m_pages.size()) return;
    ++m_reloadSalt;
    m_pages[pageIndex].localPath.clear();
    m_pages[pageIndex].upscaledPath.clear();
    m_pages[pageIndex].status = QStringLiteral("idle");
    ensurePageLoaded(pageIndex, true);
}

void ReaderController::copyPageToClipboard(int pageIndex) {
    if (pageIndex < 0 || pageIndex >= m_pages.size()) return;
    const auto& pe = m_pages.at(pageIndex);
    const QString path = !pe.upscaledPath.isEmpty() && neuralEffectiveEnabled() ? pe.upscaledPath : pe.localPath;
    if (path.isEmpty() || !QFile::exists(path)) {
        emit toastMessage(QStringLiteral("Imagem ainda não carregada"));
        return;
    }
    QImage img(path);
    if (!img.isNull()) {
        QGuiApplication::clipboard()->setImage(img);
        emit toastMessage(QStringLiteral("Página %1 copiada para a área de transferência").arg(pageIndex + 1));
    }
}

void ReaderController::savePage(int pageIndex, bool original) {
    if (pageIndex < 0 || pageIndex >= m_pages.size()) return;
    const auto& pe = m_pages.at(pageIndex);
    const QString saveDir = m_settings ? m_settings->singleImageSavePath() : AppPaths::instance().defaultSaveDir();
    QDir().mkpath(saveDir);

    auto detectExt = [](const QString& filePath) -> QString {
        QImageReader ir(filePath);
        ir.setDecideFormatFromContent(true);
        const QByteArray fmt = ir.format().toLower();
        if (fmt == "jpeg" || fmt == "jpg") return QStringLiteral("jpg");
        if (!fmt.isEmpty()) return QString::fromLatin1(fmt);
        const QString suf = QFileInfo(filePath).suffix().toLower();
        return suf.isEmpty() ? QStringLiteral("png") : suf;
    };

    if (original && !pe.originalImageUrl.isEmpty() && m_imageCache) {
        emit toastMessage(QStringLiteral("Baixando imagem original..."));
        const qint64 gid = m_gid;
        m_imageCache->fetchToDisk(pe.originalImageUrl, m_source, [this, gid, pageIndex, saveDir, detectExt](bool ok, const QString& diskPath, const QString& err) {
            if (!ok || diskPath.isEmpty() || !QFile::exists(diskPath)) {
                emit toastMessage(err.isEmpty() ? QStringLiteral("Falha ao baixar imagem original") : err);
                return;
            }
            const QString ext = detectExt(diskPath);
            const QString dest = QDir(saveDir).filePath(QStringLiteral("%1_p%2_orig.%3").arg(gid).arg(pageIndex + 1).arg(ext));
            QFile::remove(dest);
            if (QFile::copy(diskPath, dest)) {
                emit toastMessage(QStringLiteral("Original salvo em %1").arg(dest));
            } else {
                emit toastMessage(QStringLiteral("Falha ao salvar imagem original"));
            }
        });
        return;
    }

    if (!pe.localPath.isEmpty() && QFile::exists(pe.localPath)) {
        const QString src = (!original && !pe.upscaledPath.isEmpty() && neuralEffectiveEnabled()) ? pe.upscaledPath : pe.localPath;
        const QString ext = detectExt(src);
        const QString dest = QDir(saveDir).filePath(QStringLiteral("%1_p%2.%3").arg(m_gid).arg(pageIndex + 1).arg(ext));
        QFile::remove(dest);
        if (QFile::copy(src, dest)) {
            emit toastMessage(QStringLiteral("Salvo em %1").arg(dest));
            return;
        }
    }
    emit toastMessage(QStringLiteral("Imagem ainda não disponível para salvar"));
}

void ReaderController::openCurrentInExternalViewer() {
    if (!m_externalViewer) return;
    if (m_readMode != QLatin1String("online")) {
        if (m_currentPage >= 0 && m_currentPage < m_pages.size()) {
            m_externalViewer->openLocalFile(m_pages.at(m_currentPage).localPath);
        }
        return;
    }
    // Build full thumbnail list from m_pages so pages past batch 0 are included
    QList<GalleryThumbnail> allPages;
    allPages.reserve(m_pages.size());
    for (const auto& p : m_pages) {
        GalleryThumbnail th;
        th.pageIndex = p.pageIndex;
        th.href = p.href;
        th.fullUrl = p.resolvedImageUrl;
        allPages.append(std::move(th));
    }
    m_externalViewer->openOnlineGallery(m_gid, m_source, allPages.isEmpty() ? m_rawThumbs : allPages, m_currentPage);
}

void ReaderController::flushProgress() {
    if (m_active && m_readProgress && m_gid > 0) {
        m_readProgress->setProgress(m_gid, m_currentPage);
    }
}

} // namespace acervo
