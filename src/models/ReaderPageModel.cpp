#include "ReaderPageModel.h"

namespace acervo {

ReaderPageModel::ReaderPageModel(QObject* parent) : QAbstractListModel(parent) {}

int ReaderPageModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : static_cast<int>(m_slots.size());
}

QHash<int, QByteArray> ReaderPageModel::roleNames() const {
    return {
        {PageIndexRole, "pageIndex"},
        {SecondPageIndexRole, "secondPageIndex"},
        {SplitHalfRole, "splitHalf"},
        {ImageUrlRole, "imageUrl"},
        {SecondImageUrlRole, "secondImageUrl"},
        {ThumbUrlRole, "thumbUrl"},
        {StatusRole, "status"},
        {ErrorMessageRole, "errorMessage"},
        {WidthRole, "imgWidth"},
        {HeightRole, "imgHeight"},
        {IsSpreadRole, "isSpread"},
        {IsUpscaledRole, "isUpscaled"},
    };
}

QVariant ReaderPageModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= m_slots.size()) return {};
    const auto& s = m_slots.at(index.row());
    switch (role) {
    case PageIndexRole: return s.pageIndex;
    case SecondPageIndexRole: return s.secondPageIndex;
    case SplitHalfRole: return s.splitHalf;
    case ImageUrlRole: return s.imageUrl;
    case SecondImageUrlRole: return s.secondImageUrl;
    case ThumbUrlRole: return s.thumbUrl;
    case StatusRole: return s.status;
    case ErrorMessageRole: return s.errorMessage;
    case WidthRole: return s.width;
    case HeightRole: return s.height;
    case IsSpreadRole: return s.isSpread;
    case IsUpscaledRole: return s.isUpscaled;
    default: return {};
    }
}

void ReaderPageModel::setSlots(const QList<ReaderPageSlot>& slotItems) {
    beginResetModel();
    m_slots = slotItems;
    endResetModel();
    emit countChanged();
}

void ReaderPageModel::updatePageState(int pageIndex, const QString& imageUrl, const QString& status,
                                      const QString& errorMsg, int w, int h, bool upscaled) {
    for (int i = 0; i < m_slots.size(); ++i) {
        bool changed = false;
        if (m_slots[i].pageIndex == pageIndex) {
            if (!imageUrl.isEmpty()) {
                m_slots[i].imageUrl = m_slots[i].splitHalf.isEmpty()
                                          ? imageUrl
                                          : (imageUrl + QStringLiteral("&split=") + m_slots[i].splitHalf);
            }
            m_slots[i].status = status;
            m_slots[i].errorMessage = errorMsg;
            if (w > 0 && h > 0) {
                m_slots[i].width = m_slots[i].splitHalf.isEmpty() ? w : qMax(1, w / 2);
                m_slots[i].height = h;
                m_slots[i].isSpread = (w > h);
            }
            m_slots[i].isUpscaled = upscaled;
            changed = true;
        }
        if (m_slots[i].secondPageIndex == pageIndex) {
            if (!imageUrl.isEmpty()) m_slots[i].secondImageUrl = imageUrl;
            if (status == QLatin1String("error") && m_slots[i].status != QLatin1String("error")) {
                m_slots[i].errorMessage = errorMsg;
            } else if (m_slots[i].status == QLatin1String("idle")) {
                m_slots[i].status = status;
            }
            if (upscaled) m_slots[i].isUpscaled = true;
            changed = true;
        }
        if (changed) {
            const QModelIndex idx = index(i);
            emit dataChanged(idx, idx);
        }
    }
}

bool ReaderPageModel::splitPageSlot(int pageIndex, const QString& firstHalf, const QString& secondHalf,
                                    int fullWidth, int fullHeight) {
    for (int i = 0; i < m_slots.size(); ++i) {
        if (m_slots[i].pageIndex == pageIndex && m_slots[i].splitHalf.isEmpty() && m_slots[i].secondPageIndex < 0) {
            ReaderPageSlot base = m_slots[i];
            const QString baseUrl = base.imageUrl;
            const int halfW = qMax(1, fullWidth / 2);

            m_slots[i].splitHalf = firstHalf;
            m_slots[i].imageUrl = baseUrl.isEmpty() ? QString() : (baseUrl + QStringLiteral("&split=") + firstHalf);
            m_slots[i].width = halfW;
            m_slots[i].height = fullHeight;
            m_slots[i].isSpread = true;
            const QModelIndex idx = index(i);
            emit dataChanged(idx, idx);

            ReaderPageSlot second = base;
            second.splitHalf = secondHalf;
            second.imageUrl = baseUrl.isEmpty() ? QString() : (baseUrl + QStringLiteral("&split=") + secondHalf);
            second.width = halfW;
            second.height = fullHeight;
            second.isSpread = true;
            beginInsertRows(QModelIndex(), i + 1, i + 1);
            m_slots.insert(i + 1, std::move(second));
            endInsertRows();
            emit countChanged();
            return true;
        }
    }
    return false;
}

int ReaderPageModel::slotIndexForPage(int pageIndex) const {
    for (int i = 0; i < m_slots.size(); ++i) {
        if (m_slots[i].pageIndex == pageIndex || m_slots[i].secondPageIndex == pageIndex) {
            return i;
        }
    }
    return 0;
}

} // namespace acervo
