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

void GalleryListModel::rebuildIndex() {
    m_gidToRow.clear();
    m_gidToRow.reserve(m_items.size());
    for (int i = 0; i < m_items.size(); ++i) {
        m_gidToRow.insert(m_items.at(i).gid, i);
    }
}

void GalleryListModel::setItems(const QList<Gallery>& items) {
    beginResetModel();
    m_items = items;
    rebuildIndex();
    endResetModel();
    emit countChanged();
}

void GalleryListModel::appendItems(const QList<Gallery>& items) {
    if (items.isEmpty()) return;

    QList<Gallery> unique;
    unique.reserve(items.size());
    QSet<qint64> batchSeen;
    batchSeen.reserve(items.size());
    for (const auto& g : items) {
        if (!m_gidToRow.contains(g.gid) && !batchSeen.contains(g.gid)) {
            batchSeen.insert(g.gid);
            unique.append(g);
        }
    }
    if (unique.isEmpty()) return;

    const int start = static_cast<int>(m_items.size());
    beginInsertRows(QModelIndex(), start, start + static_cast<int>(unique.size()) - 1);
    m_items.append(unique);
    for (int k = 0; k < unique.size(); ++k) {
        m_gidToRow.insert(unique.at(k).gid, start + k);
    }
    endInsertRows();
    emit countChanged();
}

void GalleryListModel::prependItems(const QList<Gallery>& items) {
    if (items.isEmpty()) return;
    beginInsertRows(QModelIndex(), 0, static_cast<int>(items.size()) - 1);
    for (int i = static_cast<int>(items.size()) - 1; i >= 0; --i) {
        m_items.prepend(items.at(i));
    }
    rebuildIndex();
    endInsertRows();
    emit countChanged();
}

void GalleryListModel::clear() {
    if (m_items.isEmpty()) return;
    beginResetModel();
    m_items.clear();
    m_gidToRow.clear();
    endResetModel();
    emit countChanged();
}

bool GalleryListModel::removeByGid(qint64 gid) {
    const auto it = m_gidToRow.constFind(gid);
    if (it == m_gidToRow.constEnd()) return false;
    const int row = it.value();
    if (row < 0 || row >= m_items.size()) return false;
    beginRemoveRows(QModelIndex(), row, row);
    m_items.removeAt(row);
    m_gidToRow.remove(gid);
    for (int j = row; j < m_items.size(); ++j) {
        m_gidToRow.insert(m_items.at(j).gid, j);
    }
    endRemoveRows();
    emit countChanged();
    return true;
}

void GalleryListModel::updateReadProgress(qint64 gid, int progress) {
    const auto it = m_gidToRow.constFind(gid);
    if (it == m_gidToRow.constEnd()) return;
    const int i = it.value();
    if (m_items[i].readProgress != progress) {
        m_items[i].readProgress = progress;
        const QModelIndex idx = index(i);
        emit dataChanged(idx, idx, {ReadProgressRole});
    }
}

void GalleryListModel::updateAlreadyRead(qint64 gid, bool read) {
    const auto it = m_gidToRow.constFind(gid);
    if (it == m_gidToRow.constEnd()) return;
    const int i = it.value();
    if (m_items[i].isAlreadyRead != read) {
        m_items[i].isAlreadyRead = read;
        const QModelIndex idx = index(i);
        emit dataChanged(idx, idx, {IsAlreadyReadRole});
    }
}

void GalleryListModel::updateFavorite(qint64 gid, bool fav, int favIndex) {
    const auto it = m_gidToRow.constFind(gid);
    if (it == m_gidToRow.constEnd()) return;
    const int i = it.value();
    m_items[i].isFavorite = fav;
    m_items[i].favoriteTagIndex = favIndex;
    const QModelIndex idx = index(i);
    emit dataChanged(idx, idx, {IsFavoriteRole, FavoriteTagIndexRole});
}

void GalleryListModel::updateWatchedSeen(qint64 gid, bool seen) {
    const auto it = m_gidToRow.constFind(gid);
    if (it == m_gidToRow.constEnd()) return;
    const int i = it.value();
    if (m_items[i].isWatchedSeen != seen) {
        m_items[i].isWatchedSeen = seen;
        const QModelIndex idx = index(i);
        emit dataChanged(idx, idx, {IsWatchedSeenRole});
    }
}

void GalleryListModel::updateDownloaded(qint64 gid, bool downloaded) {
    const auto it = m_gidToRow.constFind(gid);
    if (it == m_gidToRow.constEnd()) return;
    const int i = it.value();
    if (m_items[i].isDownloaded != downloaded) {
        m_items[i].isDownloaded = downloaded;
        const QModelIndex idx = index(i);
        emit dataChanged(idx, idx, {IsDownloadedRole});
    }
}

std::optional<Gallery> GalleryListModel::findByGid(qint64 gid) const {
    const auto it = m_gidToRow.constFind(gid);
    if (it == m_gidToRow.constEnd()) return std::nullopt;
    const int i = it.value();
    if (i < 0 || i >= m_items.size()) return std::nullopt;
    return m_items.at(i);
}

} // namespace acervo
