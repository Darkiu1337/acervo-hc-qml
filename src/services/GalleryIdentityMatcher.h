#pragma once

#include "../models/GalleryTypes.h"
#include <QImage>
#include <QList>
#include <QSet>
#include <QString>
#include <cstdint>
#include <optional>

namespace acervo {

struct CoverPerceptualHash {
    uint32_t hHi = 0;
    uint32_t hLo = 0;
    uint32_t vHi = 0;
    uint32_t vLo = 0;

    bool isValid() const { return (hHi | hLo | vHi | vLo) != 0; }
    bool isInformative() const;
    int hammingDistance(const CoverPerceptualHash& other) const;
    QString toHex() const;
    static std::optional<CoverPerceptualHash> fromHex(const QString& hex);
    static std::optional<CoverPerceptualHash> computeFromImage(const QImage& img);
};

struct TitleVariant {
    QString comparable;
    QString baseWithoutNumbers;
    QList<int> numericSignature;
    QSet<QString> tokens;
    int wordCount = 0;
    int charLength = 0;

    bool isDistinctive() const { return wordCount >= 3 || charLength >= 15; }
    bool isVeryDistinctive() const { return wordCount >= 4 && charLength >= 22; }
};

struct GalleryIdentity {
    qint64 gid = 0;
    GallerySource source = GallerySource::EH;
    int pageCount = 0;
    QList<TitleVariant> variants;
    QSet<QString> creators;
    std::optional<CoverPerceptualHash> coverHash;

    static GalleryIdentity extract(const Gallery& g);
};

struct IdentityMatchResult {
    bool matched = false;
    QString reason;
};

class GalleryIdentityMatcher {
public:
    static IdentityMatchResult match(const GalleryIdentity& a, const GalleryIdentity& b);
    static bool arePageCountsCompatible(int a, int b);
    static QString foldText(const QString& input);
    static double diceSimilarity(const QSet<QString>& a, const QSet<QString>& b);
};

} // namespace acervo
