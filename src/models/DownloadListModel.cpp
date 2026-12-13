#include "DownloadListModel.h"

namespace acervo {

DownloadListModel::DownloadListModel(QObject* parent) : QAbstractListModel(parent) {}

int DownloadListModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : static_cast<int>(m_items.size());
}

QHash<int, QByteArray> DownloadListModel::roleNames() const {
    return {
        {GidRole, "gid"},
        {KindRole, "kind"},
        {TitleRole, "title"},
        {CategoryRole, "category"},
        {GroupNameRole, "groupName"},
        {CoverPathRole, "coverPath"},
        {GalleryUrlRole, "galleryUrl"},
        {LocalDirRole, "localDir"},
        {PageCountRole, "pageCount"},
        {DownloadedCountRole, "downloadedCount"},
        {StatusCodeRole, "statusCode"},
        {StatusLabelRole, "statusLabel"},
        {SpeedTextRole, "speedText"},
        {SizeBytesRole, "sizeBytes"},
        {PriorityRole, "priority"},
        {ReadProgressRole, "readProgress"},
        {PublishTimeRole, "publishTime"},
        {TagsRole, "tags"},
        {SelectedRole, "selected"},
    };
}

QVariant DownloadListModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= m_items.size()) return {};
    const auto& it = m_items.at(index.row());
    switch (role) {
    case GidRole: return it.gid;
    case KindRole: return it.kind;
    case TitleRole: return it.title;
    case CategoryRole: return it.category;
    case GroupNameRole: return it.groupName;
    case CoverPathRole: return it.coverPath;
    case GalleryUrlRole: return it.galleryUrl;
    case LocalDirRole: return it.localDir;
    case PageCountRole: return it.pageCount;
    case DownloadedCountRole: return it.downloadedCount;
    case StatusCodeRole: return it.statusCode;
    case StatusLabelRole: return it.statusLabel;
    case SpeedTextRole: return it.speedText;
    case SizeBytesRole: return it.sizeBytes;
    case PriorityRole: return it.priority;
    case ReadProgressRole: return it.readProgress;
    case PublishTimeRole: return it.publishTime;
    case TagsRole: return it.tags;
    case SelectedRole: return it.selected;
    default: return {};
    }
}

void DownloadListModel::setItems(const QList<DownloadDisplayItem>& items) {
    beginResetModel();
    m_items = items;
    endResetModel();
    emit countChanged();
}

void DownloadListModel::updateItem(const DownloadDisplayItem& item) {
    for (int i = 0; i < m_items.size(); ++i) {
        if (m_items[i].gid == item.gid && m_items[i].kind == item.kind) {
            bool wasSel = m_items[i].selected;
            m_items[i] = item;
            m_items[i].selected = wasSel;
            const QModelIndex idx = index(i);
            emit dataChanged(idx, idx);
            return;
        }
    }
    const int row = static_cast<int>(m_items.size());
    beginInsertRows(QModelIndex(), row, row);
    m_items.append(item);
    endInsertRows();
    emit countChanged();
}

void DownloadListModel::setSelected(qint64 gid, bool sel) {
    for (int i = 0; i < m_items.size(); ++i) {
        if (m_items[i].gid == gid) {
            m_items[i].selected = sel;
            const QModelIndex idx = index(i);
            emit dataChanged(idx, idx, {SelectedRole});
            return;
        }
    }
}

void DownloadListModel::clearSelection() {
    for (int i = 0; i < m_items.size(); ++i) {
        if (m_items[i].selected) {
            m_items[i].selected = false;
            const QModelIndex idx = index(i);
            emit dataChanged(idx, idx, {SelectedRole});
        }
    }
}

void DownloadListModel::selectAll() {
    for (int i = 0; i < m_items.size(); ++i) {
        if (!m_items[i].selected) {
            m_items[i].selected = true;
            const QModelIndex idx = index(i);
            emit dataChanged(idx, idx, {SelectedRole});
        }
    }
}

QList<qint64> DownloadListModel::selectedGids() const {
    QList<qint64> out;
    for (const auto& it : m_items) {
        if (it.selected) out.append(it.gid);
    }
    return out;
}

} // namespace acervo
