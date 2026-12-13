#pragma once

#include <QAbstractListModel>
#include <QList>
#include <QString>

namespace acervo {

struct DownloadDisplayItem {
    qint64 gid = 0;
    QString kind; // "gallery", "archive", "local"
    QString title;
    QString category;
    QString groupName;
    QString coverPath;
    QString galleryUrl;
    QString localDir;
    int pageCount = 0;
    int downloadedCount = 0;
    int statusCode = 0; // gallery: 0=paused,1=downloading,2=completed; archive: 10..90
    QString statusLabel;
    QString speedText;
    qint64 sizeBytes = 0;
    int priority = 4;
    int readProgress = 0;
    QString publishTime;
    QString tags;
    bool selected = false;
};

class DownloadListModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
public:
    enum Roles {
        GidRole = Qt::UserRole + 1,
        KindRole,
        TitleRole,
        CategoryRole,
        GroupNameRole,
        CoverPathRole,
        GalleryUrlRole,
        LocalDirRole,
        PageCountRole,
        DownloadedCountRole,
        StatusCodeRole,
        StatusLabelRole,
        SpeedTextRole,
        SizeBytesRole,
        PriorityRole,
        ReadProgressRole,
        PublishTimeRole,
        TagsRole,
        SelectedRole,
    };

    explicit DownloadListModel(QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return static_cast<int>(m_items.size()); }
    const QList<DownloadDisplayItem>& items() const { return m_items; }

    void setItems(const QList<DownloadDisplayItem>& items);
    void updateItem(const DownloadDisplayItem& item);
    void setSelected(qint64 gid, bool sel);
    void clearSelection();
    void selectAll();
    QList<qint64> selectedGids() const;

signals:
    void countChanged();

private:
    QList<DownloadDisplayItem> m_items;
};

} // namespace acervo
