#pragma once

#include "../core/DatabaseManager.h"
#include "../models/GalleryTypes.h"
#include <QHash>
#include <QList>
#include <QObject>
#include <QRegularExpression>
#include <QSet>
#include <QVariantList>

namespace acervo {

class SettingsManager;
class NetworkClient;

class BlockRuleService : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList rules READ rulesVariant NOTIFY changed)
public:
    explicit BlockRuleService(DatabaseManager* db, SettingsManager* settings, NetworkClient* net, QObject* parent = nullptr);

    void load();
    void refreshBuiltInBlockedUsers();

    bool isGalleryBlocked(const Gallery& g) const;
    bool isCommentBlocked(const GalleryComment& c) const;
    QList<Gallery> filterGalleries(const QList<Gallery>& input) const;
    QList<GalleryComment> filterComments(const QList<GalleryComment>& input) const;

    QVariantList rulesVariant() const;
    Q_INVOKABLE void addSimpleRule(int target, int attribute, int pattern, const QString& expression);
    Q_INVOKABLE void removeRuleGroup(const QString& groupId);
    Q_INVOKABLE void clearAllRules();

signals:
    void changed();

private:
    struct CompiledRule {
        BlockRuleRow row;
        QRegularExpression regex;
    };

    static bool matchValue(const QString& candidate, int pattern, const QString& expression, const QRegularExpression& compiledRegex);
    static bool matchGalleryRule(const Gallery& g, const CompiledRule& r);
    static bool matchCommentRule(const GalleryComment& c, const CompiledRule& r);
    void loadBuiltInFromJson(const QByteArray& json);

    DatabaseManager* m_db = nullptr;
    SettingsManager* m_settings = nullptr;
    NetworkClient* m_net = nullptr;

    QList<BlockRuleRow> m_rules;
    QHash<QString, QList<CompiledRule>> m_galleryGroups;
    QHash<QString, QList<CompiledRule>> m_commentGroups;
    QSet<QString> m_builtInUserIds;
    QSet<QString> m_builtInUserNames;
};

} // namespace acervo
