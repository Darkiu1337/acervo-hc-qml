#include "GalleryIdentityMatcher.h"

#include <QRegularExpression>
#include <bit>
#include <cmath>

namespace acervo {

namespace {

int popcount32(uint32_t x) {
    return std::popcount(x);
}

int romanToInt(const QString& s) {
    static const QHash<QString, int> kRoman = {
        {QStringLiteral("i"), 1}, {QStringLiteral("ii"), 2}, {QStringLiteral("iii"), 3},
        {QStringLiteral("iv"), 4}, {QStringLiteral("v"), 5}, {QStringLiteral("vi"), 6},
        {QStringLiteral("vii"), 7}, {QStringLiteral("viii"), 8}, {QStringLiteral("ix"), 9},
        {QStringLiteral("x"), 10}, {QStringLiteral("xi"), 11}, {QStringLiteral("xii"), 12},
        {QStringLiteral("xiii"), 13}, {QStringLiteral("xiv"), 14}, {QStringLiteral("xv"), 15},
        {QStringLiteral("xvi"), 16}, {QStringLiteral("xvii"), 17}, {QStringLiteral("xviii"), 18},
        {QStringLiteral("xix"), 19}, {QStringLiteral("xx"), 20},
    };
    return kRoman.value(s.toLower(), -1);
}

bool isChapterMarker(const QString& w) {
    static const QSet<QString> kMarkers = {
        QStringLiteral("ep"), QStringLiteral("episode"), QStringLiteral("ch"), QStringLiteral("chap"),
        QStringLiteral("chapter"), QStringLiteral("pt"), QStringLiteral("part"), QStringLiteral("vol"),
        QStringLiteral("volume"), QStringLiteral("no"), QStringLiteral("num"), QStringLiteral("issue"),
        QStringLiteral("book"),
    };
    return kMarkers.contains(w);
}

bool isPlausibleCreator(const QString& raw) {
    const QString s = GalleryIdentityMatcher::foldText(raw).trimmed();
    if (s.size() < 2) return false;
    static const QRegularExpression digitsOnly(QStringLiteral(R"(^\d+$)"));
    if (digitsOnly.match(s).hasMatch()) return false;
    static const QRegularExpression eventRe(QStringLiteral(R"(^(c\d{2,3}|comiket\s*\d*|comic1.*|reitaisai.*|sc\d+|ff\d+|pf\d+)$)"));
    if (eventRe.match(s).hasMatch()) return false;
    static const QRegularExpression scanRe(QStringLiteral(R"(漢化|汉化|翻譯|翻訳|번역|translations?|scanlations?|scans|tl\b)"));
    if (scanRe.match(raw.toLower()).hasMatch()) return false;

    static const QSet<QString> kNoise = {
        QStringLiteral("english"), QStringLiteral("chinese"), QStringLiteral("japanese"), QStringLiteral("korean"),
        QStringLiteral("spanish"), QStringLiteral("portuguese"), QStringLiteral("russian"), QStringLiteral("french"),
        QStringLiteral("digital"), QStringLiteral("uncensored"), QStringLiteral("decensored"), QStringLiteral("colored"),
        QStringLiteral("color"), QStringLiteral("full color"), QStringLiteral("full-color"), QStringLiteral("original"),
        QStringLiteral("anthology"), QStringLiteral("ai generated"), QStringLiteral("ai-generated"),
        QStringLiteral("dl版"), QStringLiteral("無修正"), QStringLiteral("无修正"),
        QStringLiteral("ongoing"), QStringLiteral("complete"), QStringLiteral("completed"),
        QStringLiteral("doujinshi"), QStringLiteral("manga"), QStringLiteral("patreon"), QStringLiteral("fanbox"),
        QStringLiteral("fantia"), QStringLiteral("gumroad"), QStringLiteral("dl"), QStringLiteral("web"),
        QStringLiteral("raw"), QStringLiteral("rewrite"), QStringLiteral("translated"), QStringLiteral("ai"),
    };
    if (kNoise.contains(s)) return false;
    return true;
}

bool hasLatinScript(const QString& s) {
    for (QChar c : s) {
        if ((c >= QLatin1Char('a') && c <= QLatin1Char('z')) || (c >= QLatin1Char('A') && c <= QLatin1Char('Z'))) {
            return true;
        }
    }
    return false;
}

bool areScriptsDisjoint(const QSet<QString>& a, const QSet<QString>& b) {
    bool aLat = false, aNon = false, bLat = false, bNon = false;
    for (const auto& s : a) {
        if (hasLatinScript(s)) aLat = true;
        else aNon = true;
    }
    for (const auto& s : b) {
        if (hasLatinScript(s)) bLat = true;
        else bNon = true;
    }
    return (aLat && !aNon && bNon && !bLat) || (aNon && !aLat && bLat && !bNon);
}

TitleVariant buildVariant(const QString& rawSegment) {
    QString s = rawSegment;

    // Preserve meaningful chapter/part numbers inside parentheses before stripping brackets
    // Exclude bare 4-digit release years like (2024) or (1999) so they don't trigger Sequel Lock
    static const QRegularExpression meaningfulParen(
        QStringLiteral(R"(\(\s*((?:ep|episode|ch|chap|chapter|pt|part|vol|volume|no|issue|book)?\.?\s*(?:(?!19\d\d\b|20\d\d\b)\d+|[ivx]{1,4}))\s*\))"),
        QRegularExpression::CaseInsensitiveOption);
    s.replace(meaningfulParen, QStringLiteral(" \\1 "));

    // Iteratively strip bracketed metadata
    static const QRegularExpression bracketRe(QStringLiteral(R"(\[[^\[\]]*\]|\([^\(\)]*\)|\{[^\{\}]*\}|【[^【】]*】|（[^（）]*）)"));
    for (int pass = 0; pass < 4; ++pass) {
        QString next = s;
        next.remove(bracketRe);
        if (next == s) break;
        s = next;
    }

    const QString folded = GalleryIdentityMatcher::foldText(s);
    const QStringList rawWords = folded.split(QLatin1Char(' '), Qt::SkipEmptyParts);

    QStringList compWords;
    QStringList baseWords;
    QList<int> nums;
    QSet<QString> tokens;

    for (int i = 0; i < rawWords.size(); ++i) {
        const QString& w = rawWords.at(i);
        bool isInt = false;
        const int nVal = w.toInt(&isInt);
        if (isInt) {
            nums.append(nVal);
            compWords.append(QString::number(nVal));
            continue;
        }
        if (isChapterMarker(w) && i + 1 < rawWords.size()) {
            const QString& next = rawWords.at(i + 1);
            bool nextInt = false;
            const int nextNum = next.toInt(&nextInt);
            const int nextRom = nextInt ? -1 : romanToInt(next);
            if (nextInt || nextRom > 0) {
                const int v = nextInt ? nextNum : nextRom;
                nums.append(v);
                compWords.append(QString::number(v));
                ++i;
                continue;
            }
        }
        if (i == rawWords.size() - 1 && w != QLatin1String("i")) {
            const int rom = romanToInt(w);
            if (rom > 0) {
                nums.append(rom);
                compWords.append(QString::number(rom));
                continue;
            }
        }
        compWords.append(w);
        baseWords.append(w);
        tokens.insert(w);
    }

    TitleVariant tv;
    tv.comparable = compWords.join(QLatin1Char(' '));
    tv.baseWithoutNumbers = baseWords.join(QLatin1Char(' '));
    tv.numericSignature = nums;
    tv.tokens = tokens;
    tv.wordCount = static_cast<int>(compWords.size());
    tv.charLength = static_cast<int>(tv.comparable.size());
    return tv;
}

} // namespace

bool CoverPerceptualHash::isInformative() const {
    const int hBits = popcount32(hHi) + popcount32(hLo);
    const int vBits = popcount32(vHi) + popcount32(vLo);
    const int total = hBits + vBits;
    return total >= 18 && total <= 110 && hBits >= 6 && hBits <= 58 && vBits >= 6 && vBits <= 58;
}

int CoverPerceptualHash::hammingDistance(const CoverPerceptualHash& o) const {
    return popcount32(hHi ^ o.hHi) + popcount32(hLo ^ o.hLo) +
           popcount32(vHi ^ o.vHi) + popcount32(vLo ^ o.vLo);
}

QString CoverPerceptualHash::toHex() const {
    return QStringLiteral("%1%2%3%4")
        .arg(hHi, 8, 16, QLatin1Char('0'))
        .arg(hLo, 8, 16, QLatin1Char('0'))
        .arg(vHi, 8, 16, QLatin1Char('0'))
        .arg(vLo, 8, 16, QLatin1Char('0'));
}

std::optional<CoverPerceptualHash> CoverPerceptualHash::fromHex(const QString& hex) {
    if (hex.size() != 32) return std::nullopt;
    bool ok1 = false, ok2 = false, ok3 = false, ok4 = false;
    CoverPerceptualHash h;
    h.hHi = hex.mid(0, 8).toUInt(&ok1, 16);
    h.hLo = hex.mid(8, 8).toUInt(&ok2, 16);
    h.vHi = hex.mid(16, 8).toUInt(&ok3, 16);
    h.vLo = hex.mid(24, 8).toUInt(&ok4, 16);
    if (!ok1 || !ok2 || !ok3 || !ok4 || !h.isInformative()) return std::nullopt;
    return h;
}

std::optional<CoverPerceptualHash> CoverPerceptualHash::computeFromImage(const QImage& img) {
    if (img.isNull()) return std::nullopt;
    const QImage small = img.scaled(9, 9, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_RGBA8888);
    if (small.width() != 9 || small.height() != 9) return std::nullopt;

    int luma[9][9];
    int minL = 255, maxL = 0;
    for (int y = 0; y < 9; ++y) {
        const uchar* row = small.constScanLine(y);
        for (int x = 0; x < 9; ++x) {
            const int r = row[x * 4];
            const int g = row[x * 4 + 1];
            const int b = row[x * 4 + 2];
            const int l = (299 * r + 587 * g + 114 * b) / 1000;
            luma[y][x] = l;
            if (l < minL) minL = l;
            if (l > maxL) maxL = l;
        }
    }
    if (maxL - minL < 18) return std::nullopt;

    uint64_t hHash = 0;
    uint64_t vHash = 0;
    int bit = 63;
    for (int y = 0; y < 8; ++y) {
        for (int x = 0; x < 8; ++x) {
            if (luma[y][x] > luma[y][x + 1]) hHash |= (uint64_t(1) << bit);
            if (luma[y][x] > luma[y + 1][x]) vHash |= (uint64_t(1) << bit);
            --bit;
        }
    }

    CoverPerceptualHash out;
    out.hHi = static_cast<uint32_t>(hHash >> 32);
    out.hLo = static_cast<uint32_t>(hHash & 0xFFFFFFFFULL);
    out.vHi = static_cast<uint32_t>(vHash >> 32);
    out.vLo = static_cast<uint32_t>(vHash & 0xFFFFFFFFULL);
    if (!out.isInformative()) return std::nullopt;
    return out;
}

QString GalleryIdentityMatcher::foldText(const QString& input) {
    QString out;
    out.reserve(input.size());
    for (QChar ch : input) {
        const ushort u = ch.unicode();
        if (u == 0x3000) {
            out.append(QLatin1Char(' '));
        } else if (u >= 0xFF01 && u <= 0xFF5E) {
            out.append(QChar(u - 0xFEE0));
        } else {
            out.append(ch);
        }
    }
    out = out.normalized(QString::NormalizationForm_KD).toLower();
    out.replace(QStringLiteral("&"), QStringLiteral(" and "));
    out.remove(QLatin1Char('\''));
    out.remove(QChar(0x2019));

    QString clean;
    clean.reserve(out.size());
    bool lastSpace = true;
    for (QChar ch : out) {
        if (ch.category() == QChar::Mark_NonSpacing) continue;
        if (ch.isLetterOrNumber()) {
            clean.append(ch);
            lastSpace = false;
        } else if (!lastSpace) {
            clean.append(QLatin1Char(' '));
            lastSpace = true;
        }
    }
    return clean.trimmed();
}

GalleryIdentity GalleryIdentity::extract(const Gallery& g) {
    GalleryIdentity id;
    id.gid = g.gid;
    id.source = g.source;
    id.pageCount = g.pageCount;
    if (!g.coverHash.isEmpty()) id.coverHash = CoverPerceptualHash::fromHex(g.coverHash);

    auto addCreator = [&](const QString& c) {
        const QString f = GalleryIdentityMatcher::foldText(c);
        if (isPlausibleCreator(c) && !f.isEmpty()) id.creators.insert(f);
    };

    for (const auto& t : g.tags) {
        if (t.ns == QLatin1String("artist") || t.ns == QLatin1String("group")) {
            addCreator(t.key);
        }
    }
    if (g.source != GallerySource::EH && !g.uploader.isEmpty()) {
        for (const QString& part : g.uploader.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
            addCreator(part);
        }
    }

    auto extractFromTitle = [&](const QString& title) {
        if (title.trimmed().isEmpty()) return;

        // Extract bracketed creator prefixes [Circle (Artist)] / 【...】
        static const QRegularExpression prefixCreatorRe(QStringLiteral(R"([\[【]([^\]】]+)[\]】])"));
        auto pit = prefixCreatorRe.globalMatch(title);
        while (pit.hasNext()) {
            const QString content = pit.next().captured(1);
            static const QRegularExpression innerParen(QStringLiteral(R"(\(([^()]+)\))"));
            if (const auto ipm = innerParen.match(content); ipm.hasMatch()) {
                addCreator(ipm.captured(1));
                QString outer = content;
                outer.remove(innerParen);
                addCreator(outer);
            } else {
                addCreator(content);
            }
        }

        // Bilingual split
        static const QRegularExpression splitRe(QStringLiteral(R"(\s*(?:\|| ー | — | ― | / )\s*)"));
        const QStringList segs = title.split(splitRe, Qt::SkipEmptyParts);
        QSet<QString> seenComp;
        auto pushVar = [&](const QString& seg) {
            TitleVariant tv = buildVariant(seg);
            if (!tv.comparable.isEmpty() && !seenComp.contains(tv.comparable)) {
                seenComp.insert(tv.comparable);
                id.variants.append(std::move(tv));
            }
        };
        for (const QString& seg : segs) pushVar(seg);
        if (segs.size() > 1) pushVar(title);
    };

    extractFromTitle(g.title);
    if (!g.altTitle.isEmpty()) extractFromTitle(g.altTitle);
    return id;
}

bool GalleryIdentityMatcher::arePageCountsCompatible(int a, int b) {
    if (a <= 0 || b <= 0) return true;
    const int diff = std::abs(a - b);
    const int mn = qMin(a, b);
    int allowed = 1;
    if (mn <= 5) allowed = 1;
    else if (mn <= 20) allowed = 2;
    else allowed = qMin(10, qMax(2, static_cast<int>(std::lround(mn * 0.08))));
    return diff <= allowed;
}

double GalleryIdentityMatcher::diceSimilarity(const QSet<QString>& a, const QSet<QString>& b) {
    if (a.isEmpty() || b.isEmpty()) return 0.0;
    int inter = 0;
    for (const auto& t : a) {
        if (b.contains(t)) ++inter;
    }
    return (2.0 * inter) / static_cast<double>(a.size() + b.size());
}

IdentityMatchResult GalleryIdentityMatcher::match(const GalleryIdentity& a, const GalleryIdentity& b) {
    if (a.gid == b.gid) return {false, {}};
    if (!arePageCountsCompatible(a.pageCount, b.pageCount)) return {false, {}};

    // Sequel lock: reject if variants share base title but differ in numeric signature
    for (const auto& va : a.variants) {
        for (const auto& vb : b.variants) {
            if (va.numericSignature != vb.numericSignature) {
                if (!va.baseWithoutNumbers.isEmpty() && va.baseWithoutNumbers == vb.baseWithoutNumbers) {
                    return {false, {}};
                }
                if (va.tokens.size() >= 2 && vb.tokens.size() >= 2 && diceSimilarity(va.tokens, vb.tokens) >= 0.85) {
                    return {false, {}};
                }
            }
        }
    }

    // Creator overlap / contradiction
    bool creatorMatch = false;
    for (const QString& ca : a.creators) {
        for (const QString& cb : b.creators) {
            if (ca == cb || (ca.size() >= 5 && cb.size() >= 5 && (ca.contains(cb) || cb.contains(ca)))) {
                creatorMatch = true;
                break;
            }
        }
        if (creatorMatch) break;
    }
    const bool creatorContradiction = !creatorMatch && !a.creators.isEmpty() && !b.creators.isEmpty() &&
                                      !areScriptsDisjoint(a.creators, b.creators);

    const bool bothPagesKnown = (a.pageCount > 0 && b.pageCount > 0);
    int coverDist = 999;
    if (a.coverHash.has_value() && b.coverHash.has_value()) {
        coverDist = a.coverHash->hammingDistance(*b.coverHash);
    }

    // Rule 1: Strong visual cover hash
    if (coverDist <= (bothPagesKnown && !creatorContradiction ? 14 : 10)) {
        return {true, QStringLiteral("strongCoverHash")};
    }

    // Rules 2-5: Exact title variant match
    for (const auto& va : a.variants) {
        for (const auto& vb : b.variants) {
            if (va.comparable == vb.comparable && va.numericSignature == vb.numericSignature) {
                if (creatorMatch) return {true, QStringLiteral("exactTitleAndCreator")};
                if (coverDist <= 22) return {true, QStringLiteral("exactTitleAndCoverHash")};
                if (!creatorContradiction && bothPagesKnown && va.isDistinctive()) {
                    return {true, QStringLiteral("exactDistinctiveTitleAndPageCount")};
                }
                if (!creatorContradiction && !bothPagesKnown && va.isVeryDistinctive()) {
                    return {true, QStringLiteral("exactVeryDistinctiveTitle")};
                }
            }
        }
    }

    // Rule 6: Fuzzy Dice >= 0.85 with creator or cover corroboration
    if (!creatorContradiction && (creatorMatch || coverDist <= 22)) {
        for (const auto& va : a.variants) {
            if (va.tokens.size() < 3) continue;
            for (const auto& vb : b.variants) {
                if (vb.tokens.size() < 3) continue;
                if (va.numericSignature != vb.numericSignature) continue;
                int inter = 0;
                for (const auto& t : va.tokens) {
                    if (vb.tokens.contains(t)) ++inter;
                }
                if (inter >= 3 && diceSimilarity(va.tokens, vb.tokens) >= 0.85) {
                    return {true, creatorMatch ? QStringLiteral("fuzzyTitleAndCreator") : QStringLiteral("fuzzyTitleAndCoverHash")};
                }
            }
        }
    }

    return {false, {}};
}

} // namespace acervo
