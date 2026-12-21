#include "NeuralUpscaleService.h"
#include "../core/AppPaths.h"
#include "../core/Logger.h"
#include "../core/SettingsManager.h"
#include "../network/NetworkClient.h"
#include "DownloadService.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QPointer>
#include <QRegularExpression>
#include <QSet>
#include <QUuid>
#include <QtConcurrent>
#include <algorithm>
#include <memory>

namespace acervo {

namespace {

QString detectSupportedImageExt(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    const QByteArray hdr = f.read(12);
    if (hdr.size() < 4) return {};
    const auto* b = reinterpret_cast<const unsigned char*>(hdr.constData());
    if (b[0] == 0xFF && b[1] == 0xD8 && b[2] == 0xFF) return QStringLiteral("jpg");
    if (b[0] == 0x89 && b[1] == 0x50 && b[2] == 0x4E && b[3] == 0x47) return QStringLiteral("png");
    if (hdr.size() >= 12 && b[0] == 'R' && b[1] == 'I' && b[2] == 'F' && b[3] == 'F' &&
        b[8] == 'W' && b[9] == 'E' && b[10] == 'B' && b[11] == 'P') {
        return QStringLiteral("webp");
    }
    return {};
}

const char* kRealCuganUrlLinux =
    "https://github.com/nihui/realcugan-ncnn-vulkan/releases/download/20220728/realcugan-ncnn-vulkan-20220728-ubuntu.zip";
const char* kUpscaylUrlLinux =
    "https://github.com/upscayl/upscayl-ncnn/releases/download/20251207-174704/upscayl-bin-20251207-174704-linux.zip";

void makeExecutableRecursive(const QString& dirPath) {
    QDirIterator it(dirPath, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString p = it.next();
        const QString name = QFileInfo(p).fileName();
        if (name == QLatin1String("realcugan-ncnn-vulkan") || name == QLatin1String("upscayl-bin")) {
            QFile f(p);
            f.setPermissions(f.permissions() | QFileDevice::ExeOwner);
        }
    }
}

void flattenModelWeights(const QString& rootDir) {
    QDir root(rootDir);
    QDirIterator it(rootDir, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString p = it.next();
        if (p.endsWith(QStringLiteral(".param")) || p.endsWith(QStringLiteral(".bin"))) {
            const QString dest = root.filePath(QFileInfo(p).fileName());
            if (QFileInfo(p).canonicalFilePath() != QFileInfo(dest).canonicalFilePath()) {
                QFile::remove(dest);
                QFile::copy(p, dest);
            }
        }
    }
}

} // namespace

NeuralUpscaleService::NeuralUpscaleService(SettingsManager* settings, NetworkClient* net, QObject* parent)
    : QObject(parent), m_settings(settings), m_net(net) {
    m_settleTimer.setSingleShot(true);
    m_settleTimer.setInterval(250);
    connect(&m_settleTimer, &QTimer::timeout, this, [this]() {
        const int ahead = m_settings ? qBound(0, m_settings->neuralUpscalePreload(), 8) : 3;
        const int minP = m_focusPage - 2;
        const int maxP = m_focusPage + ahead;

        m_queue.erase(std::remove_if(m_queue.begin(), m_queue.end(),
                                     [this, minP, maxP](const Job& j) {
                                         return j.generation != m_generation || j.pageIndex < minP || j.pageIndex > maxP;
                                     }),
                      m_queue.end());

        // Abort running background preload if focus page is waiting or running page fell outside window
        if (m_runningProcess) {
            const bool runningOutOfWindow = (m_runningGeneration != m_generation ||
                                             m_runningPageIndex < minP || m_runningPageIndex > maxP);
            bool focusWaiting = false;
            for (const auto& j : m_queue) {
                if (j.pageIndex == m_focusPage) { focusWaiting = true; break; }
            }
            if (runningOutOfWindow || (focusWaiting && m_runningPageIndex != m_focusPage)) {
                m_runningProcess->kill();
            }
        }
        pumpJobs();
    });

    m_breatherTimer.setSingleShot(true);
    m_breatherTimer.setInterval(150);
    connect(&m_breatherTimer, &QTimer::timeout, this, &NeuralUpscaleService::pumpJobs);

    m_gpus = {
        QVariantMap{{QStringLiteral("id"), 0}, {QStringLiteral("name"), QStringLiteral("GPU 0 (Vulkan padrão)")}},
        QVariantMap{{QStringLiteral("id"), -1}, {QStringLiteral("name"), QStringLiteral("CPU (fallback)")}},
    };
}

NeuralUpscaleService::~NeuralUpscaleService() {
    if (m_runningProcess) {
        QProcess* proc = m_runningProcess;
        m_runningProcess = nullptr;
        proc->disconnect(this);
        proc->kill();
        proc->waitForFinished(2000);
    }
    cancelAllJobs();
    clearDiskCache();
}

QList<NeuralModelSpec> NeuralUpscaleService::allModels() {
    return {
        {0, QStringLiteral("se"), QStringLiteral("Real-CUGAN SE (padrão)"), QStringLiteral("realcugan"), QStringLiteral("models-se"), 4, true, QStringLiteral("~46 MB")},
        {1, QStringLiteral("pro"), QStringLiteral("Real-CUGAN Pro"), QStringLiteral("realcugan"), QStringLiteral("models-pro"), 3, true, QStringLiteral("~46 MB")},
        {2, QStringLiteral("modernSpanimationV2"), QStringLiteral("ModernSpanimation V2 (SPAN 2×)"), QStringLiteral("upscayl"), QStringLiteral("2x_ModernSpanimationV2"), 2, false, QStringLiteral("~4 MB")},
        {3, QStringLiteral("animeJaNaiV3Compact"), QStringLiteral("AnimeJaNai V3 Sharp (2×)"), QStringLiteral("upscayl"), QStringLiteral("2x_AnimeJaNai_HD_V3_Sharp1_Compact_430k"), 2, false, QStringLiteral("~4 MB")},
        {4, QStringLiteral("hfa2kMultiJpgCompact"), QStringLiteral("HFA2k Multi-JPG (2×)"), QStringLiteral("upscayl"), QStringLiteral("2xHFA2k_compact_multijpg"), 2, false, QStringLiteral("~4 MB")},
        {5, QStringLiteral("animeVideoV3"), QStringLiteral("Real-ESRGAN AnimeVideo v3"), QStringLiteral("upscayl"), QStringLiteral("realesr-animevideov3"), 4, false, QStringLiteral("~6 MB")},
    };
}

int NeuralUpscaleService::computeEffectiveScale(int modelIndex, int settingScale, int srcW, int srcH) {
    if (srcW <= 0 || srcH <= 0) return 0;
    const auto models = allModels();
    const int maxScale = (modelIndex >= 0 && modelIndex < models.size()) ? models.at(modelIndex).maxScale : 2;

    int scale = settingScale;
    if (scale == 0) { // Auto
        if (srcW >= 2400) return 0; // Already high-res
        scale = (srcW < 900) ? 3 : 2;
    }
    scale = qMin(scale, maxScale);

    constexpr qint64 kMaxPixels = 36LL * 1024 * 1024;
    while (scale >= 2) {
        const qint64 outW = qint64(srcW) * scale;
        const qint64 outH = qint64(srcH) * scale;
        const qint64 maxDim = (scale == 2) ? 8192 : 6144;
        if (outW <= maxDim && outH <= maxDim && (outW * outH) <= kMaxPixels) {
            return scale;
        }
        --scale;
    }
    return 0;
}

QVariantList NeuralUpscaleService::modelsVariant() const {
    QVariantList out;
    for (const auto& m : allModels()) {
        out.append(QVariantMap{
            {QStringLiteral("index"), m.index},
            {QStringLiteral("id"), m.id},
            {QStringLiteral("label"), m.label},
            {QStringLiteral("engine"), m.engine},
            {QStringLiteral("maxScale"), m.maxScale},
            {QStringLiteral("supportsDenoise"), m.supportsDenoise},
            {QStringLiteral("sizeHint"), m.sizeHint},
            {QStringLiteral("installed"), isModelInstalled(m.index)},
        });
    }
    return out;
}

void NeuralUpscaleService::invalidatePathCaches() {
    m_cachedEnginePaths.clear();
    m_cachedModelDirs.clear();
}

QString NeuralUpscaleService::findEngineExecutable(const QString& engine) const {
    const auto cached = m_cachedEnginePaths.constFind(engine);
    if (cached != m_cachedEnginePaths.constEnd()) return cached.value();

    const QString binName = (engine == QLatin1String("realcugan"))
                                ? QStringLiteral("realcugan-ncnn-vulkan")
                                : QStringLiteral("upscayl-bin");
    const QString subDir = (engine == QLatin1String("realcugan"))
                               ? QStringLiteral("20220728")
                               : QStringLiteral("upscayl-20251207-174704");

    const QStringList roots = {
        AppPaths::instance().neuralModelsDir(),
        QDir(AppPaths::instance().dataDir()).filePath(QStringLiteral("neural_models")),
        QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("neural_models")),
    };

    QString found;
    for (const QString& root : roots) {
        const QString base = QDir(root).filePath(subDir);
        if (!QDir(base).exists()) continue;
        QDirIterator it(base, {binName}, QDir::Files, QDirIterator::Subdirectories);
        if (it.hasNext()) {
            found = it.next();
            break;
        }
    }
    m_cachedEnginePaths.insert(engine, found);
    return found;
}

QString NeuralUpscaleService::findModelDirectory(int modelIndex) const {
    const auto cached = m_cachedModelDirs.constFind(modelIndex);
    if (cached != m_cachedModelDirs.constEnd()) return cached.value();

    const auto models = allModels();
    if (modelIndex < 0 || modelIndex >= models.size()) return {};
    const auto& spec = models.at(modelIndex);

    QString found;
    if (spec.engine == QLatin1String("realcugan")) {
        const QString exe = findEngineExecutable(QStringLiteral("realcugan"));
        if (!exe.isEmpty()) {
            const QString dir = QDir(QFileInfo(exe).absolutePath()).filePath(spec.folderName);
            if (QDir(dir).exists() && !QDir(dir).entryList({QStringLiteral("*.param")}, QDir::Files).isEmpty()) {
                found = dir;
            }
        }
    } else {
        const QString dir = QDir(AppPaths::instance().neuralModelsDir())
                                .filePath(QStringLiteral("upscayl-models/") + spec.folderName);
        if (QDir(dir).exists() && !QDir(dir).entryList({QStringLiteral("*.param")}, QDir::Files).isEmpty()) {
            found = dir;
        }
    }
    m_cachedModelDirs.insert(modelIndex, found);
    return found;
}

bool NeuralUpscaleService::isModelInstalled(int modelIndex) const {
    const auto models = allModels();
    if (modelIndex < 0 || modelIndex >= models.size()) return false;
    return !findEngineExecutable(models.at(modelIndex).engine).isEmpty() &&
           !findModelDirectory(modelIndex).isEmpty();
}

void NeuralUpscaleService::downloadArchiveAndExtract(const QString& url, const QString& targetDir, bool flattenParamBin,
                                                     std::function<void(bool, QString)> cb) {
    QDir().mkpath(targetDir);
    const QString tmpArchive = QDir(AppPaths::instance().cacheDir())
                                   .filePath(QStringLiteral("dl_%1").arg(QUrl(url).fileName()));

    RequestOptions opts;
    opts.timeoutMs = 300000;
    m_net->downloadToFile(
        QUrl(url), tmpArchive, opts,
        [this](qint64 rec, qint64 tot) {
            if (tot > 0) {
                m_downloadProgress = static_cast<double>(rec) / static_cast<double>(tot);
                emit stateChanged();
            }
        },
        [this, tmpArchive, targetDir, flattenParamBin, cb = std::move(cb)](bool ok, int, const QString& err) mutable {
            if (!ok) {
                QFile::remove(tmpArchive);
                cb(false, err);
                return;
            }
            m_statusText = QStringLiteral("Extraindo arquivos do modelo...");
            emit stateChanged();
            (void)QtConcurrent::run([this, tmpArchive, targetDir, flattenParamBin, cb = std::move(cb)]() mutable {
                QString exErr;
                const bool exOk = DownloadService::extractArchiveWithLibarchive(tmpArchive, targetDir, &exErr);
                QFile::remove(tmpArchive);
                if (exOk) {
                    makeExecutableRecursive(targetDir);
                    if (flattenParamBin) flattenModelWeights(targetDir);
                }
                QMetaObject::invokeMethod(this, [cb = std::move(cb), exOk, exErr]() {
                    cb(exOk, exErr);
                }, Qt::QueuedConnection);
            });
        });
}

void NeuralUpscaleService::ensureEngineInstalled(const QString& engine, std::function<void(bool, QString)> cb) {
    if (!findEngineExecutable(engine).isEmpty()) {
        cb(true, {});
        return;
    }
    const QString url = (engine == QLatin1String("realcugan"))
                            ? QString::fromLatin1(kRealCuganUrlLinux)
                            : QString::fromLatin1(kUpscaylUrlLinux);
    const QString subDir = (engine == QLatin1String("realcugan"))
                               ? QStringLiteral("20220728/package")
                               : QStringLiteral("upscayl-20251207-174704/package");
    const QString targetDir = QDir(AppPaths::instance().neuralModelsDir()).filePath(subDir);
    m_statusText = QStringLiteral("Baixando runtime Vulkan (%1)...").arg(engine);
    emit stateChanged();
    downloadArchiveAndExtract(url, targetDir, false, std::move(cb));
}

void NeuralUpscaleService::downloadModel(int modelIndex) {
    const auto models = allModels();
    if (modelIndex < 0 || modelIndex >= models.size() || m_downloadingModelIndex >= 0) return;
    const auto spec = models.at(modelIndex);

    m_downloadingModelIndex = modelIndex;
    m_downloadProgress = 0.0;
    m_statusText = QStringLiteral("Preparando %1...").arg(spec.label);
    emit stateChanged();

    auto finish = [this, spec](bool ok, const QString& err) {
        invalidatePathCaches();
        m_downloadingModelIndex = -1;
        m_downloadProgress = 0.0;
        m_statusText.clear();
        emit stateChanged();
        if (ok) {
            emit toastMessage(QStringLiteral("Modelo instalado: %1").arg(spec.label));
            refreshGpus();
        } else {
            emit toastMessage(QStringLiteral("Erro ao instalar %1: %2").arg(spec.label, err));
        }
    };

    ensureEngineInstalled(spec.engine, [this, modelIndex, spec, finish](bool ok, QString err) mutable {
        if (!ok) { finish(false, err); return; }
        if (spec.engine == QLatin1String("realcugan")) {
            finish(true, {});
            return;
        }

        const QString weightDir = QDir(AppPaths::instance().neuralModelsDir())
                                      .filePath(QStringLiteral("upscayl-models/") + spec.folderName);
        QDir().mkpath(weightDir);
        m_statusText = QStringLiteral("Baixando pesos: %1...").arg(spec.label);
        emit stateChanged();

        if (modelIndex == 2) {
            downloadArchiveAndExtract(
                QStringLiteral("https://github.com/TNTwise/real-video-enhancer-models/releases/download/models/2x_ModernSpanimationV2.tar.gz"),
                weightDir, true, finish);
        } else if (modelIndex == 3) {
            downloadArchiveAndExtract(
                QStringLiteral("https://github.com/TNTwise/real-video-enhancer-models/releases/download/models/2x_AnimeJaNai_HD_V3_Sharp1_Compact_430k.tar.gz"),
                weightDir, true, finish);
        } else if (modelIndex == 4) {
            // Raw .param + .bin
            const QString paramUrl = QStringLiteral("https://github.com/Phhofm/models/releases/download/2xHFA2k_compact_multijpg/2xHFA2k_compact_multijpg_fp16.param");
            const QString binUrl = QStringLiteral("https://github.com/Phhofm/models/releases/download/2xHFA2k_compact_multijpg/2xHFA2k_compact_multijpg_fp16.bin");
            const QString paramPath = QDir(weightDir).filePath(QStringLiteral("2xHFA2k_compact_multijpg.param"));
            const QString binPath = QDir(weightDir).filePath(QStringLiteral("2xHFA2k_compact_multijpg.bin"));
            RequestOptions opts;
            opts.timeoutMs = 120000;
            m_net->downloadToFile(QUrl(paramUrl), paramPath, opts, nullptr,
                                  [this, binUrl, binPath, opts, finish](bool ok1, int, const QString& e1) mutable {
                                      if (!ok1) { finish(false, e1); return; }
                                      m_net->downloadToFile(QUrl(binUrl), binPath, opts,
                                                            [this](qint64 r, qint64 t) {
                                                                if (t > 0) { m_downloadProgress = double(r) / double(t); emit stateChanged(); }
                                                            },
                                                            [finish](bool ok2, int, const QString& e2) mutable {
                                                                finish(ok2, e2);
                                                            });
                                  });
        } else if (modelIndex == 5) {
            // realesr-animevideov3 x2, x3, x4
            const QString u2 = QStringLiteral("https://github.com/TNTwise/real-video-enhancer-models/releases/download/models/realesr-animevideov3-x2.tar.gz");
            const QString u3 = QStringLiteral("https://github.com/TNTwise/real-video-enhancer-models/releases/download/models/realesr-animevideov3-x3.tar.gz");
            const QString u4 = QStringLiteral("https://github.com/TNTwise/real-video-enhancer-models/releases/download/models/realesr-animevideov3-x4.tar.gz");
            downloadArchiveAndExtract(u2, weightDir, true, [this, u3, u4, weightDir, finish](bool ok2, QString e2) mutable {
                if (!ok2) { finish(false, e2); return; }
                downloadArchiveAndExtract(u3, weightDir, true, [this, u4, weightDir, finish](bool ok3, QString e3) mutable {
                    if (!ok3) { finish(false, e3); return; }
                    downloadArchiveAndExtract(u4, weightDir, true, finish);
                });
            });
        }
    });
}

void NeuralUpscaleService::deleteModel(int modelIndex) {
    const auto models = allModels();
    if (modelIndex < 0 || modelIndex >= models.size()) return;
    const auto& spec = models.at(modelIndex);
    if (spec.engine == QLatin1String("upscayl")) {
        const QString dir = QDir(AppPaths::instance().neuralModelsDir())
                                .filePath(QStringLiteral("upscayl-models/") + spec.folderName);
        QDir(dir).removeRecursively();
    } else {
        const QString dir = QDir(AppPaths::instance().neuralModelsDir()).filePath(QStringLiteral("20220728"));
        QDir(dir).removeRecursively();
    }
    invalidatePathCaches();
    emit stateChanged();
}

void NeuralUpscaleService::refreshGpus() {
    QString exe = findEngineExecutable(QStringLiteral("realcugan"));
    if (exe.isEmpty()) exe = findEngineExecutable(QStringLiteral("upscayl"));
    if (exe.isEmpty()) return;

    QPointer<NeuralUpscaleService> self(this);
    (void)QtConcurrent::run([self, exe]() {
        // Generate a unique tiny 32x32 PNG to probe Vulkan GPU listing via -v
        const QString uid = QUuid::createUuid().toString(QUuid::Id128).left(10);
        const QString probeIn = QDir(AppPaths::instance().neuralUpscaleCacheDir()).filePath(QStringLiteral("probe_in_%1.png").arg(uid));
        const QString probeOut = QDir(AppPaths::instance().neuralUpscaleCacheDir()).filePath(QStringLiteral("probe_out_%1.png").arg(uid));
        QImage tiny(32, 32, QImage::Format_RGB32);
        tiny.fill(Qt::black);
        tiny.save(probeIn, "PNG");

        QProcess p;
        p.setWorkingDirectory(QFileInfo(exe).absolutePath());
        p.start(exe, {QStringLiteral("-i"), probeIn, QStringLiteral("-o"), probeOut, QStringLiteral("-v")});
        p.waitForFinished(10000);
        const QString stderrText = QString::fromUtf8(p.readAllStandardError() + p.readAllStandardOutput());
        QFile::remove(probeIn);
        QFile::remove(probeOut);

        QVariantList found;
        QSet<int> seenIds;
        static const QRegularExpression gpuRe(QStringLiteral(R"(^\s*\[(\d+)\s+([^\]]+?)\])"), QRegularExpression::MultilineOption);
        auto it = gpuRe.globalMatch(stderrText);
        while (it.hasNext()) {
            const auto m = it.next();
            const int id = m.captured(1).toInt();
            if (seenIds.contains(id)) continue;
            seenIds.insert(id);
            found.append(QVariantMap{
                {QStringLiteral("id"), id},
                {QStringLiteral("name"), QStringLiteral("[%1] %2").arg(id).arg(m.captured(2).trimmed())},
            });
        }
        found.append(QVariantMap{{QStringLiteral("id"), -1}, {QStringLiteral("name"), QStringLiteral("CPU (fallback)")}});

        if (found.size() > 1 && self) {
            QMetaObject::invokeMethod(self, [self, found]() {
                if (!self) return;
                self->m_gpus = found;
                emit self->stateChanged();
            }, Qt::QueuedConnection);
        }
    });
}

void NeuralUpscaleService::clearDiskCache() {
    QDir dir(AppPaths::instance().neuralUpscaleCacheDir());
    if (dir.exists()) {
        for (const QFileInfo& fi : dir.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot)) {
            if (fi.isDir()) QDir(fi.absoluteFilePath()).removeRecursively();
            else QFile::remove(fi.absoluteFilePath());
        }
    }
}

QString NeuralUpscaleService::cacheKeyFor(const QString& sourceKey, int modelIdx, int denoise, int scale, int w, int h) const {
    const QString raw = QStringLiteral("%1|%2|%3|%4|%5x%6|v2")
                            .arg(sourceKey).arg(modelIdx).arg(denoise).arg(scale).arg(w).arg(h);
    return QString::fromLatin1(QCryptographicHash::hash(raw.toUtf8(), QCryptographicHash::Sha1).toHex());
}

QString NeuralUpscaleService::cachedUpscaledPath(const QString& sourceKey, int srcW, int srcH) const {
    if (!m_settings) return {};
    const int modelIdx = m_settings->neuralUpscaleModel();
    const int scale = computeEffectiveScale(modelIdx, m_settings->neuralUpscaleScale(), srcW, srcH);
    if (scale < 2) return {};
    int denoise = m_settings->neuralUpscaleDenoise();
    if (modelIdx == 1 && (denoise == 1 || denoise == 2)) denoise = 0;
    const QString key = cacheKeyFor(sourceKey, modelIdx, denoise, scale, srcW, srcH);
    const QString path = QDir(AppPaths::instance().neuralUpscaleCacheDir()).filePath(key + QStringLiteral(".png"));
    return QFile::exists(path) ? path : QString();
}

void NeuralUpscaleService::setSessionGeneration(int gen) {
    if (m_generation == gen) return;
    m_generation = gen;
    cancelAllJobs();
}

void NeuralUpscaleService::setFocusPage(int pageIndex) {
    m_focusPage = pageIndex;
    m_settleTimer.start();
}

void NeuralUpscaleService::cancelAllJobs() {
    m_settleTimer.stop();
    m_breatherTimer.stop();
    m_queue.clear();
    if (m_runningProcess) {
        m_runningProcess->kill();
    }
}

int NeuralUpscaleService::jobScore(int pageIndex) const {
    const int dist = pageIndex - m_focusPage;
    return dist >= 0 ? dist : (1000 - dist);
}

void NeuralUpscaleService::enqueuePage(int generation, int pageIndex, const QString& sourceKey,
                                       const QString& localInputPath, const QImage& fallbackImage,
                                       std::function<void(const QString&)> onReady) {
    if (generation != m_generation || !m_settings) return;
    const int modelIdx = m_settings->neuralUpscaleModel();
    if (!isModelInstalled(modelIdx)) return;

    auto finishEnqueue = [this, generation, pageIndex, sourceKey, localInputPath, fallbackImage, modelIdx, onReady = std::move(onReady)](int w, int h) mutable {
        if (generation != m_generation || !m_settings || w <= 0 || h <= 0) return;

        const QString cached = cachedUpscaledPath(sourceKey, w, h);
        if (!cached.isEmpty()) {
            if (onReady) onReady(cached);
            return;
        }

        const int scale = computeEffectiveScale(modelIdx, m_settings->neuralUpscaleScale(), w, h);
        if (scale < 2) return;

        for (const auto& j : m_queue) {
            if (j.generation == generation && j.pageIndex == pageIndex && j.sourceKey == sourceKey) return;
        }

        Job job;
        job.generation = generation;
        job.pageIndex = pageIndex;
        job.sourceKey = sourceKey;
        job.inputPath = localInputPath;
        job.fallbackImage = fallbackImage;
        job.width = w;
        job.height = h;
        job.onReady = std::move(onReady);
        m_queue.append(std::move(job));

        if (!m_runningProcess && !m_breatherTimer.isActive()) {
            pumpJobs();
        }
    };

    if (!localInputPath.isEmpty()) {
        QPointer<NeuralUpscaleService> self(this);
        (void)QtConcurrent::run([self, generation, localInputPath, finishEnqueue = std::move(finishEnqueue)]() mutable {
            if (!self || !QFile::exists(localInputPath)) return;
            QImageReader reader(localInputPath);
            reader.setDecideFormatFromContent(true);
            if (reader.imageCount() > 1) return; // Skip animated GIF/WebP
            const QSize sz = reader.size();
            if (!sz.isValid() || !self) return;
            QMetaObject::invokeMethod(self, [self, generation, sz, finishEnqueue = std::move(finishEnqueue)]() mutable {
                if (!self || self->m_generation != generation) return;
                finishEnqueue(sz.width(), sz.height());
            }, Qt::QueuedConnection);
        });
    } else if (!fallbackImage.isNull()) {
        finishEnqueue(fallbackImage.width(), fallbackImage.height());
    }
}

void NeuralUpscaleService::pumpJobs() {
    while (!m_runningProcess && !m_queue.isEmpty()) {
        std::stable_sort(m_queue.begin(), m_queue.end(), [this](const Job& a, const Job& b) {
            return jobScore(a.pageIndex) < jobScore(b.pageIndex);
        });

        Job job = m_queue.takeFirst();
        if (job.generation != m_generation) continue;
        startJob(job);
    }
}

void NeuralUpscaleService::startJob(const Job& job) {
    const int modelIdx = m_settings->neuralUpscaleModel();
    const auto models = allModels();
    if (modelIdx < 0 || modelIdx >= models.size()) return;
    const auto spec = models.at(modelIdx);

    const QString exe = findEngineExecutable(spec.engine);
    const QString modelDir = findModelDirectory(modelIdx);
    if (exe.isEmpty() || modelDir.isEmpty()) return;

    const int scale = computeEffectiveScale(modelIdx, m_settings->neuralUpscaleScale(), job.width, job.height);
    if (scale < 2) return;

    int denoise = m_settings->neuralUpscaleDenoise();
    if (modelIdx == 1 && (denoise == 1 || denoise == 2)) denoise = 0;

    const QString key = cacheKeyFor(job.sourceKey, modelIdx, denoise, scale, job.width, job.height);
    const QString outPath = QDir(AppPaths::instance().neuralUpscaleCacheDir()).filePath(key + QStringLiteral(".png"));
    if (QFile::exists(outPath)) {
        if (job.onReady) job.onReady(outPath);
        return;
    }

    QString inputFile = job.inputPath;
    QString tempInput;
    if (!inputFile.isEmpty() && QFile::exists(inputFile)) {
        // realcugan-ncnn-vulkan and upscayl-bin inspect the file extension (.jpg/.png/.webp)
        // to select the right decoder (especially libwebp). Our disk cache uses .img, so we
        // prepare a fast symlink (or decoded PNG fallback for exotic formats) with the real ext.
        const QString ext = detectSupportedImageExt(inputFile);
        const QString lower = inputFile.toLower();
        const bool extMatches = !ext.isEmpty() &&
                                (lower.endsWith(QLatin1Char('.') + ext) ||
                                 (ext == QLatin1String("jpg") && lower.endsWith(QStringLiteral(".jpeg"))));
        if (!extMatches) {
            if (!ext.isEmpty()) {
                tempInput = QDir(AppPaths::instance().neuralUpscaleCacheDir())
                                .filePath(QStringLiteral("in_%1.%2").arg(key, ext));
                QFile::remove(tempInput);
                if (!QFile::link(inputFile, tempInput) && !QFile::copy(inputFile, tempInput)) {
                    tempInput.clear();
                } else {
                    inputFile = tempInput;
                }
            }
            if (tempInput.isEmpty()) {
                // Exotic format (e.g. AVIF): decode via Qt and save lossless PNG
                QImageReader ir(inputFile);
                ir.setDecideFormatFromContent(true);
                ir.setAutoTransform(true);
                const QImage decoded = ir.read();
                tempInput = QDir(AppPaths::instance().neuralUpscaleCacheDir())
                                .filePath(QStringLiteral("in_%1.png").arg(key));
                if (decoded.isNull() || !decoded.save(tempInput, "PNG")) {
                    QFile::remove(tempInput);
                    return;
                }
                inputFile = tempInput;
            }
        }
    } else {
        tempInput = QDir(AppPaths::instance().neuralUpscaleCacheDir()).filePath(QStringLiteral("in_%1.png").arg(key));
        if (!job.fallbackImage.save(tempInput, "PNG")) {
            QFile::remove(tempInput);
            return;
        }
        inputFile = tempInput;
    }

    const QString tmpOut = outPath + QStringLiteral(".tmp.png");
    const int gpuId = m_settings->neuralUpscaleGpuId();

    QStringList args;
    if (spec.engine == QLatin1String("realcugan")) {
        args = {QStringLiteral("-i"), inputFile, QStringLiteral("-o"), tmpOut,
                QStringLiteral("-s"), QString::number(scale),
                QStringLiteral("-n"), QString::number(denoise),
                QStringLiteral("-m"), modelDir,
                QStringLiteral("-g"), QString::number(gpuId),
                QStringLiteral("-f"), QStringLiteral("png"),
                QStringLiteral("-t"), QStringLiteral("200"),
                QStringLiteral("-j"), QStringLiteral("1:1:1")};
    } else {
        QString ncnnName = spec.folderName;
        if (modelIdx == 5) ncnnName = QStringLiteral("realesr-animevideov3-x%1").arg(scale);
        args = {QStringLiteral("-i"), inputFile, QStringLiteral("-o"), tmpOut,
                QStringLiteral("-s"), QString::number(scale),
                QStringLiteral("-z"), QString::number(scale),
                QStringLiteral("-m"), modelDir,
                QStringLiteral("-n"), ncnnName,
                QStringLiteral("-g"), QString::number(gpuId),
                QStringLiteral("-f"), QStringLiteral("png"),
                QStringLiteral("-t"), QStringLiteral("200"),
                QStringLiteral("-j"), QStringLiteral("1:1:1")};
    }

    auto* proc = new QProcess(this);
    m_runningProcess = proc;
    m_runningPageIndex = job.pageIndex;
    m_runningGeneration = job.generation;
    proc->setWorkingDirectory(QFileInfo(exe).absolutePath());
    emit stateChanged();

    auto* killTimer = new QTimer(proc);
    killTimer->setSingleShot(true);
    killTimer->setInterval(60000);
    connect(killTimer, &QTimer::timeout, proc, &QProcess::kill);
    killTimer->start();

    auto finalized = std::make_shared<bool>(false);
    auto finishJob = [this, proc, job, tmpOut, outPath, tempInput, finalized](bool ok) {
        if (*finalized) return;
        *finalized = true;
        if (!tempInput.isEmpty()) QFile::remove(tempInput);
        if (ok && QFile::exists(tmpOut)) {
            QFile::remove(outPath);
            QFile::rename(tmpOut, outPath);
            if (++m_diskWritesSincePrune >= 8) {
                m_diskWritesSincePrune = 0;
                pruneDiskCache();
            }
            if (job.generation == m_generation && job.onReady) {
                job.onReady(outPath);
            }
        } else {
            QFile::remove(tmpOut);
        }

        if (m_runningProcess == proc) {
            m_runningProcess = nullptr;
            m_runningPageIndex = -1;
        }
        proc->deleteLater();
        emit stateChanged();

        if (!m_queue.isEmpty()) {
            bool hasFocusWaiting = false;
            for (const auto& qj : m_queue) {
                if (qj.pageIndex == m_focusPage) {
                    hasFocusWaiting = true;
                    break;
                }
            }
            if (hasFocusWaiting) pumpJobs();
            else m_breatherTimer.start();
        }
    };

    connect(proc, &QProcess::errorOccurred, this, [finishJob, exe](QProcess::ProcessError err) {
        if (err == QProcess::FailedToStart) {
            ACERVO_LOG_WARN("upscale", QStringLiteral("Failed to start upscale executable: %1").arg(exe));
            finishJob(false);
        }
    });

    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [finishJob](int exitCode, QProcess::ExitStatus exitStatus) {
                finishJob(exitStatus == QProcess::NormalExit && exitCode == 0);
            });

    proc->start(exe, args);
}

void NeuralUpscaleService::pruneDiskCache() {
    if (m_pruning.exchange(true)) return;
    const QString cacheDir = AppPaths::instance().neuralUpscaleCacheDir();
    QPointer<NeuralUpscaleService> self(this);
    (void)QtConcurrent::run([self, cacheDir]() {
        QDir dir(cacheDir);
        if (dir.exists()) {
            QFileInfoList files = dir.entryInfoList({QStringLiteral("*.png")}, QDir::Files, QDir::Time | QDir::Reversed);
            qint64 total = 0;
            for (const auto& fi : files) total += fi.size();
            constexpr qint64 kCap = 4LL * 1024 * 1024 * 1024;
            int i = 0;
            while (total > kCap && i < files.size()) {
                total -= files[i].size();
                QFile::remove(files[i].absoluteFilePath());
                ++i;
            }
        }
        if (self) self->m_pruning.store(false);
    });
}

} // namespace acervo
