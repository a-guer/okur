// Okur'un `.textpack` yazıcısı (tasarım eki Karar B9, B20): sıkıştırmasız, sabit tarihli, sabit sıralı, belirlenimli;
// aynı içerik Android'in yazıcısıyla bayt bayt aynı (altınlar app/src/test/resources/baglanti/*-ornek.textpack).

#include "cekirdek/baglanti/Onizleme.h"
#include "cekirdek/baglanti/ParcaBirlestirici.h"
#include "cekirdek/baglanti/ZipYazici.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTest>
#include <QtEndian>

using namespace kelam::baglanti;
using namespace Qt::StringLiterals;

namespace {

QString fiksturYolu(const QString& ad)
{
    return qEnvironmentVariable("KELAM_DEPO_KOKU", QStringLiteral(KELAM_DEPO_KOKU)) +
           QStringLiteral("/app/src/test/resources/baglanti/") + ad;
}

QByteArray dosya(const QString& yol)
{
    QFile f(yol);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return f.readAll();
}

// 16×12 ve 10×8 düz renkli PNG'ler (Android TextpackYaziciTest ile aynı baytlar).
const QByteArray PNG_16X12 = QByteArray::fromHex(
    "89504e470d0a1a0a0000000d49484452000000100000000c0802000000e485aad6000000154944415478da633811a041126218d530"
    "aa013b02002a78f0018c6164870000000049454e44ae426082");
const QByteArray PNG_10X8 = QByteArray::fromHex(
    "89504e470d0a1a0a0000000d494844520000000a0000000808020000004f98f9e1000000114944415478da63908b5a8007310c57"
    "69003cce5781c8b2f6aa0000000049454e44ae426082");

quint16 u16(const QByteArray& b, qsizetype i)
{
    return qFromLittleEndian<quint16>(b.constData() + i);
}

quint32 u32(const QByteArray& b, qsizetype i)
{
    return qFromLittleEndian<quint32>(b.constData() + i);
}

// Küçük ZIP okuyucusu: yerel başlıklar, merkezî dizin ve son kayıt; her alan denetlenir. Tutmayan alan `hata`ya yazılır
// (boş liste döner); çağıran OKU ile sınamayı düşürür, ikili çökmez.
struct Girdi {
    QString ad;
    QByteArray veri;
};

QList<Girdi> oku(const QByteArray& z, QString& hata)
{
    QList<Girdi> yerel;
    qsizetype k = 0;
    while (k + 30 <= z.size() && u32(z, k) == 0x04034b50) {
        if (u16(z, k + 4) != 10 || u16(z, k + 6) != 0x0800 || u16(z, k + 8) != 0 || u16(z, k + 10) != 0
            || u16(z, k + 12) != ((1 << 5) | 1) || u16(z, k + 28) != 0) {
            hata = u"yerel başlık alanı beklenmedik"_s;
            return {};
        }
        const quint32 crc = u32(z, k + 14), boy = u32(z, k + 18);
        if (u32(z, k + 22) != boy) {
            hata = u"boyutlar farklı"_s;
            return {};
        }
        const quint16 adBoyu = u16(z, k + 26);
        const QString ad = QString::fromUtf8(z.mid(k + 30, adBoyu));
        const QByteArray veri = z.mid(k + 30 + adBoyu, boy);
        if (crc32(veri) != crc) {
            hata = u"CRC tutmuyor"_s;
            return {};
        }
        yerel.append({ad, veri});
        k += 30 + adBoyu + boy;
    }
    const qsizetype dizinBasi = k;
    int sira = 0;
    while (k + 46 <= z.size() && u32(z, k) == 0x02014b50) {
        const quint16 adBoyu = u16(z, k + 28);
        if (u16(z, k + 4) != 10 || u16(z, k + 6) != 10 || u16(z, k + 8) != 0x0800 || u16(z, k + 10) != 0
            || u16(z, k + 12) != 0 || u16(z, k + 14) != ((1 << 5) | 1) || u16(z, k + 30) != 0 || u16(z, k + 32) != 0
            || u32(z, k + 38) != 0 || QString::fromUtf8(z.mid(k + 46, adBoyu)) != yerel.value(sira).ad
            || u32(z, k + 20) != quint32(yerel.value(sira).veri.size())) {
            hata = u"merkezî dizin alanı beklenmedik"_s;
            return {};
        }
        k += 46 + adBoyu;
        ++sira;
    }
    if (k + 22 > z.size() || sira != yerel.size() || u32(z, k) != 0x06054b50 || u16(z, k + 8) != sira || u16(z, k + 10) != sira
        || u32(z, k + 12) != quint32(k - dizinBasi) || u32(z, k + 16) != quint32(dizinBasi) || u16(z, k + 20) != 0
        || k + 22 != z.size())
    {
        hata = u"son kayıt beklenmedik"_s;
        return {};
    }
    return yerel;
}

} // namespace

// Okur, yapı bozuksa hangi alanın tutmadığını QTest çıktısında gösterip sınamayı düşürür.
#define OKU(hedef, veri)                                                                                               \
    QString hedef##Hatasi;                                                                                             \
    const QList<Girdi> hedef = oku((veri), hedef##Hatasi);                                                             \
    QVERIFY2(hedef##Hatasi.isEmpty(), qPrintable(hedef##Hatasi))

class ZipYaziciTesti : public QObject {
    Q_OBJECT

private slots:
    void crc32_bilinen()
    {
        QCOMPARE(crc32("123456789"), 0xCBF43926u);
        QCOMPARE(crc32({}), 0u);
    }

    void yapi()
    {
        const QByteArray z = zipYaz({{u"text.md"_s, "# Başlık"}, {u"info.json"_s, "{}"}, {u"assets/çağ"_s, PNG_10X8}});
        OKU(g, z);
        QCOMPARE(g.size(), 3);
        QCOMPARE(g.at(0).ad, u"text.md"_s);
        QCOMPARE(g.at(0).veri, QByteArray("# Başlık"));
        QCOMPARE(g.at(1).ad, u"info.json"_s);
        QCOMPARE(g.at(2).ad, u"assets/çağ"_s);   // UTF-8 ad
        QCOMPARE(g.at(2).veri, PNG_10X8);
        OKU(bos, zipYaz({}));   // boş arşiv de geçerli
        QVERIFY(bos.isEmpty());
    }

    // Okuyucunun kendisi: bozuk CRC ve kesik arşiv hata metniyle yakalanır (ikili çökmez).
    void okuyucu_bozugu_yakalar()
    {
        QByteArray z = zipYaz({{u"a"_s, "veri"}});
        QString hata;
        z[30 + 1] = 'X';   // girdi verisi (ad "a" 1 bayt): CRC tutmaz
        QVERIFY(oku(z, hata).isEmpty());
        QCOMPARE(hata, u"CRC tutmuyor"_s);
        hata.clear();
        QVERIFY(oku(zipYaz({{u"a"_s, "veri"}}).chopped(5), hata).isEmpty());
        QCOMPARE(hata, u"son kayıt beklenmedik"_s);
    }

    void belirlenimli()
    {
        const QByteArray a = textpackYaz(u"Metin"_s, {{u"r1"_s, PNG_16X12}}, u"B"_s, u"Y"_s);
        QCOMPARE(textpackYaz(u"Metin"_s, {{u"r1"_s, PNG_16X12}}, u"B"_s, u"Y"_s), a);
    }

    void textpack_girdileri()
    {
        OKU(g, textpackYaz(u"# Başlık\n\nMetin."_s, {{u"r1"_s, PNG_16X12}, {u"r2"_s, PNG_10X8}}, u"Başlık"_s,
                           u"Yazar"_s));
        QCOMPARE(g.size(), 4);
        QCOMPARE(g.at(0).ad, u"text.md"_s);
        QCOMPARE(g.at(1).ad, u"info.json"_s);
        QCOMPARE(g.at(1).veri, QByteArray(R"({"version":2,"type":"net.daringfireball.markdown","transient":false,)"
                                          R"("okur":{"baslik":"Başlık","yazar":"Yazar"}})"));
        QCOMPARE(g.at(2).ad, u"assets/r1"_s);
        QCOMPARE(g.at(3).ad, u"assets/r2"_s);
    }

    // Başlıktaki tırnak, ters bölü ve denetim karakteri geçerli JSON'la taşınır (Android jsonDize ile aynı kaçış).
    void bilgi_kacisi()
    {
        const QString baslik = u"\"Tırnak\" \\ ters\tsekme\nsatır\u0001 \u2028"_s;
        const QByteArray j = bilgiJson(baslik, {});
        QVERIFY(j.contains(R"(\"Tırnak\" \\ ters\tsekme\nsatır\u0001 )"));
        const QJsonObject okur = QJsonDocument::fromJson(j).object().value(u"okur").toObject();
        QCOMPARE(okur.value(u"baslik").toString(), baslik);
        QCOMPARE(okur.value(u"yazar").toString(), QString());
    }

    // Altın paket: onizleme-ornek.json'un parçaları (B7) + iki küçük resim + Başlık/Yazar. Sunucu dönüştürerek sınar
    // (test_istemci_altin_paketleri). Dosya yalnız OKUR_ALTIN_YAZ=1 ile üretilir. Android'in altınıyla da aynı bayt.
    void textpack_altin()
    {
        const QByteArray ornek = dosya(fiksturYolu(u"onizleme-ornek.json"_s));
        QVERIFY2(!ornek.isEmpty(), "onizleme-ornek.json yok");
        const OnizlemeSonucu s = onizlemeAyristir(QJsonDocument::fromJson(ornek).object());
        QList<BirlesimParcasi> parcalar;
        for (const Parca& p : s.parcalar)
            parcalar.append({p.md, p.listeBas, p.listeSon});
        const QString md = parcalariBirlestir(parcalar);
        QVERIFY(md.contains(u"![Göç eden leylek sürüsü](assets/r1)"_s));
        const QByteArray veri =
            textpackYaz(md, {{u"r1"_s, PNG_16X12}, {u"r2"_s, PNG_10X8}}, u"Başlık"_s, u"Yazar"_s);
        const QString altin = fiksturYolu(u"masaustu-ornek.textpack"_s);
        if (qEnvironmentVariable("OKUR_ALTIN_YAZ") == u"1") {
            QFile f(altin);
            QVERIFY(f.open(QIODevice::WriteOnly) && f.write(veri) == veri.size());
        }
        QVERIFY2(QFile::exists(altin), "masaustu-ornek.textpack yok (OKUR_ALTIN_YAZ=1 ile üret)");
        QVERIFY2(dosya(altin) == veri, "altın paket farklı (bilerek değiştiyse OKUR_ALTIN_YAZ=1 ile yeniden üret)");
        OKU(girdiler, veri);
        QCOMPARE(girdiler.at(0).veri, md.toUtf8());
        const QByteArray android = dosya(fiksturYolu(u"android-ornek.textpack"_s));
        QVERIFY2(android == veri, "Android'in altın paketiyle bayt bayt aynı olmalı (B20)");
    }
};

QTEST_GUILESS_MAIN(ZipYaziciTesti)
#include "tst_zip_yazici.moc"
