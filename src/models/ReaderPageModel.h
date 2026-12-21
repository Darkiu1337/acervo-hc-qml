#pragma once

#include <QAbstractListModel>
#include <QList>
#include <QString>

namespace acervo {

struct ReaderPageSlot {
    int pageIndex = 0;      // 0-based original page index
    int secondPageIndex = -1; // For double-column mode (-1 if single or spread)
    QString splitHalf;      // "", "left", "right"
    QString imageUrl;       // image://acervo/page/...
    QString secondImageUrl; // for double column
    QString thumbUrl;
    QString status;         // "idle", "loading", "ready", "error"
    QString errorMessage;
    int width = 0;
    int height = 0;
    bool isSpread = false;
    bool isUpscaled = false;
};

class ReaderPageModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
public:
    enum Roles {
        PageIndexRole = Qt::UserRole + 1,
        SecondPageIndexRole,
        SplitHalfRole,
        ImageUrlRole,
        SecondImageUrlRole,
        ThumbUrlRole,
        StatusRole,
        ErrorMessageRole,
        WidthRole,
        HeightRole,
        IsSpreadRole,
        IsUpscaledRole,
    };

    explicit ReaderPageModel(QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return static_cast<int>(m_slots.size()); }
    const QList<ReaderPageSlot>& slotsList() const { return m_slots; }

    void setSlots(const QList<ReaderPageSlot>& slotItems);
    void updatePageState(int pageIndex, const QString& imageUrl, const QString& status,
                         const QString& errorMsg, int w, int h, bool upscaled);
    bool splitPageSlot(int pageIndex, const QString& firstHalf, const QString& secondHalf,
                       int fullWidth, int fullHeight);
    int slotIndexForPage(int pageIndex) const;

signals:
    void countChanged();

private:
    QList<ReaderPageSlot> m_slots;
};

} // namespace acervo
