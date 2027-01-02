// Kelime notlarının iki yönlü eşitlenmesi, GERÇEK motor (LocalOnly; Aşama 2 Görev 7). Okur'daki not Kelime sayfasının "Notlarım"
// başlığı altına yazılır; Anytype'ta update_block ile değişen satır `kelime_cek` (notlariEsitle) ile Okur kaydına döner; ikinci
// çekme ve sayfa yazımı hiçbir şey göndermez (etag aynı, Okur'a yazım yok). KELAM_ANYTYPE_MOTORU yoksa QSKIP.

#include <QtTest>

#include "cekirdek/anytype/AnytypeIstemcisi.h"
#include "cekirdek/anytype/KelimeEslemesi.h"
#include "cekirdek/anytype/KelimeYazici.h"
#include "cekirdek/anytype/SayfaAgaci.h"
#include "cekirdek/depo/Hlc.h"

#include <QJsonDocument>
#include <QTemporaryDir>

#include <memory>

using namespace kelam;
using namespace kelam::anytype;
using namespace Qt::StringLiterals;

namespace {

const QString ANAHTAR = u"hakikat"_s;

PlanBlogu pb(const QString& k, const QString& tur, const QString& metin)
{
    return PlanBlogu{k, QJsonObject{{u"type"_s, tur}, {u"text"_s, metin}}};
}

}  // namespace

class TstAnytypeKelimeNotMotor : public QObject {
    Q_OBJECT

    std::unique_ptr<QTemporaryDir> m_dizin;
    std::unique_ptr<AnytypeIstemcisi> m_i;
    QString m_alan;
    // Bellekteki Okur: tek not.
    KelimeNotuHali m_not;
    int m_sayac = 0;
    int m_yazim = 0;
    QHash<QString, QString> m_durum;
    QString m_nesne;   // test_gercek_kelime_notu'nun sayfası (sonraki sınama sürdürür)
    QStringList m_sira;

    static QString motorYolu() { return qEnvironmentVariable("KELAM_ANYTYPE_MOTORU"); }

    bool yeniAlan()
    {
        m_dizin = std::make_unique<QTemporaryDir>();
        m_i = std::make_unique<AnytypeIstemcisi>();
        QString hata, ifade;
        if (!m_i->baslat({motorYolu(), m_dizin->path(), std::chrono::seconds(30)}, &hata)
            || !m_i->hesapOlustur(u"Okur Kelime Not"_s, AgKipi::YalnizYerel, &ifade, &hata)) {
            qWarning() << "motor açılamadı:" << hata;
            return false;
        }
        m_alan = m_i->alanOlustur(u"Kitaplar"_s, &hata);
        if (m_alan.isEmpty()) return false;
        QJsonArray tanimlar;
        for (const QString& a : {u"okur_kelime_anahtari"_s, u"okur_esleme"_s}) {
            if (m_i->ozellikOlustur(m_alan, QJsonObject{{u"key"_s, a}, {u"name"_s, a}, {u"format"_s, u"text"_s}}, &hata).isEmpty()) {
                qWarning() << "ozellikOlustur:" << hata;
                return false;
            }
            tanimlar << QJsonObject{{u"property"_s, a}};
        }
        if (m_i->turOlustur(m_alan,
                   QJsonObject{{u"name"_s, u"Kelime"_s}, {u"plural_name"_s, u"Kelimeler"_s}, {u"api_key"_s, u"okur_kelime"_s},
                       {u"layout"_s, u"basic"_s}, {u"property_definitions"_s, tanimlar}},
                   &hata)
                .isEmpty()) {
            qWarning() << "turOlustur:" << hata;
            return false;
        }
        return true;
    }

    QString damga()
    {
        ++m_sayac;
        return Hlc::bicim(1'765'000'000'000 + m_sayac * 1000, m_sayac, u"bucihaz"_s);
    }

    KelimeNotBaglami notBaglami()
    {
        KelimeNotBaglami b;
        b.oku = [this](const QString& n) -> std::optional<KelimeNotuHali> {
            if (n != u"n1"_s) return std::nullopt;
            return m_not;
        };
        b.yaz = [this](const QString&, const QString& beklenen, const QString& metin) -> std::optional<QString> {
            ++m_yazim;
            if (m_not.silindi || m_not.hlc != beklenen) return std::nullopt;
            m_not = {metin.trimmed(), damga(), false};
            return m_not.hlc;
        };
        b.sil = [this](const QString&, const QString& beklenen) {
            if (m_not.hlc != beklenen) return false;
            m_not = {QString(), damga(), true};
            return true;
        };
        b.durumOku = [this](const QString& a) -> std::optional<QString> {
            if (!m_durum.contains(a)) return std::nullopt;
            return m_durum.value(a);
        };
        b.durumYaz = [this](const QString& a, const QString& d) {
            if (d.isEmpty())
                m_durum.remove(a);
            else
                m_durum.insert(a, d);
        };
        b.yazimIzni = [] { return true; };
        b.cihaz = u"bucihaz"_s;
        b.cihazAdi = u"Masaüstü"_s;
        b.defter.oku = [this](const QString& a) { return m_durum.value(u"defter."_s + a); };
        b.defter.yaz = [this](const QString& a, const QString& d) { m_durum.insert(u"defter."_s + a, d); };
        return b;
    }

    KelimeYazici::Baglam baglam()
    {
        KelimeYazici::Baglam b;
        b.durumOku = [this](const QString& a) -> std::optional<QString> {
            if (!m_durum.contains(a)) return std::nullopt;
            return m_durum.value(a);
        };
        b.durumYaz = [this](const QString& a, const QString& d) {
            if (d.isEmpty())
                m_durum.remove(a);
            else
                m_durum.insert(a, d);
        };
        b.yazimIzni = [] { return true; };
        b.notlar = notBaglami();
        return b;
    }

    QJsonObject okuTam(const QString& id)
    {
        QString hata;
        const auto o = m_i->nesneOku(m_alan, id, &hata);
        if (!o) qWarning() << "nesneOku:" << hata;
        return o.value_or(QJsonObject());
    }

private slots:
    void initTestCase()
    {
        if (motorYolu().isEmpty() || !QFileInfo(motorYolu()).isExecutable())
            QSKIP("KELAM_ANYTYPE_MOTORU yok: motorlu kelime notu sınaması atlandı");
    }

    void cleanupTestCase()
    {
        if (m_i) m_i->kapat();
    }

    void test_gercek_kelime_notu()
    {
        QVERIFY(yeniAlan());
        m_not = {u"birinci satır\nikinci satır"_s, damga(), false};
        KelimeGirdisi g;
        g.anahtar = ANAHTAR;
        g.gorunen = ANAHTAR;
        g.yazilislar = {ANAHTAR};
        g.ilkBakis = 100;
        g.sonBakis = 200;
        KelimeSayfasiPlani p;
        p.ad = ANAHTAR;
        p.okurBloklari << pb(u"bas:tdv"_s, u"heading_3"_s, u"TDV"_s) << pb(u"tdv:t1:tanim"_s, u"paragraph"_s, u"Gerçek olan."_s)
                       << pb(u"bas:notlar"_s, u"heading_3"_s, u"Notlarım"_s) << pb(u"bas:yerler"_s, u"heading_3"_s, u"Geçtiği yerler"_s)
                       << pb(u"yer:b1"_s, u"paragraph"_s, u"Sözler"_s);
        p.notlar = {u"n1"_s};
        p.ozellikler = QJsonObject{{u"name"_s, ANAHTAR}, {u"okur_kelime_anahtari"_s, ANAHTAR}};
        KelimeYazici y(baglam());
        KelimeYazici::Sonuc s;
        QString hata;
        QVERIFY2(y.yaz(*m_i, m_alan, g, p, &s, &hata), qPrintable(hata));
        // Not "Notlarım" ile "Geçtiği yerler" arasında, iki paragraf.
        QJsonObject nesne = nesneGovdesi(okuTam(s.nesne));
        KelimeEslemesi kayit = KelimeEslemesi::coz(nesne.value(u"properties"_s).toObject().value(KelimeEslemesi::OZELLIK).toString());
        const QStringList bloklar = kayit.notlar.value(u"n1"_s).bloklar;
        QCOMPARE(bloklar.size(), 2);
        {
            const Agac a(nesne.value(u"blocks"_s).toArray());
            const int bas = a.bul(kayit.bloklar.value(u"bas:notlar"_s)), son = a.bul(kayit.bloklar.value(u"bas:yerler"_s));
            QVERIFY(bas >= 0 && son > bas);
            QCOMPARE(a.bul(bloklar[0]), bas + 1);
            QCOMPARE(a.bul(bloklar[1]), bas + 2);
            QCOMPARE(a.b[bas + 1].metin, u"birinci satır"_s);
            QCOMPARE(a.b[bas + 1].tur, u"paragraph"_s);
        }
        // Anytype'ta kullanıcı ikinci satırı değiştirir.
        QVERIFY2(m_i->yamala(m_alan, s.nesne,
                     QJsonArray{QJsonObject{{u"op"_s, u"update_block"_s}, {u"id"_s, bloklar[1]},
                         {u"set"_s, QJsonObject{{u"text"_s, u"ikinci satır (Anytype'ta düzeltildi)"_s}}}}},
                     &hata),
            qPrintable(hata));
        const QString onceki = m_not.hlc;
        {
            const auto hedef = SayfaYazici::hedefYap(*m_i, m_alan, s.nesne);
            KelimeNotSonucu ns;
            QVERIFY2(KelimeYazici::notlariEsitle(*hedef, p.notlar, notBaglami(), &ns, &hata), qPrintable(hata));
            QCOMPARE(ns.degisen, QStringList{u"n1"_s});
        }
        QCOMPARE(m_not.metin, u"birinci satır\nikinci satır (Anytype'ta düzeltildi)"_s);
        QVERIFY(m_not.hlc > onceki);
        nesne = nesneGovdesi(okuTam(s.nesne));
        kayit = KelimeEslemesi::coz(nesne.value(u"properties"_s).toObject().value(KelimeEslemesi::OZELLIK).toString());
        QCOMPARE(kayit.notlar.value(u"n1"_s).hlc, m_not.hlc);
        // Yankı yok: çekme de sayfa yazımı da bir şey göndermez.
        const QString etag = okuTam(s.nesne).value(u"etag"_s).toString();
        QVERIFY(!etag.isEmpty());
        const int yazim = m_yazim;
        {
            const auto hedef = SayfaYazici::hedefYap(*m_i, m_alan, s.nesne);
            KelimeNotSonucu ns;
            QVERIFY2(KelimeYazici::notlariEsitle(*hedef, p.notlar, notBaglami(), &ns, &hata), qPrintable(hata));
            QVERIFY(ns.degisen.isEmpty());
        }
        KelimeYazici::Sonuc s2;
        QVERIFY2(y.yaz(*m_i, m_alan, g, p, &s2, &hata), qPrintable(hata));
        QCOMPARE(okuTam(s.nesne).value(u"etag"_s).toString(), etag);
        QCOMPARE(m_yazim, yazim);
        m_nesne = s.nesne;
        m_sira = p.notlar;
    }

    // R3-m3 (tst_anytype_not_motor::test_silme_ve_cop'un kelime eşi): notun blokları Anytype'ta silinir, sayfa çöpe atılır.
    // "is_archived" okunuşta gecikebilir: hemen de sonra da Okur'daki not silinmez (motor çöpteki sayfaya If-Match'li kayıt
    // yazımını reddeder). Çöpten geri alınınca Anytype'taki silme Okur'a geçer.
    void test_silme_ve_cop()
    {
        if (m_nesne.isEmpty()) QSKIP("önceki sınama sayfa kurmadı");
        QString hata;
        QJsonObject nesne = nesneGovdesi(okuTam(m_nesne));
        const QStringList bloklar = KelimeEslemesi::coz(nesne.value(u"properties"_s).toObject().value(KelimeEslemesi::OZELLIK).toString())
                                        .notlar.value(u"n1"_s)
                                        .bloklar;
        QCOMPARE(bloklar.size(), 2);
        QJsonArray sil;
        for (const QString& id : bloklar) sil << QJsonObject{{u"op"_s, u"delete_block"_s}, {u"id"_s, id}};
        QVERIFY2(m_i->yamala(m_alan, m_nesne, sil, &hata), qPrintable(hata));
        const QString metin = m_not.metin;
        const QString yol = u"/v2/spaces/%1/objects/%2"_s.arg(m_alan, m_nesne);
        QVERIFY2(m_i->istek("DELETE", yol, std::nullopt, &hata), qPrintable(hata));
        for (int k = 0; k < 4; ++k) {
            const auto hedef = SayfaYazici::hedefYap(*m_i, m_alan, m_nesne);
            KelimeNotSonucu ns;
            QString h;
            KelimeYazici::notlariEsitle(*hedef, m_sira, notBaglami(), &ns, &h);   // çöp bayrağı görünmeden: yazım reddedilir
            QVERIFY(!m_not.silindi);
            QCOMPARE(m_not.metin, metin);
            QVERIFY(ns.degisen.isEmpty());
            QTest::qWait(500);
        }
        QVERIFY(arsivde(nesneGovdesi(okuTam(m_nesne))));
        QVERIFY2(m_i->istek("POST", yol + u"/restore"_s, QJsonObject(), &hata), qPrintable(hata));
        QVERIFY(QTest::qWaitFor([&] { return !arsivde(nesneGovdesi(okuTam(m_nesne))); }, 10000));
        {
            const auto hedef = SayfaYazici::hedefYap(*m_i, m_alan, m_nesne);
            KelimeNotSonucu ns;
            QVERIFY2(KelimeYazici::notlariEsitle(*hedef, m_sira, notBaglami(), &ns, &hata), qPrintable(hata));
            QCOMPARE(ns.degisen, QStringList{u"n1"_s});
        }
        QVERIFY(m_not.silindi);
        nesne = nesneGovdesi(okuTam(m_nesne));
        QVERIFY(!KelimeEslemesi::coz(nesne.value(u"properties"_s).toObject().value(KelimeEslemesi::OZELLIK).toString())
                     .notlar.contains(u"n1"_s));
    }

    // M-SY I1'in dayanağı: değeri değişmeyen kayıt yazımı da motorda If-Match'ten ve çöp denetiminden geçer. Yalnız yerel tabanda
    // kayıtlı not silinirken kayıt aynı değerle yazılır; çöpteki ya da arada değişmiş sayfa bunu reddetmeli.
    void test_degismeyen_kayit_yazimi_copte_reddedilir()
    {
        if (m_nesne.isEmpty()) QSKIP("önceki sınama sayfa kurmadı");
        const auto hedef = SayfaYazici::hedefYap(*m_i, m_alan, m_nesne);
        const auto etagi = [&] { return okuTam(m_nesne).value(u"etag"_s).toString(); };
        const QString kayit
            = nesneGovdesi(okuTam(m_nesne)).value(u"properties"_s).toObject().value(KelimeEslemesi::OZELLIK).toString();
        QVERIFY(!kayit.isEmpty());
        const auto ayniniYaz = [&](const QString& etag, QString* h) {
            return hedef->yamalaKosullu(
                QJsonArray{QJsonObject{{u"op"_s, u"set_properties"_s}, {u"set"_s, QJsonObject{{KelimeEslemesi::OZELLIK, kayit}}}}},
                etag, h).has_value();
        };
        QString hata;
        const QString eski = etagi();
        QVERIFY2(ayniniYaz(eski, &hata), qPrintable(hata));
        QVERIFY2(m_i->yamala(m_alan, m_nesne,
                     QJsonArray{QJsonObject{{u"op"_s, u"insert_blocks"_s}, {u"position"_s, u"last"_s},
                         {u"blocks"_s, QJsonArray{QJsonObject{{u"type"_s, u"paragraph"_s}, {u"text"_s, u"kullanıcı"_s}}}}}},
                     &hata),
            qPrintable(hata));
        QVERIFY(etagi() != eski);
        QVERIFY(!ayniniYaz(eski, &hata));
        qInfo().noquote() << "eski etag:" << hata;
        const QString yol = u"/v2/spaces/%1/objects/%2"_s.arg(m_alan, m_nesne);
        const QString copOncesi = etagi();   // iş sayfayı çöpten önce okudu, kaydı sonra yazıyor
        QVERIFY2(m_i->istek("DELETE", yol, std::nullopt, &hata), qPrintable(hata));
        QVERIFY(!ayniniYaz(copOncesi, &hata));
        qInfo().noquote() << "çöpten önceki etag:" << hata;
        for (int k = 0; k < 4; ++k) {
            const QJsonObject o = okuTam(m_nesne);
            hata.clear();
            const bool yazildi = ayniniYaz(o.value(u"etag"_s).toString(), &hata);
            qInfo().noquote() << "çöpte" << k << "bayrak" << arsivde(nesneGovdesi(o)) << ":" << hata;
            QVERIFY(!yazildi);
            QTest::qWait(300);
        }
        QVERIFY2(m_i->istek("POST", yol + u"/restore"_s, QJsonObject(), &hata), qPrintable(hata));
        QVERIFY(QTest::qWaitFor([&] { return !arsivde(nesneGovdesi(okuTam(m_nesne))); }, 10000));
        QVERIFY2(ayniniYaz(etagi(), &hata), qPrintable(hata));
    }
};

QTEST_MAIN(TstAnytypeKelimeNotMotor)
#include "tst_anytype_kelime_not_motor.moc"
