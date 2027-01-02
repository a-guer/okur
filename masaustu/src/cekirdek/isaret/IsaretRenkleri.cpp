#include "cekirdek/isaret/IsaretRenkleri.h"

#include <QRegularExpression>

#include <algorithm>

namespace kelam {

namespace {

const QString YUVA_ONEKI = QStringLiteral("@highlight-slot:");

bool onaltilik(QStringView s)
{
    return std::all_of(s.begin(), s.end(), [](QChar c) {
        return (c >= u'0' && c <= u'9') || (c >= u'a' && c <= u'f') || (c >= u'A' && c <= u'F');
    });
}

// rgbKey: başındaki '#' atılmış 3/4/6/8 haneli onaltılık rengin büyük harfli RRGGBB'si.
std::optional<QString> rgbAnahtari(const QString& renk)
{
    QString d = renk.trimmed();
    if (d.startsWith(u'#'))
        d.remove(0, 1);
    QString rgb;
    switch (d.size()) {
    case 3:
    case 4:
        for (QChar c : QStringView(d).right(3))
            rgb += QString(2, c);
        break;
    case 6:
        rgb = d;
        break;
    case 8:
        rgb = d.mid(2);
        break;
    default:
        return std::nullopt;
    }
    if (!onaltilik(rgb))
        return std::nullopt;
    return rgb.toUpper();
}

// storedAlpha: kırpılmış, '#'sız 4 haneli rengin ilk hanesi (ikilenmiş) ya da 8 haneli rengin ilk iki hanesi.
std::optional<QString> saklananAlfa(const QString& renk)
{
    QString d = renk.trimmed();
    if (d.startsWith(u'#'))
        d.remove(0, 1);
    if (d.size() == 4)
        return QString(2, d.front()).toUpper();
    if (d.size() == 8)
        return d.left(2).toUpper();
    return std::nullopt;
}

struct YuvaBasvurusu {
    int yuva;
    std::optional<QString> alfa;
};

// parseSlotReference: "@highlight-slot:<0..5>[:<iki onaltılık hane>]".
std::optional<YuvaBasvurusu> yuvaBasvurusu(const QString& renk)
{
    if (!renk.startsWith(YUVA_ONEKI))
        return std::nullopt;
    const QString govde = renk.mid(YUVA_ONEKI.size());
    const qsizetype iki = govde.indexOf(u':');
    bool tamam = false;
    const int yuva = (iki < 0 ? govde : govde.left(iki)).toInt(&tamam);
    if (!tamam || yuva < 0 || yuva > 5)
        return std::nullopt;
    std::optional<QString> alfa;
    if (iki >= 0) {
        const QString a = govde.mid(iki + 1);
        if (a.size() == 2 && onaltilik(a))
            alfa = a.toUpper();
    }
    return YuvaBasvurusu{yuva, alfa};
}

QColor argb(const QString& aarrggbb)
{
    return QColor::fromRgba(QRgb(aarrggbb.toUInt(nullptr, 16)));
}

} // namespace

QString renkBasvurusu(int yuva, const QString& tur)
{
    return YUVA_ONEKI + QString::number(std::clamp(yuva, 0, 5)) + u':'
           + (tur == QLatin1String("underline") ? QStringLiteral("FF") : QStringLiteral("40"));
}

std::optional<int> renkYuvasi(const QString& renk)
{
    if (const auto b = yuvaBasvurusu(renk))
        return b->yuva;
    const auto rgb = rgbAnahtari(renk);
    if (!rgb)
        return std::nullopt;
    for (int i = 0; i < VARSAYILAN_PALET.size(); ++i)
        if (VARSAYILAN_PALET[i].mid(1) == *rgb)
            return i;
    return std::nullopt;
}

QColor renkCoz(const QString& renk, bool koyu)
{
    // resolveReaderHighlightColor: yuva başvurusu ya da RGB'si paletteki bir yuvanınki olan renk (kırpılmış,
    // '#'sız da olabilir) → paletteki renk + saklanan alfa (yoksa opak).
    const std::optional<YuvaBasvurusu> basvuru = yuvaBasvurusu(renk);
    if (const std::optional<int> yuva = basvuru ? std::optional<int>(basvuru->yuva) : renkYuvasi(renk)) {
        const std::optional<QString> alfa = basvuru ? basvuru->alfa : saklananAlfa(renk);
        if (!alfa || onaltilik(*alfa))   // bozuk alfalı "#AARRGGBB" parseColor'da düşer
            return argb(alfa.value_or(QStringLiteral("FF")) + VARSAYILAN_PALET[*yuva].mid(1));
    } else {
        // Gerisi olduğu gibi Color.parseColor'a gider: yalnız tam "#RRGGBB"/"#AARRGGBB" (adlı renkler desteklenmez).
        static const QRegularExpression duz(QStringLiteral("^#(?:[0-9A-Fa-f]{6}|[0-9A-Fa-f]{8})$"));
        if (duz.match(renk).hasMatch())
            return argb(renk.size() == 7 ? QStringLiteral("FF") + renk.mid(1) : renk.mid(1));
    }
    return QColor::fromRgba(koyu ? 0xFF8A6F3A : 0xFFDDC07E);
}

bool vurgusuz(const Isaret& i)
{
    return i.tur == TUR_BOLUM || i.renk.compare(NOT_RENGI, Qt::CaseInsensitive) == 0 || !renkYuvasi(i.renk);
}

bool metinBoyanmaz(const QString& tur, const QString& renk)
{
    return tur == TUR_BOLUM || renk.compare(NOT_RENGI, Qt::CaseInsensitive) == 0;
}

QColor vurguKenarRengi(int yuva, bool koyu)
{
    // Paletin tonları (sarı, gül, yeşil, mavi, kahve, gri) doygunlaştırılmış; karşıtlık ve ayırt edilirlik (CIELAB ΔE ≥ 25)
    // tst_isaretler vurgu_renkleri_okunakli'de ölçülür.
    static const QRgb ACIK[] = {0xFF7A6000, 0xFFB33A2E, 0xFF3E6E2F, 0xFF2F66A3, 0xFF6A3B22, 0xFF5E5E5B};
    static const QRgb KOYU[] = {0xFFE2C044, 0xFFF48C80, 0xFF86C46E, 0xFF78AEEA, 0xFFB07A4E, 0xFFBDBDB6};
    const int i = std::clamp(yuva, 0, 5);
    return QColor::fromRgba(koyu ? KOYU[i] : ACIK[i]);
}

QColor vurguZeminRengi(int yuva, const QColor& yuzey, bool koyu)
{
    const QColor k = vurguKenarRengi(yuva, koyu);
    const qreal a = 0.16;
    return QColor::fromRgbF(yuzey.redF() * (1 - a) + k.redF() * a, yuzey.greenF() * (1 - a) + k.greenF() * a,
                            yuzey.blueF() * (1 - a) + k.blueF() * a);
}

int siradakiRenkYuvasi(const QList<Isaret>& sayfaVurgulari)
{
    const int n = int(VARSAYILAN_PALET.size());
    QList<bool> kullanilan(n, false);
    const Isaret* son = nullptr;
    int sonYuva = -1;
    for (const Isaret& i : sayfaVurgulari) {
        if (i.tur != TUR_VURGU || vurgusuz(i))
            continue;
        const int yuva = *renkYuvasi(i.renk);
        kullanilan[yuva] = true;
        if (!son || std::pair(i.olusturma, i.anahtar) > std::pair(son->olusturma, son->anahtar)) {
            son = &i;
            sonYuva = yuva;
        }
    }
    for (int y = 0; y < n; ++y)
        if (!kullanilan[y])
            return y;
    return (sonYuva + 1) % n;
}

} // namespace kelam
