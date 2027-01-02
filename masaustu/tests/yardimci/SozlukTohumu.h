#pragma once

// Sınamalar için sözlük verisi tohumu: veri iş parçacığı başlamadan önce depoya (kelam.sqlite) sözcükler, bakışlar,
// notlar ve açılış payları "telefondan gelmiş" gibi (birleşik kayıt) yazılır. Kelimeler ekranı sınamaları
// (tst_kelimeler, qml/tst_kelimeler.qml) tarih ve sayıları böylece sabitler.

#include "cekirdek/arama/Katlama.h"
#include "cekirdek/depo/Depo.h"
#include "cekirdek/depo/Hlc.h"
#include "cekirdek/sozluk/KelimeTekrar.h"
#include "cekirdek/sozluk/SozlukBelgeleri.h"

#include <QDate>
#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>
#include <QTime>
#include <QUuid>

#include <optional>

namespace kelam::sinama {

inline const QString TOHUM_CIHAZI = QStringLiteral("t1e5c0ffee0000000000000000000001");
inline const QString TOHUM_KITABI = QStringLiteral("herkul:risale:sozler");

// Yerel saatle öğlen (saat dilimi kaymasında da aynı gün).
inline qint64 gun(int yil, int ay, int g, int saat = 12)
{
    return QDateTime(QDate(yil, ay, g), QTime(saat, 0)).toMSecsSinceEpoch();
}

struct TohumBakis {
    QString cevreMetin;
    QString katliYazilis;
    int bolum = 0, konum = 0;
    qint64 tarih = 0;   // 0: sözcüğün ilkBakis'i
};

struct TohumSozcuk {
    QString tdvId, kubbealtiId, gorunen, tdvBaslik, tdvTanim;
    QString tdvTur = TUR_DOGRUDAN;
    qint64 ilkBakis = 0, sonBakis = 0;
    int tdvAcilis = 0, kubbealtiAcilis = 0;
    QStringList notlar;            // en yenisi önce
    QList<TohumBakis> bakislar;
    bool gizli = false;            // tdv_gizli
    std::optional<TekrarKaydi> tekrar = {};   // kelime kartı

    QString anahtar() const { return sozcukAnahtari(tdvId, kubbealtiId); }
};

// Tohumu depoya yazar; başarıda true. Depo dosyası yoksa kurulur.
inline bool tohumla(const QString& depoYolu, const QList<TohumSozcuk>& sozcukler)
{
    Depo depo(depoYolu);
    if (!depo.ac())
        return false;
    qint64 seq = 0;
    const QString hlc = Hlc::bicim(gun(2026, 1, 1), 0, TOHUM_CIHAZI);
    return depo.islem([&] {
        for (const TohumSozcuk& t : sozcukler) {
            Sozcuk s;
            s.gorunen = t.gorunen;
            s.katliAnahtar = katliAnahtar(t.gorunen);
            s.tdvId = t.tdvId;
            s.kubbealtiId = t.kubbealtiId;
            s.tdvBaslik = t.tdvBaslik;
            s.tdvTanim = t.tdvTanim;
            s.tdvTur = t.tdvId.isEmpty() ? QString() : t.tdvTur;
            s.ilkBakis = t.ilkBakis;
            s.sonBakis = t.sonBakis ? t.sonBakis : t.ilkBakis;
            depo.birlesikYaz(sozluk_ns::SOZCUK, t.anahtar(), s.belge(), hlc, ++seq);
            if (t.tdvAcilis > 0)
                depo.birlesikYaz(sozluk_ns::ACILIS, acilisAnahtariKur(QStringLiteral("tdv"), t.tdvId, TOHUM_CIHAZI),
                                 Acilis{t.tdvAcilis, s.sonBakis}.belge(), hlc, ++seq);
            if (t.kubbealtiAcilis > 0)
                depo.birlesikYaz(sozluk_ns::ACILIS,
                                 acilisAnahtariKur(QStringLiteral("kubbealti"), t.kubbealtiId, TOHUM_CIHAZI),
                                 Acilis{t.kubbealtiAcilis, s.sonBakis}.belge(), hlc, ++seq);
            for (qsizetype i = 0; i < t.notlar.size(); ++i) {
                SozcukNotu n;
                n.anahtar = QUuid::createUuid().toString(QUuid::WithoutBraces);
                n.sozcuk = t.anahtar();
                n.metin = t.notlar.at(i);
                n.olusturma = n.guncelleme = s.sonBakis - i * 60'000;   // ilk verilen en yeni
                depo.birlesikYaz(sozluk_ns::NOT, n.anahtar, n.belge(), hlc, ++seq);
            }
            for (const TohumBakis& tb : t.bakislar) {
                Bakis b;
                b.anahtar = QUuid::createUuid().toString(QUuid::WithoutBraces);
                b.sozcuk = t.anahtar();
                b.kitapId = TOHUM_KITABI;
                b.bolum = tb.bolum;
                b.konum = tb.konum;
                b.cevreMetin = tb.cevreMetin;
                b.tarih = tb.tarih ? tb.tarih : s.ilkBakis;
                b.katliYazilis = tb.katliYazilis;
                depo.birlesikYaz(sozluk_ns::BAKIS, b.anahtar, b.belge(), hlc, ++seq);
            }
            if (t.gizli)
                depo.birlesikYaz(sozluk_ns::GIZLI, t.tdvId, gizliBelgesi(s.sonBakis), hlc, ++seq);
            if (t.tekrar)
                depo.birlesikYaz(sozluk_ns::TEKRAR, t.anahtar(), t.tekrar->belge(), hlc, ++seq);
        }
    });
}

// 3 TDV maddesi (TEFEKKÜR, İHLÂS, HİKMET), 5 sözcük (+ yalnız Kubbealtı'lı "sebat", ilgili TDV'li "zaman").
inline QList<TohumSozcuk> kelimelerTohumu()
{
    TohumSozcuk tefekkur;
    tefekkur.tdvId = QStringLiteral("tefekkur");
    tefekkur.kubbealtiId = QStringLiteral("700001");
    tefekkur.gorunen = QStringLiteral("tefekkür");
    tefekkur.tdvBaslik = QStringLiteral("TEFEKKÜR");
    tefekkur.tdvTanim = QStringLiteral("Bir konu üzerinde derinlemesine düşünme.");
    tefekkur.ilkBakis = gun(2026, 12, 1);
    tefekkur.sonBakis = gun(2026, 12, 1, 13);
    tefekkur.tdvAcilis = 3;
    tefekkur.notlar = {QStringLiteral("Düşünmek ibadettir.")};
    tefekkur.bakislar = {
        {QStringLiteral("bir saat tefekkür bir sene ibadetten hayırlıdır denildi"), QStringLiteral("tefekkür"), 0, 100, gun(2026, 12, 1, 13)},
        {QStringLiteral("çünkü arada kalan zaman tefekkürün zamanıdır, ey insan."), QStringLiteral("tefekkürün"), 0, 50, gun(2026, 12, 1)},
    };

    TohumSozcuk ihlas;
    ihlas.tdvId = QStringLiteral("ihlas");
    ihlas.kubbealtiId = QStringLiteral("694355");
    ihlas.gorunen = QStringLiteral("ihlâs");
    ihlas.tdvBaslik = QStringLiteral("İHLÂS");
    ihlas.tdvTanim = QStringLiteral("Bir işi yalnız rıza için, gösterişsiz yapma.");
    ihlas.ilkBakis = gun(2026, 11, 30);
    ihlas.sonBakis = gun(2026, 11, 30, 14);
    ihlas.tdvAcilis = 5;
    ihlas.bakislar = {{QStringLiteral("ihlâs ile"), QStringLiteral("ihlas")}, {QStringLiteral("ihlâs ile"), QStringLiteral("ihlas")}, {QStringLiteral("ihlâs ile"), QStringLiteral("ihlas")}};

    TohumSozcuk hikmet;
    hikmet.tdvId = QStringLiteral("hikmet");
    hikmet.gorunen = QStringLiteral("hikmet");
    hikmet.tdvBaslik = QStringLiteral("HİKMET");
    hikmet.tdvTanim = QStringLiteral("Görünenin ardındaki sebep ve gaye.");
    hikmet.ilkBakis = gun(2026, 11, 29);
    hikmet.tdvAcilis = 1;
    hikmet.notlar = {QStringLiteral("ikinci not"), QStringLiteral("birinci not")};
    hikmet.bakislar = {{QStringLiteral("hikmet"), QStringLiteral("hikmet")}};

    TohumSozcuk sebat;
    sebat.kubbealtiId = QStringLiteral("800001");
    sebat.gorunen = QStringLiteral("sebat");
    sebat.ilkBakis = gun(2026, 11, 28);

    TohumSozcuk zaman;
    zaman.tdvId = QStringLiteral("zaman");
    zaman.kubbealtiId = QStringLiteral("900001");
    zaman.gorunen = QStringLiteral("zaman");
    zaman.tdvBaslik = QStringLiteral("ZAMAN");
    zaman.tdvTur = TUR_ILGILI;   // açılmamış ilgili madde: TDV listesinde yok
    zaman.ilkBakis = gun(2026, 12, 2);
    zaman.bakislar = {{QStringLiteral("zaman"), QStringLiteral("zaman")}};

    return {tefekkur, ihlas, hikmet, sebat, zaman};
}

// Maddenin içindeki deyim seçilip bakılmış: BAŞ yazılmış, cümlede "baş kaldırmıştı" (telefonla aynı örnek).
inline TohumSozcuk deyimTohumu()
{
    TohumSozcuk bas;
    bas.kubbealtiId = QStringLiteral("739809");
    bas.gorunen = QStringLiteral("BAŞ");
    bas.ilkBakis = gun(2026, 12, 3);
    bas.bakislar = {{QStringLiteral("O yıl bütün kasaba zulme baş kaldırmıştı ve kimse geri dönmedi."), katliAnahtar(QStringLiteral("baş kaldırmıştı"))}};
    return bas;
}

// Tuvaldeki (EkranKelimeler) altı TDV satırı: tanımlar, eklenme 1 Aralık … 26 Kasım 2026, TDV 3/5/1/0/2/0 kez,
// not 1/0/2/0/0/0. Ekran görüntüleri için (Task 9; Task 10'un fikstürü ayrıca kurulur).
inline QList<TohumSozcuk> tuvalTohumu()
{
    struct Satir {
        const char16_t *tdv, *kub, *gorunen, *baslik, *tanim;
        int gun, ay, acilis, notlar;
    };
    const Satir satirlar[] = {
        {u"tefekkur", u"700001", u"tefekkür", u"TEFEKKÜR",
         u"Bir konu üzerinde derinlemesine düşünme, zihni bir şeyin anlamına yöneltme.", 1, 12, 3, 1},
        {u"ihlas", u"694355", u"ihlâs", u"İHLÂS", u"Bir işi yalnız rıza için, gösterişsiz yapma.", 30, 11, 5, 0},
        {u"hikmet", u"700002", u"hikmet", u"HİKMET", u"Görünenin ardındaki sebep ve gaye.", 29, 11, 1, 2},
        {u"sebat", u"700003", u"sebat", u"SEBAT", u"Bir işte kararlılıkla durma.", 28, 11, 0, 0},
        {u"sukut", u"700004", u"sükût", u"SÜKÛT", u"Susma, sessizlik.", 27, 11, 2, 0},
        {u"istigna", u"700005", u"istiğnâ", u"İSTİĞNÂ", u"Kimseye muhtaç olmama hâli.", 26, 11, 0, 0},
    };
    QList<TohumSozcuk> l;
    for (const Satir& s : satirlar) {
        TohumSozcuk t;
        t.tdvId = QString::fromUtf16(s.tdv);
        t.kubbealtiId = QString::fromUtf16(s.kub);
        t.gorunen = QString::fromUtf16(s.gorunen);
        t.tdvBaslik = QString::fromUtf16(s.baslik);
        t.tdvTanim = QString::fromUtf16(s.tanim);
        t.ilkBakis = t.sonBakis = gun(2026, s.ay, s.gun);
        t.tdvAcilis = s.acilis;
        for (int i = 0; i < s.notlar; ++i)
            t.notlar << (i == 0 ? QStringLiteral("Düşünmek kalbin ibadetidir.") : QStringLiteral("İkinci not."));
        l << t;
    }
    l[0].bakislar = {{QStringLiteral("Evet, arada kalan zaman tefekkürün zamanıdır."), QStringLiteral("tefekkürün"),
                      0, 2000}};
    return l;
}

// Sunucudan/eşitlemeden gelen bütün metinlerinde zengin metin etiketi taşıyan tek TDV sözcüğü (düz metin sınaması).
inline const QString ZARARLI_METIN = QStringLiteral("<img src=\"http://127.0.0.1:9/x.png\"><b>x</b>");

inline QList<TohumSozcuk> zararliTohum()
{
    TohumSozcuk t;
    t.tdvId = QStringLiteral("zararli");
    t.kubbealtiId = QStringLiteral("700009");
    t.gorunen = ZARARLI_METIN + QStringLiteral("kelime");
    t.tdvBaslik = ZARARLI_METIN + QStringLiteral("BAŞLIK");
    t.tdvTanim = ZARARLI_METIN + QStringLiteral(" tanım");
    t.ilkBakis = gun(2026, 12, 1);
    t.tdvAcilis = 1;
    t.notlar = {ZARARLI_METIN + QStringLiteral(" not")};
    // Kart alıntısı bakılan kelimenin iki yanından 4 kelime: etiket kelimeden hemen sonra.
    t.bakislar = {{QStringLiteral("kelime ") + ZARARLI_METIN + QStringLiteral(" çevre metin"), QStringLiteral("kelime")}};
    return {t};
}

} // namespace kelam::sinama
