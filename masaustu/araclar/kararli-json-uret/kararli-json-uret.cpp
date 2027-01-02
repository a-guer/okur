// KararliJsonTest'in (app/src/test/.../anytype/KararliJsonTest.kt) beklenen metinlerini üretir: Android'in
// KararliJson.yaz'ı Qt'nin QJsonDocument::Compact çıktısıyla bayt bayt aynı olmalı (Android planı D7).
//
// Proje sınama ikilisi değildir, CMake'e girmez; elle, tek seferlik derlenip koşulur:
//   g++ -std=c++17 -fPIC masaustu/araclar/kararli-json-uret/kararli-json-uret.cpp \
//       $(pkg-config --cflags --libs Qt6Core) -o ~/.cache/okur-gecici/kararli-json-uret
//   ~/.cache/okur-gecici/kararli-json-uret
// Çıktının her satırı KararliJsonTest'teki bir beklenen metindir (sırayla: kaçışlar, anahtar sırası, ondalıklar,
// tam sayılar, okunup yeniden yazılan dizi, okunup yeniden yazılan nesne). İlk üretim: Qt 6.10.2, 2026-12-18.
// Qt sürümü değişince yeniden koşup sınamadaki metinlerle karşılaştırın.

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <cmath>
#include <cstdio>

static void yaz(const QJsonDocument& d)
{
    const QByteArray b = d.toJson(QJsonDocument::Compact);
    fwrite(b.constData(), 1, size_t(b.size()), stdout);
    fputc('\n', stdout);
}

int main()
{
    // kararli_json_kacislari: U+0000..U+001F ve DEL (0x7f ham bayt olarak çıkar).
    QString kontrol;
    for (int i = 0; i < 0x20; ++i) kontrol.append(QChar(i));
    kontrol.append(QChar(0x7f));
    yaz(QJsonDocument(QJsonObject{{"q", QString::fromUtf8("\"\\/é ﷺ 😀")}, {"c", kontrol}, {"n", 1765843200000.0}}));

    // anahtarlar_utf16_sirasinda_bosluksuz
    QJsonObject sira;
    sira.insert(QString::fromUtf8("é"), 1);
    sira.insert("Z", 2);
    sira.insert("a", QJsonArray{true, false, QJsonValue()});
    sira.insert(QString::fromUtf8("😀"), 3);
    sira.insert(QString(QChar(0xFF5E)), 4);
    yaz(QJsonDocument(sira));

    // sayilar_qt_gibi_yazilir: ondalıklar, sonra tam sayılar
    yaz(QJsonDocument(QJsonArray{0.0001, 0.00012345, 1.0000000000000002, 1e-300, 9.3e18, 9.2e18, -9.2233720368547758e18,
        1e17, 0.1, 123456.75, -2.5e-5, 3.0e15 + 0.5, std::nan(""), INFINITY, 1e-4, 9.999e-5, 1234567890123.25}));
    yaz(QJsonDocument(QJsonArray{1e15, 1e10, 2.0, QJsonValue(qint64(100000000000000000LL)), 9007199254740992.0,
        9007199254740994.0, 1e16, -0.0}));

    // okunan_qt_gibi_yeniden_yazilir
    yaz(QJsonDocument::fromJson("[1e15, 10000000000, 1.0, 2.50, 100000000000000000000, -0, 1E2]"));
    yaz(QJsonDocument::fromJson(R"( { "b" : "\u00e9\ud83d\ude00\/\n" , "a" : { } , "c" : [ ] } )"));
    return 0;
}
