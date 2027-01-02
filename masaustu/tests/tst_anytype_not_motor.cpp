// Not eşitlemesi (Task 6), GERÇEK motor (LocalOnly): bütün biçimler yazılıp aynen okunuyor, Anytype'ta değişen not Okur'a
// geliyor ve yankılanmıyor, çakışmada eski sürüm bloğu, If-Match, silme ve çöpteki sayfa. KELAM_ANYTYPE_MOTORU yoksa QSKIP.
// Kuyruk işleri (kitap_cek, not_yaz) uçtan uca: tst_anytype_servis.

#include <QtTest>

#include "cekirdek/anytype/AnytypeIstemcisi.h"
#include "cekirdek/anytype/NotBloklari.h"
#include "cekirdek/anytype/NotEsitleyici.h"
#include "cekirdek/anytype/SayfaAgaci.h"
#include "cekirdek/depo/Depo.h"
#include "cekirdek/depo/Hlc.h"

#include <QRandomGenerator>
#include <QTemporaryDir>

#include <memory>
#include <utility>

using namespace kelam;
using namespace kelam::anytype;
using namespace Qt::StringLiterals;

namespace {
const QString N1 = u"11111111-1111-4111-8111-111111111111"_s;
}

class TstAnytypeNotMotor : public QObject {
    Q_OBJECT

    std::unique_ptr<QTemporaryDir> m_dizin;
    std::unique_ptr<AnytypeIstemcisi> m_i;
    std::unique_ptr<Depo> m_depo;
    std::unique_ptr<Hlc> m_hlc;
    QString m_alan, m_sayfa;
    QHash<QString, QString> m_defter;
    NotEsitleyici::Sonuc m_sonuc;
    QString m_hata;

    QJsonObject oku()
    {
        const auto o = m_i->nesneOku(m_alan, m_sayfa, &m_hata);
        return o ? nesneGovdesi(*o) : QJsonObject();
    }
    QStringList duzen()
    {
        QStringList s;
        for (const QJsonValue& v : oku().value(u"blocks"_s).toArray()) {
            const QJsonObject o = v.toObject();
            s << u"%1|%2|%3"_s.arg(o.value(u"indent"_s).toInt()).arg(o.value(u"type"_s).toString(), o.value(u"text"_s).toString());
        }
        return s;
    }
    EslemeKaydi kayit() { return EslemeKaydi::parcalardan(oku().value(u"properties"_s).toObject()); }
    QString notMetni() const
    {
        const auto k = m_depo->kayit(isaret_ns::NOT, N1);
        return k && k->doc ? k->doc->value(u"note"_s).toString() : u"<silinmiş>"_s;
    }
    QString okurdaYaz(const QString& metin)
    {
        Isaret i;
        i.anahtar = N1;
        i.kitap = u"k"_s;
        i.notMetni = metin;
        const QString d = m_hlc->damga();
        m_depo->yerelYaz(isaret_ns::NOT, N1, i.belge(), d);
        return d;
    }
    bool esitle(const std::optional<NotEsitleyici::Duzenleme>& d = {})
    {
        NotEsitleyici::Baglam b = NotEsitleyici::depoBaglami(*m_depo, *m_hlc);
        b.cihazAdi = u"sinama"_s;
        b.defter.oku = [this](const QString& a) { return m_defter.value(a); };
        b.defter.yaz = [this](const QString& a, const QString& x) { m_defter.insert(a, x); };
        m_hata.clear();
        const auto hedef = SayfaYazici::hedefYap(*m_i, m_alan, m_sayfa);
        const bool tamam = NotEsitleyici(b).esitle(*hedef, d, &m_sonuc, &m_hata);
        if (!tamam) qWarning() << "esitle:" << m_hata;
        return tamam;
    }
    bool yamala(const QJsonObject& op) { return m_i->yamala(m_alan, m_sayfa, QJsonArray{op}, &m_hata).has_value(); }
    QString etag()
    {
        const auto o = m_i->nesneOku(m_alan, m_sayfa, &m_hata);
        return o ? o->value(u"etag"_s).toString() : QString();
    }

private slots:
    void initTestCase()
    {
        const QString motor = qEnvironmentVariable("KELAM_ANYTYPE_MOTORU");
        if (motor.isEmpty()) QSKIP("KELAM_ANYTYPE_MOTORU tanımsız; motorlu not testi atlandı");
        m_dizin = std::make_unique<QTemporaryDir>();
        m_i = std::make_unique<AnytypeIstemcisi>();
        QString ifade;
        QVERIFY2(m_i->baslat({motor, m_dizin->path(), std::chrono::seconds(30)}, &m_hata), qPrintable(m_hata));
        QVERIFY2(m_i->hesapOlustur(u"Okur Not"_s, AgKipi::YalnizYerel, &ifade, &m_hata).has_value(), qPrintable(m_hata));
        m_alan = m_i->alanOlustur(u"Kitaplar"_s, &m_hata);
        QVERIFY2(!m_alan.isEmpty(), qPrintable(m_hata));
        for (int p = 0; p < EslemeKaydi::PARCA_SAYISI; ++p)
            QVERIFY2(!m_i->ozellikOlustur(m_alan,
                              QJsonObject{{u"key"_s, EslemeKaydi::parcaAnahtari(p)}, {u"name"_s, u"Kayıt %1"_s.arg(p)}, {u"format"_s, u"text"_s}},
                              &m_hata)
                          .isEmpty(),
                qPrintable(m_hata));
        m_depo = std::make_unique<Depo>(m_dizin->filePath(u"kelam.sqlite"_s));
        QVERIFY(m_depo->ac());
        m_hlc = std::make_unique<Hlc>(u"sinama"_s, [] { return QDateTime::currentMSecsSinceEpoch(); });

        // Sayfa: bölüm toggle'ı + tek satırlık not; kayıt onları tutar.
        m_sayfa = m_i->nesneOlustur(m_alan, QJsonObject{{u"type"_s, u"page"_s}, {u"properties"_s, QJsonObject{{u"name"_s, u"Kitap"_s}}}},
            u"not-sinama"_s, &m_hata);
        QVERIFY2(!m_sayfa.isEmpty(), qPrintable(m_hata));
        QStringList id;
        const QJsonArray ilk{QJsonObject{{u"type"_s, u"toggle"_s}, {u"text"_s, u"Bölüm"_s}}, NotBloklari::duzMetinden(u"ilk_not"_s)[0]};
        QVERIFY2(m_i->bloklariEkle(m_alan, m_sayfa, {}, ilk, &id, &m_hata), qPrintable(m_hata));
        QCOMPARE(id.size(), 2);
        EslemeKaydi k;
        k.bolumler << EslemeKaydi::Bolum();
        k.bolumler[0].k = u"0.0-0.9"_s;
        k.bolumler[0].toggle = id[0];
        k.bolumler[0].notlar = {N1};
        k.notlar.insert(N1, EslemeKaydi::Not{{id[1]}, NotBloklari::ozet(NotBloklari::duzMetinden(u"ilk_not"_s)), 0, okurdaYaz(u"ilk_not"_s), {}, {id[0], QString()}, {}, {}, {id[1]}});
        QVERIFY2(yamala({{u"op"_s, u"set_properties"_s}, {u"set"_s, k.degisenParcalar({})}}), qPrintable(m_hata));
    }
    void cleanupTestCase()
    {
        if (m_i) m_i->kapat();
    }

    void test_degisiklik_yokken_yazim_yok()
    {
        const QString e = etag();
        QVERIFY(!e.isEmpty());
        QVERIFY(esitle());
        QCOMPARE(etag(), e);
        QCOMPARE(notMetni(), u"ilk_not"_s);
        const auto t = tarihOzelligi(oku(), u"last_modified_date"_s);
        QVERIFY(t);   // çakışmanın Anytype zamanı
        QVERIFY(std::abs(*t - QDateTime::currentMSecsSinceEpoch()) < 120000);
    }

    void test_butun_bicimler_yazilip_aynen_okunur()
    {
        const QString m = u"# Ders\n## Alt\n### En alt\n- madde **kalın**\n1. ilk\n> söz *eğik*\n[ ] iş\n[x] biten_iş\n\n"
                          "\\- eksi\n***ikisi*** ve **dış *iç* dış**\n<u>ham</u> [x](y) `k` ~~z~~ &amp; a & b\n2 * 3 = 6 C:\\yol\n  girintili"_s;
        const QString damga = okurdaYaz(NotBloklari::duzMetin(NotBloklari::bloklar(m)));
        QVERIFY(esitle(NotEsitleyici::Duzenleme{N1, m}));
        const EslemeKaydi::Not k = kayit().notlar.value(N1);
        QCOMPARE(k.bloklar.size(), m.count(u'\n') + 1);
        QCOMPARE(k.hlc, damga);
        QJsonArray bloklar;
        for (const QJsonValue& v : oku().value(u"blocks"_s).toArray())
            if (k.bloklar.contains(v.toObject().value(u"id"_s).toString())) bloklar << v;
        qInfo().noquote() << duzen().join(u'\n');
        QCOMPARE(NotBloklari::metin(bloklar).value_or(u"<yok>"_s), m);
        QCOMPARE(NotBloklari::ozet(bloklar), k.ozet);   // yazarken hesaplanan özet = motorun okuttuğu
        const QString e = etag();
        QVERIFY(esitle());
        QVERIFY(esitle(NotEsitleyici::Duzenleme{N1, m}));
        QCOMPARE(etag(), e);
        // Tür değişimi, araya ekleme, silme (onay kutusundan paragrafa dahil).
        const QString m2 = u"Ders\n- alt\n[x] En alt\nmadde **kalın**\nyeni\nsöz\n- iş\nbiten_iş\n# son"_s;
        okurdaYaz(NotBloklari::duzMetin(NotBloklari::bloklar(m2)));
        QVERIFY(esitle(NotEsitleyici::Duzenleme{N1, m2}));
        bloklar = {};
        const EslemeKaydi::Not k2 = kayit().notlar.value(N1);
        for (const QJsonValue& v : oku().value(u"blocks"_s).toArray())
            if (v.toObject().value(u"type"_s) != u"toggle"_s) bloklar << v;
        QCOMPARE(bloklar.size(), k2.bloklar.size());
        QCOMPARE(NotBloklari::metin(bloklar).value_or(u"<yok>"_s), m2);
        QCOMPARE(NotBloklari::ozet(bloklar), k2.ozet);
    }

    void test_anytypeta_degisen_not_gelir()
    {
        okurdaYaz(u"bir\niki"_s);
        QVERIFY(esitle(NotEsitleyici::Duzenleme{N1, u"bir\n- iki"_s}));
        const QStringList id = kayit().notlar.value(N1).bloklar;
        QCOMPARE(id.size(), 2);
        QVERIFY(yamala({{u"op"_s, u"update_block"_s}, {u"id"_s, id[1]}, {u"set"_s, QJsonObject{{u"text"_s, u"iki **yeni**"_s}}}}));
        QVERIFY(esitle());
        QCOMPARE(notMetni(), u"bir\niki yeni"_s);
        QCOMPARE(m_sonuc.degisen, QStringList{N1});
        QCOMPARE(duzen(), (QStringList{u"0|toggle|Bölüm"_s, u"0|paragraph|bir"_s, u"0|bulleted_list_item|iki **yeni**"_s}));
        const QString e = etag();
        const QString damga = m_depo->kayit(isaret_ns::NOT, N1)->hlc;
        QVERIFY(esitle());
        QCOMPARE(etag(), e);
        QCOMPARE(m_depo->kayit(isaret_ns::NOT, N1)->hlc, damga);
    }

    void test_cakisma_ve_eski_surum()
    {
        const QStringList id = kayit().notlar.value(N1).bloklar;
        QVERIFY(yamala({{u"op"_s, u"update_block"_s}, {u"id"_s, id[0]}, {u"set"_s, QJsonObject{{u"text"_s, u"**anytype**"_s}}}}));
        QTest::qWait(1100);   // last_modified_date saniye çözünürlüklü
        okurdaYaz(u"okur"_s);
        QVERIFY(esitle(NotEsitleyici::Duzenleme{N1, u"okur"_s}));
        QStringList d = duzen();
        QCOMPARE(d.size(), 5);
        QCOMPARE(d[1], u"0|paragraph|okur"_s);
        QVERIFY2(d[2].startsWith(u"0|paragraph|<font color=\"grey\">Önceki sürüm · Anytype · "_s), qPrintable(d[2]));
        QCOMPARE(d[3], u"1|paragraph|**anytype**"_s);
        QCOMPARE(d[4], u"1|bulleted_list_item|iki **yeni**"_s);
        const QString e = etag();
        QVERIFY(esitle());
        QVERIFY(esitle(NotEsitleyici::Duzenleme{N1, u"okur"_s}));
        QCOMPARE(etag(), e);
        QCOMPARE(duzen(), d);
    }

    void test_ic_ice_vurgu_degisiklik_sayilmaz()
    {
        // Motor iç içe vurguyu kendi sırasıyla okutur; aynı not art arda eşitlenince "Önceki sürüm" eklenmez.
        auto surumler = [&] { return duzen().filter(u"Önceki sürüm"_s).size(); };
        const auto once = surumler();
        for (const QString& m : {u"*dış **iç** dış*"_s, u"*a **b***"_s, u"**a****b**"_s, u"***a** b* c"_s, u"** a** *b *"_s}) {
            for (int k = 0; k < 3; ++k) {
                const QString x = m + QString(k, u'z');
                okurdaYaz(NotBloklari::duzMetin(NotBloklari::bloklar(x)));
                QVERIFY2(esitle(NotEsitleyici::Duzenleme{N1, x}), qPrintable(m_hata));
                QVERIFY(esitle());
            }
            QCOMPARE(surumler(), once);
            QVERIFY(notMetni().endsWith(u"zz"_s));
        }
        // Rastgele vurgulu satırlar: yazılanın özeti, okunanınkiyle aynı (yanıtı kaybolan yazım da tanınsın).
        QRandomGenerator r(7);
        const QString harfler = u"****ab _\\.ç"_s;
        QStringList satirlar;
        for (int i = 0; i < 400; ++i) {
            QString s;
            for (int k = r.bounded(3, 16); k > 0; --k) s += harfler[r.bounded(int(harfler.size()))];
            satirlar << s;
        }
        const QJsonArray yazilan = NotBloklari::bloklar(satirlar.join(u'\n'));
        const QString sayfa = m_i->nesneOlustur(m_alan,
            QJsonObject{{u"type"_s, u"page"_s}, {u"properties"_s, QJsonObject{{u"name"_s, u"Vurgu"_s}}}}, u"vurgu"_s, &m_hata);
        QVERIFY2(!sayfa.isEmpty(), qPrintable(m_hata));
        QStringList id;
        QVERIFY2(m_i->bloklariEkle(m_alan, sayfa, {}, yazilan, &id, &m_hata), qPrintable(m_hata));
        const auto o = m_i->nesneOku(m_alan, sayfa, &m_hata);
        QVERIFY(o);
        const QJsonArray okunan = nesneGovdesi(*o).value(u"blocks"_s).toArray();
        QCOMPARE(okunan.size(), yazilan.size());
        int farkli = 0;
        for (int i = 0; i < okunan.size(); ++i)
            if (NotBloklari::ozet({yazilan[i]}) != NotBloklari::ozet({okunan[i]})) {
                ++farkli;
                qWarning().noquote() << "özet tutmuyor:" << yazilan[i].toObject().value(u"text"_s).toString() << "→"
                                     << okunan[i].toObject().value(u"text"_s).toString();
            }
        QCOMPARE(farkli, 0);
    }

    void test_sona_eklenen_satir_okurda_gorunur()
    {
        okurdaYaz(u"bir\niki cümle. üç cümle."_s);
        QVERIFY(esitle(NotEsitleyici::Duzenleme{N1, u"bir\niki cümle. üç cümle."_s}));
        const QStringList id = kayit().notlar.value(N1).bloklar;
        QCOMPARE(id.size(), 2);
        const auto once = duzen().size();
        // Sona yeni satır (Enter) ve ikinci satırın ortadan bölünmesi.
        QVERIFY(yamala({{u"op"_s, u"insert_blocks"_s}, {u"after"_s, id[1]},
            {u"blocks"_s, QJsonArray{QJsonObject{{u"type"_s, u"paragraph"_s}, {u"text"_s, u"üç cümle."_s}},
                              QJsonObject{{u"type"_s, u"paragraph"_s}, {u"text"_s, u"**dört**"_s}}}}}));
        QVERIFY(yamala({{u"op"_s, u"update_block"_s}, {u"id"_s, id[1]}, {u"set"_s, QJsonObject{{u"text"_s, u"iki cümle."_s}}}}));
        for (int k = 0; k < 3; ++k) {
            QVERIFY2(esitle(), qPrintable(m_hata));
            QCOMPARE(notMetni(), u"bir\niki cümle.\nüç cümle.\ndört"_s);
            QCOMPARE(duzen().size(), once + 2);
        }
        const QString e = etag();
        QVERIFY(esitle());
        QCOMPARE(etag(), e);
        QCOMPARE(kayit().notlar.value(N1).bloklar.size(), 4);
        // Katılan satır Okur'dan düzenlenir.
        okurdaYaz(u"bir\ndört beş"_s);
        QVERIFY(esitle(NotEsitleyici::Duzenleme{N1, u"bir\n- dört beş"_s}));
        QCOMPARE(duzen().mid(1, 2), (QStringList{u"0|paragraph|bir"_s, u"0|bulleted_list_item|dört beş"_s}));
        QCOMPARE(duzen().size(), once);
        // Sonraki sınama tek satırlık notla başlar.
        okurdaYaz(u"okur"_s);
        QVERIFY(esitle(NotEsitleyici::Duzenleme{N1, u"okur"_s}));
    }

    void test_eski_serbest_yazi_notla_silinmez()
    {
        auto ekle = [&](const QString& metin, const QString& capa) {
            const auto y = m_i->yamala(m_alan, m_sayfa, QJsonArray{QJsonObject{{u"op"_s, u"insert_blocks"_s}, {u"after"_s, capa},
                {u"blocks"_s, QJsonArray{QJsonObject{{u"type"_s, u"paragraph"_s}, {u"text"_s, metin}}}}}}, &m_hata);
            return y ? y->value(u"created_blocks"_s).toObject().value(u"ops[0].blocks[0]"_s).toString() : QString();
        };
        auto sil = [&](const QString& id) { return yamala({{u"op"_s, u"delete_block"_s}, {u"id"_s, id}}); };
        // Boş satırla ayrılmış yazı, boş satır silinince (ilk) ya da dolunca (ikinci) nota katılmaz.
        const QString n = kayit().notlar.value(N1).bloklar.value(0);
        for (const bool dolar : {false, true}) {
            const QString bos = ekle(QString(), n), benim = ekle(u"benim serbest yazım"_s, bos);
            QVERIFY2(!bos.isEmpty() && !benim.isEmpty(), qPrintable(m_hata));
            for (int k = 0; k < 2; ++k) QVERIFY(esitle());
            QCOMPARE(notMetni(), u"okur"_s);
            QVERIFY(dolar ? yamala({{u"op"_s, u"update_block"_s}, {u"id"_s, bos}, {u"set"_s, QJsonObject{{u"text"_s, u"dolu"_s}}}}) : sil(bos));
            for (int k = 0; k < 2; ++k) QVERIFY(esitle());
            QCOMPARE(notMetni(), dolar ? u"okur\ndolu"_s : u"okur"_s);
            if (dolar) break;
            QVERIFY(sil(benim));
            QVERIFY(esitle());
        }
        // Notun son satırı eski yazının altına taşınır: aradaki yazı serbest kalır, Okur'da satır silinince de durur.
        const QStringList id = kayit().notlar.value(N1).bloklar;
        QCOMPARE(id.size(), 2);
        QVERIFY(yamala({{u"op"_s, u"move_block"_s}, {u"id"_s, id[1]}, {u"position"_s, u"last"_s}}));
        for (int k = 0; k < 2; ++k) QVERIFY(esitle());
        QCOMPARE(notMetni(), u"okur\ndolu"_s);
        QCOMPARE(kayit().notlar.value(N1).serbest, id);
        okurdaYaz(u"okur"_s);
        QVERIFY(esitle(NotEsitleyici::Duzenleme{N1, u"okur"_s}));
        QVERIFY(duzen().contains(u"0|paragraph|benim serbest yazım"_s));
        QVERIFY(!duzen().contains(u"0|paragraph|dolu"_s));
        QVERIFY(esitle());
        QCOMPARE(notMetni(), u"okur"_s);
    }

    void test_yaniti_gelmeyen_ekleme_taninir()
    {
        // Motor eklemeyi uyguladı, yanıt gelmedi: sonraki iş satırları tanır, kopya çıkmaz.
        struct Yanitsiz : SayfaHedefi {
            std::unique_ptr<SayfaHedefi> h;
            bool kaybolur = true;
            bool bloklariEkle(const QJsonObject& c, const QJsonArray& b, QStringList* k, QString* e) override { return h->bloklariEkle(c, b, k, e); }
            bool yamala(const QJsonArray& i, QString* e) override { return h->yamala(i, e); }
            std::optional<QJsonObject> oku(QString* e) override { return h->oku(e); }
            std::optional<QJsonObject> yamalaKosullu(const QJsonArray& i, const QString& etag, QString* e) override
            {
                const auto y = h->yamalaKosullu(i, etag, e);
                if (!y || !std::exchange(kaybolur, false)) return y;
                *e = u"sınama: yanıt gelmedi"_s;
                return std::nullopt;
            }
        } hedef;
        hedef.h = SayfaYazici::hedefYap(*m_i, m_alan, m_sayfa);
        const auto once = duzen().size();
        const QString metin = u"baş\nokur\nson *eğik*"_s;
        okurdaYaz(u"baş\nokur\nson eğik"_s);
        NotEsitleyici::Baglam b = NotEsitleyici::depoBaglami(*m_depo, *m_hlc);
        b.defter.oku = [this](const QString& a) { return m_defter.value(a); };
        b.defter.yaz = [this](const QString& a, const QString& x) { m_defter.insert(a, x); };
        QVERIFY(!NotEsitleyici(b).esitle(hedef, NotEsitleyici::Duzenleme{N1, metin}, &m_sonuc, &m_hata));
        QCOMPARE(duzen().size(), once + 2);
        QVERIFY(esitle(NotEsitleyici::Duzenleme{N1, metin}));
        QCOMPARE(duzen().size(), once + 2);
        QCOMPARE(kayit().notlar.value(N1).bloklar.size(), 3);
        QVERIFY(m_defter.value(u"notyazim"_s).isEmpty());
        okurdaYaz(u"okur"_s);
        QVERIFY(esitle(NotEsitleyici::Duzenleme{N1, u"okur"_s}));
        QCOMPARE(duzen().size(), once);
    }

    void test_if_match()
    {
        const QString eski = etag();
        const QJsonObject op{{u"op"_s, u"update_block"_s}, {u"id"_s, kayit().notlar.value(N1).bloklar[0]},
            {u"set"_s, QJsonObject{{u"text"_s, u"okur 2"_s}}}};
        const auto y = m_i->yamala(m_alan, m_sayfa, QJsonArray{op}, &m_hata, eski);
        QVERIFY2(y, qPrintable(m_hata));
        QCOMPARE(y->value(u"etag"_s).toString(), etag());   // sonraki paket bununla gönderilir
        QString h;
        QVERIFY(!m_i->yamala(m_alan, m_sayfa, QJsonArray{op}, &h, eski));
        QVERIFY2(h.contains(u"409"_s) && h.contains(u"etag_mismatch"_s), qPrintable(h));
        QVERIFY(AnytypeIstemcisi::uygulanmadigiKesin(h));
        QVERIFY(esitle());
        QCOMPARE(notMetni(), u"okur 2"_s);
    }

    void test_silme_ve_cop()
    {
        const QStringList id = kayit().notlar.value(N1).bloklar;
        QCOMPARE(id.size(), 1);
        QVERIFY(yamala({{u"op"_s, u"delete_block"_s}, {u"id"_s, id[0]}}));
        // Çöpteki sayfada hiçbir not silinmez.
        const QString yol = u"/v2/spaces/%1/objects/%2"_s.arg(m_alan, m_sayfa);
        QVERIFY2(m_i->istek("DELETE", yol, std::nullopt, &m_hata), qPrintable(m_hata));
        // "is_archived" okunuşta gecikebilir: hemen de, sonra da silinmez.
        for (int k = 0; k < 4; ++k) {
            esitle();
            QCOMPARE(notMetni(), u"okur 2"_s);
            QVERIFY(m_sonuc.degisen.isEmpty());
            QTest::qWait(500);
        }
        QVERIFY(arsivde(oku()));
        // Geri alınınca Anytype'taki silme Okur'a geçer.
        QVERIFY2(m_i->istek("POST", yol + u"/restore"_s, QJsonObject(), &m_hata), qPrintable(m_hata));
        QVERIFY(QTest::qWaitFor([&] { return !arsivde(oku()); }, 10000));
        QVERIFY(esitle());
        QCOMPARE(notMetni(), u"<silinmiş>"_s);
        QVERIFY(!kayit().notlar.contains(N1));
    }

    void test_katilan_satir_notla_silinmez()
    {
        // Not yeniden yazılır; kullanıcı Okur'un satırını böler, altına kendi satırını ekler. Not Okur'da silinince yalnız kendi
        // satırı kalır.
        QStringList id;
        const auto once = duzen();
        const QJsonArray ilk = NotBloklari::duzMetinden(u"ilk cümle. devamı."_s);
        QVERIFY2(m_i->bloklariEkle(m_alan, m_sayfa, {}, ilk, &id, &m_hata), qPrintable(m_hata));
        EslemeKaydi k = kayit();
        const QJsonObject eski = oku().value(u"properties"_s).toObject();
        k.notlar.insert(N1, EslemeKaydi::Not{id, NotBloklari::ozet(ilk), 0, okurdaYaz(u"ilk cümle. devamı."_s), {}, {}, {}, {}, id});
        k.bolumler[0].notlar = {N1};
        QVERIFY2(yamala({{u"op"_s, u"set_properties"_s}, {u"set"_s, k.degisenParcalar(eski)}}), qPrintable(m_hata));
        QVERIFY(esitle());
        QVERIFY(yamala({{u"op"_s, u"insert_blocks"_s}, {u"after"_s, id[0]},
            {u"blocks"_s, QJsonArray{QJsonObject{{u"type"_s, u"paragraph"_s}, {u"text"_s, u"devamı."_s}},
                              QJsonObject{{u"type"_s, u"paragraph"_s}, {u"text"_s, u"benim satırım"_s}}}}}));
        QVERIFY(yamala({{u"op"_s, u"update_block"_s}, {u"id"_s, id[0]}, {u"set"_s, QJsonObject{{u"text"_s, u"ilk cümle."_s}}}}));
        QVERIFY(esitle());
        QCOMPARE(notMetni(), u"ilk cümle.\ndevamı.\nbenim satırım"_s);
        QCOMPARE(kayit().notlar.value(N1).kendi, kayit().notlar.value(N1).bloklar.mid(0, 2));
        m_depo->yerelSil(isaret_ns::NOT, N1, m_hlc->damga());
        QVERIFY(esitle(NotEsitleyici::Duzenleme{N1, QString()}));
        QVERIFY(!kayit().notlar.contains(N1));
        QCOMPARE(duzen(), once + QStringList{u"0|paragraph|benim satırım"_s});
    }

    // Çakışmanın "Önceki sürüm" bloğu not silinince gider; kullanıcının değiştirdiği sürüm bloğu kalır (P24).
    void test_silinen_notun_surum_blogu_gider()
    {
        for (const bool degisti : {false, true}) {
            const auto once = duzen();
            QStringList id;
            const QJsonArray ilk = NotBloklari::duzMetinden(u"asıl"_s);
            QVERIFY2(m_i->bloklariEkle(m_alan, m_sayfa, {}, ilk, &id, &m_hata), qPrintable(m_hata));
            EslemeKaydi k = kayit();
            const QJsonObject eski = oku().value(u"properties"_s).toObject();
            k.notlar.insert(N1, EslemeKaydi::Not{id, NotBloklari::ozet(ilk), 0, okurdaYaz(u"asıl"_s), {}, {}, {}, {}, id});
            k.bolumler[0].notlar = {N1};
            QVERIFY2(yamala({{u"op"_s, u"set_properties"_s}, {u"set"_s, k.degisenParcalar(eski)}}), qPrintable(m_hata));
            QVERIFY(esitle());
            QVERIFY(yamala({{u"op"_s, u"update_block"_s}, {u"id"_s, id[0]}, {u"set"_s, QJsonObject{{u"text"_s, u"anytype"_s}}}}));
            QTest::qWait(1100);
            okurdaYaz(u"okur"_s);
            QVERIFY(esitle(NotEsitleyici::Duzenleme{N1, u"okur"_s}));
            const QStringList d = duzen();
            QCOMPARE(d.size(), once.size() + 3);
            QVERIFY2(d[once.size() + 1].contains(u"Önceki sürüm · Anytype · "_s), qPrintable(d.join(u'\n')));
            QStringList beklenen = once;
            if (degisti) {
                QString cocuk;
                for (const QJsonValue& v : oku().value(u"blocks"_s).toArray())
                    if (v.toObject().value(u"text"_s).toString() == u"anytype"_s) cocuk = v.toObject().value(u"id"_s).toString();
                QVERIFY(!cocuk.isEmpty());
                QVERIFY(yamala({{u"op"_s, u"update_block"_s}, {u"id"_s, cocuk}, {u"set"_s, QJsonObject{{u"text"_s, u"benim sürümüm"_s}}}}));
                beklenen << d[once.size() + 1] << u"1|paragraph|benim sürümüm"_s;
            }
            m_depo->yerelSil(isaret_ns::NOT, N1, m_hlc->damga());
            QVERIFY(esitle(NotEsitleyici::Duzenleme{N1, QString()}));
            QVERIFY(!kayit().notlar.contains(N1));
            QCOMPARE(duzen(), beklenen);
        }
    }
};

QTEST_GUILESS_MAIN(TstAnytypeNotMotor)
#include "tst_anytype_not_motor.moc"
