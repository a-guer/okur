// Kelime sayfası yazıcı, GERÇEK motor (LocalOnly; Aşama 2 Görev 5). Bakış tohumundan (SozlukTohumu → SozlukOzeti →
// KelimeDizini → kelimePlani) Kelime sayfası yazılır: sayfa Lügat'ta, özellikler ve Okur blokları doğru, ikinci yazım hiçbir şey
// göndermez (etag aynı). İki cihazın açtığı iki Kelime sayfası birleşir: tek sayfa kalır, öbür cihazın kullanıcı bloğu kalanda
// etiketli, Lügat'ta tek üye, fazla arşivde. Kullanıcının arşivlediği sayfa yeniden açılmaz; yeni bakışta yeni sayfa açılır.
// Her sınama kendi alanında. KELAM_ANYTYPE_MOTORU yoksa QSKIP.

#include <QtTest>

#include "cekirdek/anytype/AnytypeIstemcisi.h"
#include "cekirdek/anytype/CiftBirlestirici.h"
#include "cekirdek/anytype/KelimeDizini.h"
#include "cekirdek/anytype/KelimeEslemesi.h"
#include "cekirdek/anytype/KelimeSayfasiPlani.h"
#include "cekirdek/anytype/KelimeYazici.h"
#include "cekirdek/anytype/LugatKoleksiyonu.h"
#include "cekirdek/anytype/SayfaAgaci.h"
#include "cekirdek/depo/Depo.h"
#include "cekirdek/sozluk/SozlukOzeti.h"
#include "yardimci/SozlukTohumu.h"

#include <QElapsedTimer>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QTimeZone>

#include <memory>

using namespace kelam;
using namespace kelam::anytype;
using namespace Qt::StringLiterals;

namespace {

const QString ANAHTAR = u"hakikat"_s;
const QString SERBEST = u"Öbür cihazda yazılan satır"_s;
QString kodla(const QString& s) { return QString::fromLatin1(QUrl::toPercentEncoding(s)); }

}  // namespace

class TstAnytypeKelimeMotor : public QObject {
    Q_OBJECT

    std::unique_ptr<QTemporaryDir> m_dizin;
    std::unique_ptr<AnytypeIstemcisi> m_i;
    std::unique_ptr<Depo> m_depo;
    QString m_alan, m_lugat;
    int m_alanSayisi = 0;

    static QString motorYolu() { return qEnvironmentVariable("KELAM_ANYTYPE_MOTORU"); }

    bool motoruAc()
    {
        if (m_i) return true;
        m_dizin = std::make_unique<QTemporaryDir>();
        m_i = std::make_unique<AnytypeIstemcisi>();
        QString hata, ifade;
        if (!m_i->baslat({motorYolu(), m_dizin->path(), std::chrono::seconds(30)}, &hata)
            || !m_i->hesapOlustur(u"Okur Kelime"_s, AgKipi::YalnizYerel, &ifade, &hata)) {
            qWarning() << "motor açılamadı:" << hata;
            return false;
        }
        return true;
    }

    // Yeni "Kitaplar" alanı, Okur'un kelime şeması (servisin açtığının aynısı), bakış tohumlu Depo ve Lügat.
    bool yeniAlan()
    {
        if (!motoruAc()) return false;
        QString hata;
        m_alan = m_i->alanOlustur(u"Kitaplar"_s, &hata);
        if (m_alan.isEmpty()) return false;
        QJsonArray tanimlar;
        for (const auto& [anahtar, bicim] : {std::pair{u"okur_kelime_anahtari"_s, u"text"_s}, {u"okur_esleme"_s, u"text"_s},
                 {u"okur_tdv_listesi"_s, u"checkbox"_s}, {u"okur_favori"_s, u"checkbox"_s}, {u"okur_ilk_bakis"_s, u"date"_s},
                 {u"okur_son_bakis"_s, u"date"_s}, {u"okur_bakis_sayisi"_s, u"number"_s}, {u"okur_lugat"_s, u"checkbox"_s},
                 {u"okur_lugat_kurulum"_s, u"number"_s}}) {
            if (m_i->ozellikOlustur(m_alan, QJsonObject{{u"key"_s, anahtar}, {u"name"_s, anahtar}, {u"format"_s, bicim}}, &hata)
                    .isEmpty()) {
                qWarning() << "ozellikOlustur:" << hata;
                return false;
            }
            if (!anahtar.startsWith(u"okur_lugat"_s)) tanimlar << QJsonObject{{u"property"_s, anahtar}};
        }
        if (m_i->turOlustur(m_alan,
                   QJsonObject{{u"name"_s, u"Kelime"_s}, {u"plural_name"_s, u"Kelimeler"_s}, {u"api_key"_s, u"okur_kelime"_s},
                       {u"layout"_s, u"basic"_s}, {u"property_definitions"_s, tanimlar}},
                   &hata)
                .isEmpty()) {
            qWarning() << "turOlustur:" << hata;
            return false;
        }
        const QString yol = m_dizin->filePath(u"kelam-%1.sqlite"_s.arg(++m_alanSayisi));
        sinama::TohumSozcuk s;
        s.tdvId = ANAHTAR;
        s.gorunen = ANAHTAR;
        s.tdvBaslik = u"Hakikat"_s;
        s.tdvTanim = u"Gerçek olan, doğru."_s;
        s.ilkBakis = sinama::gun(2026, 12, 1);
        s.sonBakis = sinama::gun(2026, 12, 14);
        s.bakislar = {sinama::TohumBakis{u"bu hakikat ki"_s, ANAHTAR, 0, 0, sinama::gun(2026, 12, 1)},
            sinama::TohumBakis{u"hakikatin sırrı"_s, u"hakikatin"_s, 1, 0, sinama::gun(2026, 12, 14)}};
        if (!sinama::tohumla(yol, {s})) return false;
        m_depo = std::make_unique<Depo>(yol);
        if (!m_depo->ac()) return false;
        QStringList fazlalar;
        m_lugat = LugatKoleksiyonu::hazirla(*m_i, m_alan, *m_depo, &fazlalar, &hata);
        if (m_lugat.isEmpty()) qWarning() << "Lügat:" << hata;
        return !m_lugat.isEmpty();
    }

    struct Kelime {
        KelimeGirdisi girdi;
        KelimeSayfasiPlani plan;
    };
    Kelime kelime()
    {
        const SozlukOzeti oz = SozlukOzeti::kur(*m_depo);
        const auto g = KelimeDizini::tekGirdi(oz, ANAHTAR, [](const QString&) { return QString(); });
        if (!g) return {};
        const AnlamKaynagi anlamlar = [](const QString& y) -> QList<AnlamSayisi> {
            QList<AnlamSayisi> l;
            if (y == ANAHTAR) l << AnlamSayisi{u"doğruluk"_s, 3} << AnlamSayisi{u"gerçeklik"_s, 1};
            return l;
        };
        const auto yer = [](const Bakis& b) {
            return yerEtiketi(u"Sözler"_s, u"Birinci Söz"_s, 12, b.cevreMetin, b.tarih, QTimeZone(QTimeZone::UTC));
        };
        return Kelime{*g, kelimePlani(*g, anlamlar, {}, yer)};
    }

    KelimeYazici::Baglam baglam(Depo* depo = nullptr)
    {
        if (!depo) depo = m_depo.get();
        KelimeYazici::Baglam b;
        b.durumOku = [depo](const QString& a) { return depo->durum(a); };
        b.durumYaz = [depo](const QString& a, const QString& d) {
            if (d.isEmpty())
                depo->durumSil(a);
            else
                depo->durumYaz(a, d);
        };
        b.yazimIzni = [] { return true; };
        b.saat = [] { return qint64(1765000000000); };
        b.lugat = m_lugat;
        return b;
    }

    QJsonObject okuTam(const QString& id)
    {
        QString hata;
        const auto o = m_i->nesneOku(m_alan, id, &hata);
        if (!o) qWarning() << "nesneOku:" << hata;
        return o.value_or(QJsonObject());
    }
    QJsonObject oku(const QString& id) { return nesneGovdesi(okuTam(id)); }

    QStringList ara()
    {
        QString hata;
        QStringList l;
        for (const QJsonValue& v : m_i->ara(m_alan, u"okur_kelime"_s, KelimeYazici::suzgec(ANAHTAR), &hata))
            l << v.toObject().value(u"id"_s).toString();
        return l;
    }
    bool aramaBekle(int n)
    {
        QElapsedTimer t;
        t.start();
        while (ara().size() != n && t.elapsed() < 15000) QTest::qWait(250);
        return ara().size() == n;
    }

    QStringList metinler(const QString& id)
    {
        QStringList l;
        for (const QJsonValue& v : oku(id).value(u"blocks"_s).toArray()) {
            const QString t = v.toObject().value(u"text"_s).toString();
            if (!t.isEmpty()) l << t;
        }
        return l;
    }

    // Okur bloklarının sayfadaki sırası ve türleri planınkiyle aynı mı (metin motorca kanonikleşebilir: imza harf/rakamla).
    static QString harfler(QString m)
    {
        static const QRegularExpression etiket(u"<[^>]*>"_s);
        m.remove(etiket);
        QString s;
        for (const QChar c : std::as_const(m))
            if (c.isLetterOrNumber()) s += c.toLower();
        return s;
    }

private slots:
    void initTestCase()
    {
        if (motorYolu().isEmpty() || !QFileInfo(motorYolu()).isExecutable())
            QSKIP("KELAM_ANYTYPE_MOTORU yok: motorlu kelime sınamaları atlandı");
    }

    void cleanupTestCase()
    {
        if (m_i) m_i->kapat();
    }

    void test_gercek_kelime_sayfasi()
    {
        QVERIFY(yeniAlan());
        const Kelime k = kelime();
        QVERIFY(!k.girdi.anahtar.isEmpty());
        QCOMPARE(k.girdi.yazilislar, (QSet<QString>{ANAHTAR, u"hakikatin"_s}));
        KelimeYazici y(baglam());
        KelimeYazici::Sonuc s;
        QString hata;
        QVERIFY2(y.yaz(*m_i, m_alan, k.girdi, k.plan, &s, &hata), qPrintable(hata));
        QVERIFY(!s.nesne.isEmpty());
        QVERIFY(s.baglantiDegisti);
        QCOMPARE(m_depo->durum(KelimeYazici::durumAnahtari(ANAHTAR)).value_or(QString()), s.nesne);
        // Sayfa Lügat'ta.
        QVERIFY(LugatKoleksiyonu::uyeler(oku(m_lugat)).contains(s.nesne));
        // Okur blokları plan sırasıyla; kayıt hepsini tanıyor.
        const QJsonObject nesne = oku(s.nesne);
        const QJsonObject oz = nesne.value(u"properties"_s).toObject();
        const KelimeEslemesi kayit = KelimeEslemesi::coz(oz.value(KelimeEslemesi::OZELLIK).toString());
        QVERIFY(!kayit.bozuk);
        QVERIFY(kayit.lugat);
        QCOMPARE(kayit.yazilislar, (QStringList{ANAHTAR, u"hakikatin"_s}));
        const Agac agac(nesne.value(u"blocks"_s).toArray());
        int onceki = -1;
        for (const PlanBlogu& b : k.plan.okurBloklari) {
            const int i = agac.bul(kayit.bloklar.value(b.k));
            QVERIFY2(i > onceki, qPrintable(b.k));
            QCOMPARE(agac.b[i].tur, b.blok.value(u"type"_s).toString());
            QCOMPARE(harfler(agac.b[i].metin), harfler(b.blok.value(u"text"_s).toString()));
            onceki = i;
        }
        // Özellikler (motorun okuduğu biçimle).
        qInfo().noquote() << "motorun okuduğu özellikler:" << QJsonDocument(oz).toJson(QJsonDocument::Compact);
        QCOMPARE(oz.value(u"name"_s).toString(), ANAHTAR);
        QCOMPARE(oz.value(u"okur_kelime_anahtari"_s).toString(), ANAHTAR);
        QCOMPARE(oz.value(u"okur_bakis_sayisi"_s).toDouble(), 2.0);
        QCOMPARE(tarihOzelligi(nesne, u"okur_son_bakis"_s).value_or(0) / 1000, sinama::gun(2026, 12, 14) / 1000);
        QCOMPARE(tarihOzelligi(nesne, u"okur_ilk_bakis"_s).value_or(0) / 1000, sinama::gun(2026, 12, 1) / 1000);
        QVERIFY(kayit.elle.isEmpty());
        // İkinci iş hiçbir şey göndermez: sayfa da Lügat da değişmez.
        const QString etag = okuTam(s.nesne).value(u"etag"_s).toString();
        const QString lugatEtag = okuTam(m_lugat).value(u"etag"_s).toString();
        QVERIFY(!etag.isEmpty());
        KelimeYazici::Sonuc s2;
        QVERIFY2(y.yaz(*m_i, m_alan, k.girdi, k.plan, &s2, &hata), qPrintable(hata));
        QCOMPARE(s2.nesne, s.nesne);
        QVERIFY(!s2.baglantiDegisti);
        QCOMPARE(okuTam(s.nesne).value(u"etag"_s).toString(), etag);
        QCOMPARE(okuTam(m_lugat).value(u"etag"_s).toString(), lugatEtag);
        QVERIFY(aramaBekle(1));
        // Yerel durumu boş ikinci istemci (aynı girdi): sayfayı aramayla bulur, hiçbir şey yazmaz (belirleyicilik).
        Depo ikinci(m_dizin->filePath(u"ikinci-%1.sqlite"_s.arg(m_alanSayisi)));
        QVERIFY(ikinci.ac());
        KelimeYazici y2(baglam(&ikinci));
        KelimeYazici::Sonuc s3;
        QVERIFY2(y2.yaz(*m_i, m_alan, k.girdi, k.plan, &s3, &hata), qPrintable(hata));
        QCOMPARE(s3.nesne, s.nesne);
        QCOMPARE(okuTam(s.nesne).value(u"etag"_s).toString(), etag);
        QCOMPARE(okuTam(m_lugat).value(u"etag"_s).toString(), lugatEtag);
    }

    void test_cift_kelime_birlesir()
    {
        QVERIFY(yeniAlan());
        const Kelime k = kelime();
        KelimeYazici y(baglam());
        KelimeYazici::Sonuc s;
        QString hata;
        QVERIFY2(y.yaz(*m_i, m_alan, k.girdi, k.plan, &s, &hata), qPrintable(hata));
        // Öbür cihazın sayfası: aynı anahtar, kendi kaydıyla yazılmış, Lügat'ta.
        const QString obur = m_i->nesneOlustur(m_alan,
            QJsonObject{{u"type"_s, u"okur_kelime"_s},
                {u"properties"_s, QJsonObject{{u"name"_s, ANAHTAR}, {u"okur_kelime_anahtari"_s, ANAHTAR}}}},
            u"okur-kelime:"_s + kodla(ANAHTAR) + u":obur"_s, &hata);
        QVERIFY2(!obur.isEmpty(), qPrintable(hata));
        {
            const auto hedef = SayfaYazici::hedefYap(*m_i, m_alan, obur);
            KelimeYazici::SayfaGirdisi g;
            g.yazilislar = k.girdi.yazilislar;
            g.lugataEkle = [&] { return LugatKoleksiyonu::ekle(*m_i, m_alan, m_lugat, {obur}, &hata); };
            KelimeYazici::Sonuc so;
            QVERIFY2(KelimeYazici::sayfayiYaz(*hedef, k.plan, g, {}, &so, &hata), qPrintable(hata));
        }
        QVERIFY(aramaBekle(2));
        const auto secim = CiftBirlestirici::secOkuyarak(*m_i, m_alan,
            QJsonArray{QJsonObject{{u"id"_s, s.nesne}}, QJsonObject{{u"id"_s, obur}}}, &hata);
        QVERIFY2(secim, qPrintable(hata));
        const QString kalan = secim->kalan, fazla = secim->fazlalar.value(0);
        QVERIFY(!fazla.isEmpty());
        QVERIFY(m_i->bloklariKonumaEkle(m_alan, fazla, QJsonObject{{u"position"_s, u"last"_s}},
            QJsonArray{QJsonObject{{u"type"_s, u"paragraph"_s}, {u"text"_s, SERBEST}}}, nullptr, &hata));
        QCOMPARE(LugatKoleksiyonu::uyeler(oku(m_lugat)).size(), 2);
        // Kelime yazımı çifti kaydeder; birleştirme işi onu birleştirir.
        QVERIFY2(y.yaz(*m_i, m_alan, k.girdi, k.plan, &s, &hata), qPrintable(hata));
        QCOMPARE(s.nesne, kalan);
        QCOMPARE(m_depo->durum(KelimeYazici::ciftAnahtari(ANAHTAR)).value_or(QString()), u"[\"%1\"]"_s.arg(fazla));
        CiftBirlestirici::Sonuc sonuc;
        QVERIFY2(CiftBirlestirici::kelimeBirlestir(*m_i, m_alan, ANAHTAR, baglam(), &sonuc, &hata), qPrintable(hata));
        QCOMPARE(sonuc.arsivlenen, QStringList{fazla});
        QVERIFY(!sonuc.engel);
        QVERIFY(arsivde(oku(fazla)));
        QCOMPARE(LugatKoleksiyonu::uyeler(oku(m_lugat)), QStringList{kalan});   // Lügat'ta tek üye
        QVERIFY(!m_depo->durum(KelimeYazici::ciftAnahtari(ANAHTAR)).has_value()
            || m_depo->durum(KelimeYazici::ciftAnahtari(ANAHTAR))->isEmpty());
        QCOMPARE(m_depo->durum(KelimeYazici::durumAnahtari(ANAHTAR)).value_or(QString()), kalan);
        // Kullanıcı bloğu kalanda, etiketin ardında; fazlanın Okur blokları kopyalanmadı.
        const QStringList m = metinler(kalan);
        const qsizetype serbest = m.indexOf(SERBEST);
        QVERIFY2(serbest > 0, qPrintable(m.join(u" | "_s)));
        QVERIFY(m.at(serbest - 1).contains(u"Başka bir cihazın sayfasından taşındı"_s));
        QCOMPARE(m.count(SERBEST), 1);
        QCOMPARE(int(m.size()), int(k.plan.okurBloklari.size()) + 2);
        // Ardından kelime yazımı (servis kelime_sayfasi ekler): kalan sayfa, tek sayfa, kullanıcı bloğu yerinde.
        QVERIFY(aramaBekle(1));
        QVERIFY2(y.yaz(*m_i, m_alan, k.girdi, k.plan, &s, &hata), qPrintable(hata));
        QCOMPARE(s.nesne, kalan);
        QCOMPARE(metinler(kalan).count(SERBEST), 1);
        // İkinci birleştirme hiçbir şey yazmaz.
        const QString etag = okuTam(kalan).value(u"etag"_s).toString();
        QVERIFY2(CiftBirlestirici::kelimeBirlestir(*m_i, m_alan, ANAHTAR, baglam(), &sonuc, &hata), qPrintable(hata));
        QVERIFY(sonuc.arsivlenen.isEmpty());
        QCOMPARE(okuTam(kalan).value(u"etag"_s).toString(), etag);
    }

    void test_arsivlenen_sayfa_yeniden_olusmaz()
    {
        QVERIFY(yeniAlan());
        Kelime k = kelime();
        KelimeYazici y(baglam());
        KelimeYazici::Sonuc s;
        QString hata;
        QVERIFY2(y.yaz(*m_i, m_alan, k.girdi, k.plan, &s, &hata), qPrintable(hata));
        const QString ilk = s.nesne;
        QVERIFY(aramaBekle(1));
        // Kullanıcı sayfayı Anytype'ta arşivler.
        QVERIFY2(m_i->istek("DELETE", u"/v2/spaces/%1/objects/%2"_s.arg(kodla(m_alan), kodla(ilk)), std::nullopt, &hata),
            qPrintable(hata));
        QVERIFY(aramaBekle(0));
        QVERIFY2(y.yaz(*m_i, m_alan, k.girdi, k.plan, &s, &hata), qPrintable(hata));
        QVERIFY(s.arsivde);
        QVERIFY(s.nesne.isEmpty());
        QCOMPARE(m_depo->durum(KelimeYazici::durumAnahtari(ANAHTAR) + u".arsiv"_s).value_or(QString()),
            QString::number(k.girdi.sonBakis));
        QVERIFY2(y.yaz(*m_i, m_alan, k.girdi, k.plan, &s, &hata), qPrintable(hata));
        QVERIFY(s.arsivde);
        QVERIFY(ara().isEmpty());
        QVERIFY(arsivde(oku(ilk)));
        // Yeni bakış: yeni sayfa (eski kimlikli Idempotency-Key: arşivdeki eski yanıt dönmez).
        k.girdi.sonBakis += 60'000;
        QVERIFY2(y.yaz(*m_i, m_alan, k.girdi, k.plan, &s, &hata), qPrintable(hata));
        QVERIFY(!s.arsivde);
        QVERIFY(!s.nesne.isEmpty());
        QVERIFY(s.nesne != ilk);
        QVERIFY(!arsivde(oku(s.nesne)));
        QCOMPARE(m_depo->durum(KelimeYazici::durumAnahtari(ANAHTAR)).value_or(QString()), s.nesne);
        QVERIFY(!m_depo->durum(KelimeYazici::durumAnahtari(ANAHTAR) + u".arsiv"_s).has_value());
        QVERIFY(aramaBekle(1));
        QVERIFY(LugatKoleksiyonu::uyeler(oku(m_lugat)).contains(s.nesne));
    }
};

QTEST_GUILESS_MAIN(TstAnytypeKelimeMotor)
#include "tst_anytype_kelime_motor.moc"
