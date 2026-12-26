#pragma once

// Özel varlıklara (Ruling AÇIK-1: Herkul külliyatı ve yazı tipleri; açık depoda yok) muhtaç sınamalar. Varlık yoksa
// çağıran sınama işlevi NEDENİYLE atlanır (QSKIP); KELAM_KABUL_ZORUNLU=1 iken (varlık paketli kabul koşusu) atlanmaz,
// düşer: eksik ya da yanlış yere açılmış paket yeşil görünmez. Çağıran işlev Qt'nin atlama/düşme istisnasıyla
// (QtTest 6.8+) bırakılır: yardımcı işlevlerin (ör. ortak kulliyat()) içinden de çağrılabilir. Yalnız sınamanın ana iş
// parçacığından, olay işleyicisi dışından.

#include "cekirdek/Kaynaklar.h"

#include <QFile>
#include <QFileInfo>
#include <QtTest>

namespace kelam::sinama {

// Dizin var ama içi eksikse (books.json yok) sınamalar atlanmaz: bozuk paket düşüştür.
inline bool kulliyatVar() { return QFileInfo::exists(Kaynaklar::herkulKoku() + QStringLiteral("/corpus")); }

// OFL geri düşüşte (src/CMakeLists.txt) Herkul adlarıyla Lora gömülür.
inline bool herkulYazilariVar()
{
    QFile herkul(QStringLiteral(":/yazitipleri/herkul_souven_demi.ttf")), lora(QStringLiteral(":/yazitipleri/Lora.ttf"));
    return herkul.open(QIODevice::ReadOnly) && lora.open(QIODevice::ReadOnly) && herkul.readAll() != lora.readAll();
}

// Kabul koşusu: varlığa muhtaç sınama atlanamaz.
inline bool varlikZorunlu() { return qEnvironmentVariable("KELAM_KABUL_ZORUNLU") == QLatin1StringView("1"); }

inline QByteArray varlikNedeni(const char* ne)
{
    const QByteArray neden = QByteArray("Özel varlık yok: ") + ne + " (okur-varliklar/ ya da KELAM_VARLIK_DIZINI)";
    return varlikZorunlu() ? neden + ". Kabul koşusunda (KELAM_KABUL_ZORUNLU=1) bu düşüştür." : neden;
}

inline void varlikGerek(bool var, const char* ne, const char* dosya = __builtin_FILE(), int satir = __builtin_LINE())
{
    if (var)
        return;
    if (varlikZorunlu()) {
        QTest::qFail(varlikNedeni(ne).constData(), dosya, satir);
        QTest::Internal::throwOnFail();
    }
    QTest::qSkip(varlikNedeni(ne).constData(), dosya, satir);
    QTest::Internal::throwOnSkip();
}

inline void kulliyatGerek(const char* dosya = __builtin_FILE(), int satir = __builtin_LINE())
{
    varlikGerek(kulliyatVar(), "Herkul külliyatı", dosya, satir);
}

inline void herkulYazilariGerek(const char* dosya = __builtin_FILE(), int satir = __builtin_LINE())
{
    varlikGerek(herkulYazilariVar(), "Herkul yazı tipleri", dosya, satir);
}

} // namespace kelam::sinama
