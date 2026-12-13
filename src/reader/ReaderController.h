#pragma once

#include "../models/GalleryTypes.h"
#include "../models/ReaderPageModel.h"
#include <QHash>
#include <QObject>
#include <QSet>
#include <QTimer>
#include <QVariantList>

namespace acervo {

class DatabaseManager;
class SettingsManager;
class EHClient;
class ImageCacheManager;
class ReadProgressService;
class NeuralUpscaleService;
class ExternalViewerService;

class ReaderController : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool active READ isActive NOTIFY activeChanged)
    Q_PROPERTY(QString title READ title NOTIFY sessionChanged)
    Q_PROPERTY(qint64 gid READ gid NOTIFY sessionChanged)
    Q_PROPERTY(QString readMode READ readMode NOTIFY sessionChanged)
    Q_PROPERTY(int totalPages READ totalPages NOTIFY sessionChanged)
    Q_PROPERTY(int currentPage READ currentPage NOTIFY currentPageChanged)
    Q_PROPERTY(int currentSlot READ currentSlot NOTIFY currentPageChanged)
    Q_PROPERTY(ReaderPageModel* pageModel READ pageModel CONSTANT)
    Q_PROPERTY(QVariantMap activeSlot READ activeSlotVariant NOTIFY activeSlotChanged)
    Q_PROPERTY(QVariantList thumbnails READ thumbnailsVariant NOTIFY thumbnailsChanged)
    Q_PROPERTY(double zoomScale READ zoomScale WRITE setZoomScale NOTIFY zoomChanged)
    Q_PROPERTY(bool autoModeActive READ autoModeActive NOTIFY autoModeChanged)
    Q_PROPERTY(bool neuralEffectiveEnabled READ neuralEffectiveEnabled NOTIFY upscaleStateChanged)
    Q_PROPERTY(QString neuralBadgeText READ neuralBadgeText NOTIFY upscaleStateChanged)
    Q_PROPERTY(bool isRtl READ isRtl NOTIFY layoutChanged)
    Q_PROPERTY(bool isVertical READ isVertical NOTIFY layoutChanged)
    Q_PROPERTY(bool isDoubleColumn READ isDoubleColumn NOTIFY layoutChanged)
    Q_PROPERTY(bool isHorizontalList READ isHorizontalList NOTIFY layoutChanged)
    Q_PROPERTY(bool isFitWidth READ isFitWidth NOTIFY layoutChanged)

public:
    explicit ReaderController(DatabaseManager* db, SettingsManager* settings, EHClient* eh,
                              ImageCacheManager* imageCache, ReadProgressService* readProgress,
                              NeuralUpscaleService* neural, ExternalViewerService* externalViewer,
                              QObject* parent = nullptr);
    ~ReaderController() override;

    bool isActive() const { return m_active; }
    QString title() const { return m_title; }
    qint64 gid() const { return m_gid; }
    QString readMode() const { return m_readMode; }
    int totalPages() const { return m_totalPages; }
    int currentPage() const { return m_currentPage; }
    int currentSlot() const { return m_currentSlot; }
    ReaderPageModel* pageModel() { return &m_pageModel; }
    QVariantMap activeSlotVariant() const;
    QVariantList thumbnailsVariant() const;

    double zoomScale() const { return m_zoomScale; }
    void setZoomScale(double s);
    bool autoModeActive() const { return m_autoModeActive; }
    bool neuralEffectiveEnabled() const;
    QString neuralBadgeText() const;

    bool isRtl() const;
    bool isVertical() const;
    bool isDoubleColumn() const;
    bool isHorizontalList() const;
    bool isFitWidth() const;

    void openOnline(const GalleryDetail& detail, int startPage = -1);
    void openLocalFiles(qint64 gid, const QString& title, const QString& mode,
                        const QStringList& filePaths, int startPage = -1);

    Q_INVOKABLE void close();
    Q_INVOKABLE void goToPage(int pageIndex);
    Q_INVOKABLE void goToSlot(int slotIndex);
    Q_INVOKABLE void nextSlot();
    Q_INVOKABLE void prevSlot();
    Q_INVOKABLE void zoomIn();
    Q_INVOKABLE void zoomOut();
    Q_INVOKABLE void resetZoom();
    Q_INVOKABLE void toggleAutoMode();
    Q_INVOKABLE void toggleGalleryNeuralUpscale();
    Q_INVOKABLE void toggleFirstPageAlone();
    Q_INVOKABLE void toggleSplitWidePages();
    Q_INVOKABLE void setReadDirection(int dir);

    Q_INVOKABLE void reloadPage(int pageIndex);
    Q_INVOKABLE void requestThumbnailsForPage(int pageIndex);
    Q_INVOKABLE void copyPageToClipboard(int pageIndex);
    Q_INVOKABLE void savePage(int pageIndex, bool original = false);
    Q_INVOKABLE void openCurrentInExternalViewer();

signals:
    void activeChanged();
    void sessionChanged();
    void thumbnailsChanged();
    void currentPageChanged();
    void activeSlotChanged();
    void zoomChanged();
    void autoModeChanged();
    void upscaleStateChanged();
    void layoutChanged();
    void toastMessage(const QString& msg);

private:
    struct PageEntry {
        int pageIndex = 0;
        QString href;
        QString thumbProviderUrl;
        QString resolvedImageUrl;
        QString originalImageUrl;
        QString reloadKey;
        QString localPath;
        QString upscaledPath;
        QString status = QStringLiteral("idle"); // idle, loading, ready, error
        QString error;
        int width = 0;
        int height = 0;
        bool isSpread = false;
    };

    void rebuildSlots();
    void ensurePageLoaded(int pageIndex, bool forceReload = false);
    void preloadAround(int pageIndex);
    void requestNeuralIfNeeded(int pageIndex);
    void loadSpreadFlags();
    void saveSpreadFlags();
    void flushProgress();
    void ensureThumbnailsForPage(int pageIndex, bool loadPageAfter = true);

    int effectiveReadDirection() const;

    DatabaseManager* m_db = nullptr;
    SettingsManager* m_settings = nullptr;
    EHClient* m_eh = nullptr;
    ImageCacheManager* m_imageCache = nullptr;
    ReadProgressService* m_readProgress = nullptr;
    NeuralUpscaleService* m_neural = nullptr;
    ExternalViewerService* m_externalViewer = nullptr;

    bool m_active = false;
    int m_generation = 0;
    int m_sessionDirectionOverride = -1; // -1 = follow Settings::readDirection()
    int m_reloadSalt = 0;
    qint64 m_gid = 0;
    GallerySource m_source = GallerySource::EH;
    QString m_galleryUrl;
    QString m_title;
    QString m_readMode; // online, downloaded, archive, local
    int m_totalPages = 0;
    int m_currentPage = 0;
    int m_currentSlot = 0;
    double m_zoomScale = 1.0;
    bool m_autoModeActive = false;

    QList<PageEntry> m_pages;
    QList<GalleryThumbnail> m_rawThumbs;
    int m_thumbsPerPage = 20;
    QSet<int> m_fetchedThumbPages;
    QHash<int, QSet<int>> m_pendingThumbWaiters; // thumbPage -> pageIndices waiting to load
    QSet<int> m_spreadPages;
    ReaderPageModel m_pageModel;

    QTimer m_autoTimer;
    QTimer m_progressTimer;
};

} // namespace acervo
