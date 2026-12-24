#pragma once

#include "GalleryTypes.h"
#include <QAbstractListModel>
#include <QHash>

namespace acervo {

class GalleryListModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
public:
    enum Roles {
        GidRole = Qt::UserRole + 1,
        ExternalIdRole,
        TokenRole,
        SourceRole,
        TitleRole,
        AltTitleRole,
        CategoryRole,
        CoverUrlRole,
        CoverWidthRole,
        CoverHeightRole,
        PageCountRole,
        RatingRole,
        HasRatedRole,
        IsFavoriteRole,
        FavoriteTagIndexRole,
        LanguageRole,
        UploaderRole,
        PublishTimeRole,
        IsExpungedRole,
        GalleryUrlRole,
        NHentaiFavoritesRole,
        TagsRole,
        ReadProgressRole,
        IsDownloadedRole,
        IsAlreadyReadRole,
        IsWatchedSeenRole,
        IsFilteredRole,
        RawMapRole,
    };

    explicit GalleryListModel(QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return static_cast<int>(m_items.size()); }
    const QList<Gallery>& items() const { return m_items; }

    void setItems(const QList<Gallery>& items);
    void appendItems(const QList<Gallery>& items);
    void prependItems(const QList<Gallery>& items);
    void clear();
    bool removeByGid(qint64 gid);
    void updateReadProgress(qint64 gid, int progress);
    void updateAlreadyRead(qint64 gid, bool read);
    void updateFavorite(qint64 gid, bool fav, int favIndex = -1);
    void updateWatchedSeen(qint64 gid, bool seen);
    void updateDownloaded(qint64 gid, bool downloaded);
    std::optional<Gallery> findByGid(qint64 gid) const;

signals:
    void countChanged();

private:
    void rebuildIndex();

    QList<Gallery> m_items;
    QHash<qint64, int> m_gidToRow;
};

} // namespace acervo
