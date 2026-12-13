#include "GalleryListModel.h"

namespace acervo {

GalleryListModel::GalleryListModel(QObject* parent) : QAbstractListModel(parent) {}

int GalleryListModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : static_cast<int>(m_items.size());
}

QHash<int, QByteArray> GalleryListModel::roleNames() const {
    return {
        {GidRole, "gid"},
        {ExternalIdRole, "externalId"},
        {TokenRole, "token"},
        {SourceRole, "source"},
        {TitleRole, "title"},
        {AltTitleRole, "altTitle"},
        {CategoryRole, "category"},
        {CoverUrlRole, "coverUrl"},
        {CoverWidthRole, "coverWidth"},
        {CoverHeightRole, "coverHeight"},
        {PageCountRole, "pageCount"},
        {RatingRole, "rating"},
        {HasRatedRole, "hasRated"},
        {IsFavoriteRole, "isFavorite"},
        {FavoriteTagIndexRole, "favoriteTagIndex"},
        {LanguageRole, "language"},
        {UploaderRole, "uploader"},
        {PublishTimeRole, "publishTime"},
        {IsExpungedRole, "isExpunged"},
        {GalleryUrlRole, "galleryUrl"},
        {NHentaiFavoritesRole, "nhentaiFavorites"},
        {TagsRole, "tags"},
        {ReadProgressRole, "readProgress"},
        {IsDownloadedRole, "isDownloaded"},
        {IsAlreadyReadRole, "isAlreadyRead"},
        {IsWatchedSeenRole, "isWatchedSeen"},
        {IsFilteredRole, "isFiltered"},
        {RawMapRole, "rawMap"},
    };
}

QVariant GalleryListModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= m_items.size()) return {};
    const Gallery& g = m_items.at(index.row());
    switch (role) {
    case GidRole: return g.gid;
    case ExternalIdRole: return externalIdFromGid(g.gid);
    case TokenRole: return g.token;
    case SourceRole: return sourceName(g.source);
    case TitleRole: return g.title;
    case AltTitleRole: return g.altTitle;
    case CategoryRole: return g.category;
    case CoverUrlRole: return g.coverUrl;
    case CoverWidthRole: return g.coverWidth;
    case CoverHeightRole: return g.coverHeight;
    case PageCountRole: return g.pageCount;
    case RatingRole: return g.rating;
    case HasRatedRole: return g.hasRated;
    case IsFavoriteRole: return g.isFavorite;
    case FavoriteTagIndexRole: return g.favoriteTagIndex;
    case LanguageRole: return g.language;
    case UploaderRole: return g.uploader;
    case PublishTimeRole: return g.publishTime;
    case IsExpungedRole: return g.isExpunged;
    case GalleryUrlRole: return g.galleryUrl;
    case NHentaiFavoritesRole: return g.nhentaiFavorites;
    case TagsRole: {
        QVariantList out;
        out.reserve(g.tags.size());
        for (const auto& t : g.tags) out.append(t.toVariantMap());
        return out;
    }
    case ReadProgressRole: return g.readProgress;
    case IsDownloadedRole: return g.isDownloaded;
    case IsAlreadyReadRole: return g.isAlreadyRead;
    case IsWatchedSeenRole: return g.isWatchedSeen;
    case IsFilteredRole: return g.isFiltered;
    case RawMapRole: return g.toVariantMap();
    default: return {};
    }
}

void GalleryListModel::setItems(const QList<Gallery>& items) {
    beginResetModel();
    m_items = items;
    endResetModel();
    emit countChanged();
}

void GalleryListModel::appendItems(const QList<Gallery>& items) {
    if (items.isEmpty()) return;
    QSet<qint64> existing;
    existing.reserve(m_items.size());
    for (const auto& g : m_items) existing.insert(g.gid);

    QList<Gallery> unique;
    for (const auto& g : items) {
        if (!existing.contains(g.gid)) {
            existing.insert(g.gid);
            unique.append(g);
        }
    }
    if (unique.isEmpty()) return;

    const int start = static_cast<int>(m_items.size());
    beginInsertRows(QModelIndex(), start, start + static_cast<int>(unique.size()) - 1);
    m_items.append(unique);
    endInsertRows();
    emit countChanged();
}

void GalleryListModel::prependItems(const QList<Gallery>& items) {
    if (items.isEmpty()) return;
    beginInsertRows(QModelIndex(), 0, static_cast<int>(items.size()) - 1);
    for (int i = static_cast<int>(items.size()) - 1; i >= 0; --i) {
        m_items.prepend(items.at(i));
    }
    endInsertRows();
    emit countChanged();
}

void GalleryListModel::clear() {
    if (m_items.isEmpty()) return;
    beginResetModel();
    m_items.clear();
    endResetModel();
    emit countChanged();
}

bool GalleryListModel::removeByGid(qint64 gid) {
    for (int i = 0; i < m_items.size(); ++i) {
        if (m_items[i].gid == gid) {
            beginRemoveRows(QModelIndex(), i, i);
            m_items.removeAt(i);
            endRemoveRows();
            emit countChanged();
            return true;
        }
    }
    return false;
}

void GalleryListModel::updateReadProgress(qint64 gid, int progress) {
    for (int i = 0; i < m_items.size(); ++i) {
        if (m_items[i].gid == gid && m_items[i].readProgress != progress) {
            m_items[i].readProgress = progress;
            const QModelIndex idx = index(i);
            emit dataChanged(idx, idx, {ReadProgressRole});
        }
    }
}

void GalleryListModel::updateAlreadyRead(qint64 gid, bool read) {
    for (int i = 0; i < m_items.size(); ++i) {
        if (m_items[i].gid == gid && m_items[i].isAlreadyRead != read) {
            m_items[i].isAlreadyRead = read;
            const QModelIndex idx = index(i);
            emit dataChanged(idx, idx, {IsAlreadyReadRole});
        }
    }
}

void GalleryListModel::updateFavorite(qint64 gid, bool fav, int favIndex) {
    for (int i = 0; i < m_items.size(); ++i) {
        if (m_items[i].gid == gid) {
            m_items[i].isFavorite = fav;
            m_items[i].favoriteTagIndex = favIndex;
            const QModelIndex idx = index(i);
            emit dataChanged(idx, idx, {IsFavoriteRole, FavoriteTagIndexRole});
        }
    }
}

void GalleryListModel::updateWatchedSeen(qint64 gid, bool seen) {
    for (int i = 0; i < m_items.size(); ++i) {
        if (m_items[i].gid == gid && m_items[i].isWatchedSeen != seen) {
            m_items[i].isWatchedSeen = seen;
            const QModelIndex idx = index(i);
            emit dataChanged(idx, idx, {IsWatchedSeenRole});
        }
    }
}

void GalleryListModel::updateDownloaded(qint64 gid, bool downloaded) {
    for (int i = 0; i < m_items.size(); ++i) {
        if (m_items[i].gid == gid && m_items[i].isDownloaded != downloaded) {
            m_items[i].isDownloaded = downloaded;
            const QModelIndex idx = index(i);
            emit dataChanged(idx, idx, {IsDownloadedRole});
        }
    }
}

std::optional<Gallery> GalleryListModel::findByGid(qint64 gid) const {
    for (const auto& g : m_items) {
        if (g.gid == gid) return g;
    }
    return std::nullopt;
}

} // namespace acervo
