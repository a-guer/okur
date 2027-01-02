// Çift sayfa birleştirme, GERÇEK motor (LocalOnly; Aşama 2 Görev 1, R15). A1 yazıcısıyla kitap sayfası; öbür cihazın
// sayfası elle (aynı okur_kitap_kimligi, bir not, bir serbest blok). Birleştirme sonrası arama tek sayfa, fazla çöpte,
// serbest blok sonda etiketli, kitap sayfası yazımı notu bölümüne taşır, ikinci birleştirme hiçbir şey yazmaz. Ayrıca
// insert_blocks ile set_properties'in aynı PATCH'te uygulandığı, birleştirilemeyen sayfanın arşivlenmediği ve önbellekteki
// arşivlenmiş sayfanın kalana yönlendirdiği sınanır. KELAM_ANYTYPE_MOTORU yoksa QSKIP.

#include <QtTest>

#include "cekirdek/Kaynaklar.h"
#include "cekirdek/anytype/AnytypeIstemcisi.h"
#include "cekirdek/anytype/CiftBirlestirici.h"
#include "cekirdek/anytype/EslemeKaydi.h"
#include "cekirdek/anytype/NotBloklari.h"
#include "cekirdek/anytype/SayfaAgaci.h"
#include "cekirdek/anytype/SayfaYazici.h"
#include "cekirdek/depo/Depo.h"
#include "cekirdek/kulliyat/Kulliyat.h"
#include "cekirdek/okuma/OkunanBolumler.h"
#include "yardimci/Varlik.h"

#include <QElapsedTimer>
#include <QJsonDocument>
#include <QTemporaryDir>

#include <memory>

using namespace kelam;
using namespace kelam::anytype;
using namespace Qt::StringLiterals;

namespace {
const QString SOZLER = u"herkul:risale:sozler"_s;
const QString HLC = u"1765000000000-0000-sinama"_s;
const QString N1 = u"11111111-1111-4111-8111-111111111111"_s;
const QString N2 = u"33333333-3333-4333-8333-333333333333"_s;
const QString SERBEST = u"Öbür cihazda yazılan serbest satır"_s;
}  // namespace

class TstAnytypeCiftMotor : public QObject {
    Q_OBJECT

    std::unique_ptr<QTemporaryDir> m_dizin;
    std::unique_ptr<AnytypeIstemcisi> m_i;
    std::unique_ptr<Depo> m_depo;
    std::unique_ptr<Kulliyat> m_kulliyat;
    QString m_alan, m_kalan, m_fazla;
    QHash<QString, QString> m_durum;

    static QString motorYolu() { return qEnvironmentVariable("KELAM_ANYTYPE_MOTORU"); }

    SayfaYazici::Baglam baglam()
    {
        SayfaYazici::Baglam b;
        b.veri = [this](const QString& k, QString* h) { return SayfaYazici::kitapVerisi(*m_depo, *m_kulliyat, k, h); };
        b.durumOku = [this](const QString& a) -> std::optional<QString> {
            if (!m_durum.contains(a)) return std::nullopt;
            return m_durum.value(a);
        };
        b.durumYaz = [this](const QString& a, const QString& d) { m_durum.insert(a, d); };
        b.yazimIzni = [] { return true; };
        b.saat = [] { return qint64(1765000000000); };
        return b;
    }

    QJsonObject oku(const QString& id)
    {
        QString hata;
        const auto o = m_i->nesneOku(m_alan, id, &hata);
        if (!o) qWarning() << "nesneOku:" << hata;
        return o ? nesneGovdesi(*o) : QJsonObject();
    }

    QStringList ara()
    {
        QString hata;
        QStringList l;
        for (const QJsonValue& v : m_i->ara(m_alan, u"okur_kitap"_s, CiftBirlestirici::kitapSuzgeci(SOZLER), &hata))
            l << v.toObject().value(u"id"_s).toString();
        return l;
    }

    // Arama `n` sonuç verene dek (dizin gecikmeli güncellenir) en çok 15 sn.
    bool aramaBekle(int n)
    {
        QElapsedTimer t;
        t.start();
        while (ara().size() != n && t.elapsed() < 15000) QTest::qWait(250);
        return ara().size() == n;
    }

    // Öbür cihazın sayfası: A1 yazıcısıyla (bu cihazın verisi + N2 notu), sonra sonuna serbest satır.
    QString oburCihazSayfasi(const QString& tekrarAnahtari, const QJsonArray& ekBloklar)
    {
        QString hata;
        const QString sayfa = m_i->nesneOlustur(m_alan,
            QJsonObject{{u"type"_s, u"okur_kitap"_s},
                {u"properties"_s, QJsonObject{{u"name"_s, u"Sözler"_s}, {u"okur_kitap_kimligi"_s, SOZLER}}}},
            tekrarAnahtari, &hata);
        if (sayfa.isEmpty()) {
            qWarning() << "nesneOlustur:" << hata;
            return {};
        }
        auto veri = SayfaYazici::kitapVerisi(*m_depo, *m_kulliyat, SOZLER, &hata);
        if (!veri) return {};
        veri->isaretler << n2Isareti();
        veri->notHlc.insert(N2, HLC);
        IcerikKaynagi ic;
        ic.bolum = [&veri](int i) -> const Bolum* { return i >= 0 && i < veri->bolumler.size() ? &veri->bolumler[i] : nullptr; };
        ic.notIcerigi = [&veri](const QString& a) -> std::optional<NotIcerigi> {
            for (const Isaret& i : veri->isaretler)
                if (i.anahtar == a) return NotIcerigi{NotBloklari::duzMetinden(i.notMetni), HLC};
            return std::nullopt;
        };
        ic.simdi = 1765000000000;
        const auto hedef = SayfaYazici::hedefYap(*m_i, m_alan, sayfa);
        const KitapSayfasiPlani plan = planla(veri->kitap, veri->bolumler, veri->okunan, veri->isaretler, veri->yerImleri);
        if (!SayfaYazici::sayfayiYaz(*hedef, plan, ic, [] { return true; }, &hata)) {
            qWarning() << "sayfayiYaz:" << hata;
            return {};
        }
        if (!m_i->bloklariKonumaEkle(m_alan, sayfa, QJsonObject{{u"position"_s, u"last"_s}}, ekBloklar, nullptr, &hata)) {
            qWarning() << "bloklariKonumaEkle:" << hata;
            return {};
        }
        return sayfa;
    }

    Isaret n2Isareti() const
    {
        const auto kitap = m_kulliyat->kitap(SOZLER);
        const Bolum b0 = m_kulliyat->bolum(*kitap, 0);
        Isaret i;
        i.anahtar = N2;
        i.kitap = SOZLER;
        i.bolum = 0;
        i.bas = 0;
        i.son = 12;
        i.secili = b0.metin.mid(0, 12);
        i.notMetni = u"Öbür cihazın notu"_s;
        i.olusturma = 1765000000000;
        return i;
    }

    static QStringList metinler(const QJsonArray& bloklar)
    {
        QStringList l;
        for (const QJsonValue& v : bloklar) l << v.toObject().value(u"text"_s).toString();
        return l;
    }

private slots:
    void initTestCase()
    {
        sinama::kulliyatGerek();
        if (motorYolu().isEmpty()) QSKIP("KELAM_ANYTYPE_MOTORU tanımsız; motorlu çift sayfa testi atlandı");
        m_dizin = std::make_unique<QTemporaryDir>();
        m_i = std::make_unique<AnytypeIstemcisi>();
        QString hata, ifade;
        QVERIFY2(m_i->baslat({motorYolu(), m_dizin->path(), std::chrono::seconds(30)}, &hata), qPrintable(hata));
        QVERIFY2(m_i->hesapOlustur(u"Okur Çift"_s, AgKipi::YalnizYerel, &ifade, &hata).has_value(), qPrintable(hata));
        m_alan = m_i->alanOlustur(u"Kitaplar"_s, &hata);
        QVERIFY2(!m_alan.isEmpty(), qPrintable(hata));
        QJsonArray tanimlar;
        QList<std::pair<QString, QString>> ozellikler{{u"okur_kitap_kimligi"_s, u"Okur kitap kimliği"_s},
            {u"okur_yazar"_s, u"Yazar"_s}};
        for (int p = 0; p < EslemeKaydi::PARCA_SAYISI; ++p)
            ozellikler << std::pair{EslemeKaydi::parcaAnahtari(p), u"Okur eşleme kaydı %1"_s.arg(p)};
        for (const auto& [anahtar, ad] : ozellikler) {
            QVERIFY2(!m_i->ozellikOlustur(m_alan,
                              QJsonObject{{u"key"_s, anahtar}, {u"name"_s, ad}, {u"format"_s, u"text"_s}}, &hata)
                          .isEmpty(),
                qPrintable(hata));
            tanimlar << QJsonObject{{u"property"_s, anahtar}, {u"section"_s, u"hidden"_s}};
        }
        // Okuma özellikleri (Aşama 3): sayfa yazıcı bunları da yazar.
        for (const auto& [anahtar, bicim] : QList<std::pair<QString, QString>>{{u"okur_ilerleme"_s, u"number"_s},
                 {u"okur_baslama"_s, u"date"_s}, {u"okur_son_okuma"_s, u"date"_s}, {u"okur_bitirme"_s, u"date"_s},
                 {u"okur_okuma_sayisi"_s, u"number"_s}, {u"okur_favori"_s, u"checkbox"_s}, {u"okur_not_sayisi"_s, u"number"_s},
                 {u"okur_vurgu_sayisi"_s, u"number"_s}, {u"okur_yer_imi_sayisi"_s, u"number"_s},
                 {u"okur_kelime_sayisi"_s, u"number"_s}})
            QVERIFY2(!m_i->ozellikOlustur(m_alan, QJsonObject{{u"key"_s, anahtar}, {u"name"_s, anahtar}, {u"format"_s, bicim}}, &hata)
                          .isEmpty(),
                qPrintable(hata));
        QVERIFY2(!m_i->turOlustur(m_alan,
                          QJsonObject{{u"name"_s, u"Kitap"_s}, {u"plural_name"_s, u"Kitaplar"_s},
                              {u"api_key"_s, u"okur_kitap"_s}, {u"layout"_s, u"basic"_s},
                              {u"property_definitions"_s, tanimlar}},
                          &hata)
                      .isEmpty(),
            qPrintable(hata));
        // Okur verisi: Sözler 1. Söz okundu, ortasında bir not.
        m_kulliyat = std::make_unique<Kulliyat>(Kaynaklar::herkulKoku());
        m_depo = std::make_unique<Depo>(m_dizin->filePath(u"kelam.sqlite"_s));
        QVERIFY(m_depo->ac());
        const auto kitap = m_kulliyat->kitap(SOZLER);
        QVERIFY(kitap);
        const Bolum b0 = m_kulliyat->bolum(*kitap, 0);
        const int nokta = int(b0.metin.indexOf(u". "_s, b0.metin.size() / 2));
        QVERIFY(nokta > 30);
        Isaret i;
        i.anahtar = N1;
        i.kitap = SOZLER;
        i.bolum = 0;
        i.bas = nokta - 25;
        i.son = nokta - 3;
        i.secili = b0.metin.mid(i.bas, i.son - i.bas);
        i.notMetni = u"Bu cümle üzerine notum"_s;
        i.olusturma = 1765000000000;
        m_depo->yerelYaz(u"not"_s, i.anahtar, i.belge(), HLC);
        m_depo->yerelYaz(okunan_bolum::NS, okunan_bolum::anahtar(SOZLER, 0),
            QJsonObject{{u"bookId"_s, SOZLER}, {u"bolum"_s, 0}, {u"ilk"_s, 1.0}, {u"son"_s, 2.0}}, HLC);
    }

    void cleanupTestCase()
    {
        if (m_i) m_i->kapat();
    }

    void test_gercek_cift_kitap()
    {
        QString hata;
        SayfaYazici yazici(baglam());
        QVERIFY2(yazici.yaz(*m_i, m_alan, SOZLER, &hata), qPrintable(hata));
        m_kalan = yazici.sayfa();
        QTest::qWait(1100);   // created_date saniye çözünürlüklü: öbür sayfa kesin daha yeni
        m_fazla = oburCihazSayfasi(u"cift-fazla"_s, QJsonArray{QJsonObject{{u"type"_s, u"paragraph"_s}, {u"text"_s, SERBEST}}});
        QVERIFY(!m_fazla.isEmpty());
        QVERIFY(aramaBekle(2));

        CiftBirlestirici::Sonuc sonuc;
        QElapsedTimer t;
        t.start();
        QVERIFY2(CiftBirlestirici::kitapBirlestir(*m_i, m_alan, SOZLER, baglam(), &sonuc, &hata), qPrintable(hata));
        qInfo() << "birleştirme:" << t.elapsed() << "ms";
        QCOMPARE(sonuc.kalan, m_kalan);
        QCOMPARE(sonuc.arsivlenen, QStringList{m_fazla});
        QVERIFY(!sonuc.engel && !sonuc.ertele && !sonuc.guncelle);
        QVERIFY(arsivde(oku(m_fazla)));
        QVERIFY(aramaBekle(1));
        QCOMPARE(ara(), QStringList{m_kalan});
        QCOMPARE(m_durum.value(u"anytype.sayfa."_s + SOZLER), m_kalan);
        QVERIFY(m_durum.value(u"anytype.cift."_s + SOZLER).isEmpty());

        QJsonObject kalan = oku(m_kalan);
        QJsonArray bloklar = kalan.value(u"blocks"_s).toArray();
        EslemeKaydi kayit = EslemeKaydi::parcalardan(kalan.value(u"properties"_s).toObject());
        QVERIFY(!kayit.bozuk);
        QVERIFY(kayit.tasinan.isEmpty());
        QCOMPARE(kayit.gerekliSurum(), 1);
        QVERIFY(kayit.notlar.contains(N2));
        QStringList m = metinler(bloklar);
        QCOMPARE(m.count(SERBEST), 1);
        QCOMPARE(m.count(u"Öbür cihazın notu"_s), 1);
        QCOMPARE(m.count(u"Bu cümle üzerine notum"_s), 1);   // aynı not ikilenmedi
        const int serbest = int(m.indexOf(SERBEST));
        QVERIFY2(m.value(serbest - 1).contains(u"Başka bir cihazın sayfasından taşındı"_s), qPrintable(m.value(serbest - 1)));

        // Notu bilen cihazın kitap sayfası yazımı (NotEsitleyici notu Okur'a çekmiş): not bölümünün altında.
        const Isaret n2 = n2Isareti();
        m_depo->yerelYaz(u"not"_s, n2.anahtar, n2.belge(), HLC);
        QVERIFY2(yazici.yaz(*m_i, m_alan, SOZLER, &hata), qPrintable(hata));
        QCOMPARE(yazici.sayfa(), m_kalan);
        kalan = oku(m_kalan);
        kayit = EslemeKaydi::parcalardan(kalan.value(u"properties"_s).toObject());
        bool bolumde = false;
        for (const auto& b : kayit.bolumler) bolumde |= b.k.startsWith(u"0."_s) && b.notlar.contains(N2);
        QVERIFY(bolumde);
        m = metinler(kalan.value(u"blocks"_s).toArray());
        QCOMPARE(m.count(u"Öbür cihazın notu"_s), 1);
        QCOMPARE(m.last(), SERBEST);   // serbest blok sonda kaldı

        // İkinci birleştirme hiçbir şey yazmaz.
        const QJsonObject once = *m_i->nesneOku(m_alan, m_kalan, &hata);
        QVERIFY2(CiftBirlestirici::kitapBirlestir(*m_i, m_alan, SOZLER, baglam(), &sonuc, &hata), qPrintable(hata));
        QVERIFY(sonuc.arsivlenen.isEmpty());
        QCOMPARE(m_i->nesneOku(m_alan, m_kalan, &hata)->value(u"etag"_s).toString(), once.value(u"etag"_s).toString());
    }

    void test_arsivli_onbellek_kalani_bulur()
    {
        // Öbür cihazın önbelleği arşivlenen fazlayı gösteriyor: kitap sayfası yazımı kalana yazar, yeni sayfa açmaz.
        if (m_fazla.isEmpty()) QFAIL("önceki sınama (test_gercek_cift_kitap) gerekli: sınamalar sırayla koşar");
        QString hata;
        m_durum.insert(u"anytype.sayfa."_s + SOZLER, m_fazla);
        m_durum.insert(u"anytype.cift."_s + SOZLER, u"[\"eski\"]"_s);   // tek sayfa kaldı: dolu çift anahtarı boşalır
        SayfaYazici yazici(baglam());
        QVERIFY2(yazici.yaz(*m_i, m_alan, SOZLER, &hata), qPrintable(hata));
        QCOMPARE(yazici.sayfa(), m_kalan);
        QVERIFY(m_durum.value(u"anytype.cift."_s + SOZLER).isEmpty());
        QVERIFY(aramaBekle(1));
        QCOMPARE(m_durum.value(u"anytype.sayfa."_s + SOZLER), m_kalan);
    }

    void test_parti_ve_imlec_ayni_patchte()
    {
        // insert_blocks ile set_properties aynı PATCH'te atomik: ikisi birden uygulanır, created_blocks döner.
        if (m_kalan.isEmpty()) QFAIL("önceki sınama (test_gercek_cift_kitap) gerekli: sınamalar sırayla koşar");
        QString hata;
        const auto o = m_i->nesneOku(m_alan, m_kalan, &hata);
        QVERIFY2(o, qPrintable(hata));
        const QJsonObject ozellikler = nesneGovdesi(*o).value(u"properties"_s).toObject();
        EslemeKaydi k = EslemeKaydi::parcalardan(ozellikler);
        k.tasinan.insert(u"sinama-fazla"_s, {{u"sinama-blok"_s, u"0123456789ab"_s}});
        const QJsonArray islemler{
            QJsonObject{{u"op"_s, u"insert_blocks"_s}, {u"position"_s, u"last"_s},
                {u"blocks"_s, QJsonArray{QJsonObject{{u"type"_s, u"paragraph"_s}, {u"text"_s, u"imleç sınaması"_s}}}}},
            QJsonObject{{u"op"_s, u"set_properties"_s}, {u"set"_s, k.degisenParcalar(ozellikler)}}};
        const auto y = m_i->yamala(m_alan, m_kalan, islemler, &hata, o->value(u"etag"_s).toString());
        QVERIFY2(y, qPrintable(hata));
        const QString yeni = y->value(u"created_blocks"_s).toObject().value(u"ops[0].blocks[0]"_s).toString();
        QVERIFY2(!yeni.isEmpty(), QJsonDocument(*y).toJson(QJsonDocument::Compact).constData());
        const QJsonObject sonra = oku(m_kalan);
        const EslemeKaydi k2 = EslemeKaydi::parcalardan(sonra.value(u"properties"_s).toObject());
        QCOMPARE(k2.tasinan.value(u"sinama-fazla"_s).keys(), QStringList{u"sinama-blok"_s});
        QCOMPARE(k2.gerekliSurum(), 2);
        QVERIFY(metinler(sonra.value(u"blocks"_s).toArray()).contains(u"imleç sınaması"_s));
        // Temizlik: blok ve imleç birlikte gider (kayıt Aşama 1 biçimine döner).
        k.tasinan.clear();
        QVERIFY2(m_i->yamala(m_alan, m_kalan,
                     QJsonArray{QJsonObject{{u"op"_s, u"delete_block"_s}, {u"id"_s, yeni}},
                         QJsonObject{{u"op"_s, u"set_properties"_s},
                             {u"set"_s, k.degisenParcalar(sonra.value(u"properties"_s).toObject())}}},
                     &hata),
            qPrintable(hata));
        QCOMPARE(EslemeKaydi::parcalardan(oku(m_kalan).value(u"properties"_s).toObject()).gerekliSurum(), 1);

        // m6: atomikliğin olumsuz yönü: ikinci işlemi geçersiz PATCH'in insert_blocks'u da uygulanmaz.
        const QJsonObject once = oku(m_kalan);
        const auto red = m_i->yamala(m_alan, m_kalan,
            QJsonArray{QJsonObject{{u"op"_s, u"insert_blocks"_s}, {u"position"_s, u"last"_s},
                           {u"blocks"_s, QJsonArray{QJsonObject{{u"type"_s, u"paragraph"_s}, {u"text"_s, u"uygulanmamalı"_s}}}}},
                QJsonObject{{u"op"_s, u"set_properties"_s}, {u"set"_s, QJsonObject{{u"okur_olmayan_ozellik_xyz"_s, u"x"_s}}}}},
            &hata, once.value(u"etag"_s).toString());
        QVERIFY2(!red, "geçersiz özellikli PATCH kabul edildi");
        qInfo() << "geçersiz PATCH reddi:" << hata;
        const QJsonObject sonra2 = oku(m_kalan);
        QVERIFY(!metinler(sonra2.value(u"blocks"_s).toArray()).contains(u"uygulanmamalı"_s));
        QCOMPARE(sonra2.value(u"blocks"_s).toArray().size(), once.value(u"blocks"_s).toArray().size());
    }

    void test_cift_birlestirilemez()
    {
        // Fazlada tablo (yük olarak yeniden yazılamaz): hiçbir şey taşınmaz, arşiv yok, engel yazılır.
        if (m_kalan.isEmpty()) QFAIL("önceki sınama (test_gercek_cift_kitap) gerekli: sınamalar sırayla koşar");
        QString hata;
        const QJsonObject tablo{{u"type"_s, u"table"_s}, {u"columns"_s, QJsonArray{QJsonObject{}, QJsonObject{}}},
            {u"rows"_s, QJsonArray{QJsonObject{{u"cells"_s, QJsonArray{u"a"_s, u"b"_s}}}}}};
        const QString fazla = oburCihazSayfasi(u"cift-tablo"_s, QJsonArray{tablo});
        QVERIFY(!fazla.isEmpty());
        QVERIFY(aramaBekle(2));
        const QString onceEtag = m_i->nesneOku(m_alan, m_kalan, &hata)->value(u"etag"_s).toString();
        CiftBirlestirici::Sonuc sonuc;
        QVERIFY2(CiftBirlestirici::kitapBirlestir(*m_i, m_alan, SOZLER, baglam(), &sonuc, &hata), qPrintable(hata));
        QVERIFY(sonuc.engel);
        QCOMPARE(sonuc.engelFazlalar, QStringList{fazla});
        qInfo().noquote() << "engel nedeni:" << sonuc.engelNedeni;
        QVERIFY(!arsivde(oku(fazla)));
        QCOMPARE(m_i->nesneOku(m_alan, m_kalan, &hata)->value(u"etag"_s).toString(), onceEtag);
        const QJsonObject engel = QJsonDocument::fromJson(m_durum.value(u"anytype.cift."_s + SOZLER + u".engel"_s).toUtf8()).object();
        QCOMPARE(engel.value(u"f"_s).toArray(), QJsonArray{fazla});
        QCOMPARE(engel.value(u"n"_s).toString(), sonuc.engelNedeni);
        QCOMPARE(engel.value(u"s"_s).toInt(), EslemeKaydi::SURUM);
        QVERIFY(engel.value(u"z"_s).toDouble() > 0);
        QCOMPARE(engel.value(u"fn"_s).toObject().value(fazla).toString(), sonuc.engelNedeni);
        QCOMPARE(QJsonDocument::fromJson(m_durum.value(u"anytype.cift."_s + SOZLER).toUtf8()).array(), QJsonArray{fazla});
        // Tarama aynı küme için iş eklemez, uyarı verir.
        const CiftTaramasi tarama = CiftBirlestirici::tara({{u"anytype.cift."_s + SOZLER, m_durum.value(u"anytype.cift."_s + SOZLER)},
            {u"anytype.cift."_s + SOZLER + u".engel"_s, m_durum.value(u"anytype.cift."_s + SOZLER + u".engel"_s)}},
            qint64(engel.value(u"z"_s).toDouble()) + 1000);   // engelin yazıldığı saatten (bağlamın saati) bir saniye sonra
        QVERIFY(tarama.isler.isEmpty());
        QCOMPARE(tarama.uyarilar.size(), 1);
    }
};

QTEST_GUILESS_MAIN(TstAnytypeCiftMotor)
#include "tst_anytype_cift_motor.moc"
