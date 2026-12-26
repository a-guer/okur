#include "cekirdek/dizgi/YaziTipleri.h"

#include <QDir>
#include <QFontDatabase>
#include <QMutex>
#include <QMutexLocker>
#include <QSet>

#include <algorithm>
#include <cmath>

namespace kelam {

namespace {

// :/yazitipleri/ altındaki dosyalar (src/CMakeLists.txt) ve kayıttan sonra beklenen aileler.
constexpr const char* dosyalar[] = {
    "Literata.ttf", "Literata-Italic.ttf", "Lora.ttf", "Lora-Italic.ttf", "PlusJakartaSans.ttf",
    "herkul_latin_souven.ttf", "herkul_souven_light.ttf", "herkul_souven_light_italic.ttf",
    "herkul_souven_demi.ttf", "herkul_souven_italic.ttf", "herkul_shaikh_hamdullah_mushaf.ttf",
};

const QString literata = QStringLiteral("Literata");
const QString lora = QStringLiteral("Lora");
const QString jakarta = QStringLiteral("Plus Jakarta Sans");
const QString mushaf = QStringLiteral("Shaikh Hamdullah Mushaf");
const QString souven = QStringLiteral("Souvenir");             // herkul_latin_souven (Regular)
const QString souvenLt = QStringLiteral("Souvenir Lt BT");     // Light, Light Italic, Demi
const QString souvenSaid = QStringLiteral("SouvenirSaid");     // Italic

QMutex kilit;
bool yuklendi = false;

void boyut(QFont& f, qreal px)
{
    f.setPixelSize(std::max(1, int(std::lround(px))));
}

void eksenler(QFont& f, int agirlik, qreal px, bool optikBoy)
{
    f.setWeight(QFont::Weight(std::clamp(agirlik, 1, 1000)));
    f.setVariableAxis(QFont::Tag("wght"), float(agirlik));
    if (optikBoy)
        f.setVariableAxis(QFont::Tag("opsz"), float(std::clamp<qreal>(px, 7, 72)));
}

} // namespace

bool YaziTipleri::yukle()
{
    QMutexLocker k(&kilit);
    if (yuklendi)
        return true;
    QSet<QString> aileler;
    for (const char* ad : dosyalar) {
        const int kimlik = QFontDatabase::addApplicationFont(QStringLiteral(":/yazitipleri/") + QLatin1StringView(ad));
        if (kimlik < 0)
            return false;
        for (const QString& a : QFontDatabase::applicationFontFamilies(kimlik))
            aileler.insert(a);
    }
    // OFL geri düşüş (özel varlık paketi yok; src/CMakeLists.txt Herkul dosya adlarına Lora gömer): Herkul aileleri
    // Lora'ya eşlenir, sistem yazısına düşmez. Özel yazı tipleriyle aileler kayıtlıdır, eşleme yapılmaz.
    for (const QString& a : {mushaf, souven, souvenLt, souvenSaid}) {
        if (!aileler.contains(a) && aileler.contains(lora)) {
            QFont::insertSubstitution(a, lora);
            aileler.insert(a);
        }
    }
    for (const QString& a : {literata, lora, jakarta, mushaf, souven, souvenLt, souvenSaid})
        if (!aileler.contains(a))
            return false;
    yuklendi = true;
    return true;
}

QFont YaziTipleri::govde(GovdeYazisi yazi, qreal px, int agirlik, bool egik)
{
    QFont f;
    if (yazi == GovdeYazisi::Lora) {
        // Lora: yalnız wght (400–700), optik boy yok.
        f.setFamily(lora);
        eksenler(f, std::clamp(agirlik, 400, 700), px, false);
    } else if (yazi == GovdeYazisi::Literata) {
        f.setFamily(literata);
        eksenler(f, agirlik, px, true);
    } else {
        // Herkul Souven: Android'deki FontFamily eşlemesi (Light, Normal, SemiBold/Bold = Demi).
        const QString& aile = agirlik >= 500 ? souvenLt : agirlik >= 350 ? (egik ? souvenSaid : souven) : souvenLt;
        f.setFamily(aile);
        f.setWeight(agirlik >= 500 ? QFont::DemiBold : agirlik >= 350 ? QFont::Normal : QFont::Light);
    }
    f.setItalic(egik);
    boyut(f, px);
    return f;
}

QFont YaziTipleri::arayuz(qreal px, int agirlik)
{
    QFont f;
    f.setFamily(jakarta);
    eksenler(f, agirlik, px, false);
    boyut(f, px);
    return f;
}

QFont YaziTipleri::arapca(qreal px)
{
    QFont f;
    f.setFamily(mushaf);
    boyut(f, px);
    return f;
}

QString YaziTipleri::literataAilesi() { return literata; }
QString YaziTipleri::loraAilesi() { return lora; }
QString YaziTipleri::govdeAilesi(GovdeYazisi yazi)
{
    return yazi == GovdeYazisi::Lora ? lora : yazi == GovdeYazisi::Literata ? literata : souven;
}
QString YaziTipleri::arayuzAilesi() { return jakarta; }
QString YaziTipleri::arapcaAilesi() { return mushaf; }

} // namespace kelam
