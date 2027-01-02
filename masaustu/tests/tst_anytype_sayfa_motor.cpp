// Kitap sayfası yazıcı, GERÇEK motor (LocalOnly): ilk yazım → geri okuma birebir; kullanıcı blokları (arada, kitap
// metninin içinde) ve elle değişen kitap metni → yaz → kullanıcı blokları duruyor, içe konan taşınmış ve etiketli,
// kitap metni aslında; ikinci yaz işlem göndermiyor. KELAM_ANYTYPE_MOTORU yoksa QSKIP.

#include <QtTest>

#include "cekirdek/Kaynaklar.h"
#include "cekirdek/anytype/AnyBlockCevirici.h"
#include "cekirdek/anytype/AnytypeIstemcisi.h"
#include "cekirdek/anytype/KisaTarih.h"
#include "cekirdek/anytype/NotBloklari.h"
#include "cekirdek/anytype/OzellikDegeri.h"
#include "cekirdek/anytype/SayfaYazici.h"
#include "cekirdek/arama/Katlama.h"
#include "cekirdek/depo/Depo.h"
#include "cekirdek/kulliyat/Kulliyat.h"
#include "cekirdek/okuma/OkunanBolumler.h"
#include "yardimci/Varlik.h"

#include <QDirIterator>
#include <QElapsedTimer>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QTimeZone>
#include <QUrl>

#include <memory>
#include <utility>

using namespace kelam;
using namespace kelam::anytype;
using namespace Qt::StringLiterals;

namespace {
const QString SOZLER = u"herkul:risale:sozler"_s;
const QString HLC = u"1765000000000-0000-sinama"_s;
// Okuma günlüğü sınamalarının kitabı (Sözler sayfasını paylaşan öbür sınamalardan ayrı).
const QString GUNLUK_KITABI = u"herkul:risale:asa-yi-musa"_s;
constexpr qint64 DAKIKA = 60'000;

// Gerçek sayfa + ilk yamala'dan hemen önce çalışan kanca (okuma ile PATCH arasındaki kullanıcı düzenlemesi).
class KancaliHedef : public SayfaHedefi {
public:
    KancaliHedef(AnytypeIstemcisi& i, QString alan, QString nesne) : i_(i), alan_(std::move(alan)), nesne_(std::move(nesne)) {}
    std::function<void()> kanca;
    bool bloklariEkle(const QJsonObject& capa, const QJsonArray& bloklar, QStringList* kimlikler, QString* hata) override
    {
        return i_.bloklariKonumaEkle(alan_, nesne_, capa, bloklar, kimlikler, hata);
    }
    bool yamala(const QJsonArray& islemler, QString* hata) override
    {
        if (kanca) std::exchange(kanca, {})();
        return i_.yamala(alan_, nesne_, islemler, hata).has_value();
    }
    std::optional<QJsonObject> yamalaKosullu(const QJsonArray& islemler, const QString& etag, QString* hata) override
    {
        return i_.yamala(alan_, nesne_, islemler, hata, etag);
    }
    std::optional<QJsonObject> oku(QString* hata) override { return i_.nesneOku(alan_, nesne_, hata); }

private:
    AnytypeIstemcisi& i_;
    QString alan_, nesne_;
};
}  // namespace

class TstAnytypeSayfaMotor : public QObject {
    Q_OBJECT

    std::unique_ptr<QTemporaryDir> m_dizin;
    std::unique_ptr<AnytypeIstemcisi> m_i;
    std::unique_ptr<Depo> m_depo;
    std::unique_ptr<Kulliyat> m_kulliyat;
    QString m_alan;
    QHash<QString, QString> m_durum;
    // Okuma günlüğü sınamaları: iki cihazın yerel deposu ve durumu, ortak sayfa.
    std::unique_ptr<Depo> m_gunlukA, m_gunlukB;
    QHash<QString, QString> m_gunlukDurumA, m_gunlukDurumB;
    QString m_gunlukSayfa;
    qint64 m_bitis = 0;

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
        return o ? (o->value(u"object"_s).isObject() ? o->value(u"object"_s).toObject() : *o) : QJsonObject();
    }

    // Sayfanın bugünkü hâlinden hesaplanan işlemler (yaz'ın göndereceği).
    QList<QJsonObject> bekleyenIslemler(const QString& sayfa, const SayfaYazici::KitapVerisi& v)
    {
        const QJsonObject o = oku(sayfa);
        const QJsonObject oz = o.value(u"properties"_s).toObject();
        const KitapSayfasiPlani plan = planla(v.kitap, v.bolumler, v.okunan, v.isaretler, v.yerImleri);
        return SayfaYazici::hesapla(plan, EslemeKaydi::parcalardan(oz),
            o.value(u"blocks"_s).toArray(), icerik(v), oz)
            .islemler;
    }

    // Sayfanın blokları ve kaydı.
    std::pair<QJsonArray, EslemeKaydi> sayfaVeKayit(const QString& sayfa)
    {
        const QJsonObject o = oku(sayfa);
        return {o.value(u"blocks"_s).toArray(), EslemeKaydi::parcalardan(o.value(u"properties"_s).toObject())};
    }

    // Kaydın sayfadaki toplam boyutu (bütün parçalar, bayt).
    static qint64 kayitBoyutu(const QJsonObject& nesne)
    {
        const QJsonObject oz = nesne.value(u"properties"_s).toObject();
        qint64 n = 0;
        for (int i = 0; i < EslemeKaydi::PARCA_SAYISI; ++i) n += oz.value(EslemeKaydi::parcaAnahtari(i)).toString().toUtf8().size();
        return n;
    }

    // Motorun veri dizininin boyutu (nesne geçmişi dahil; Okur'un yerel deposu hariç). Motor yazdığını diske
    // gecikmeli döker: ölçümden önce beklenir.
    qint64 motorDiziniBoyutu()
    {
        QTest::qWait(3000);
        qint64 t = 0;
        QDirIterator it(m_dizin->path(), QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QFileInfo f(it.next());
            if (!f.fileName().startsWith(u"kelam.sqlite"_s)) t += f.size();
        }
        return t;
    }

    static QStringList turler(const QList<QJsonObject>& l)
    {
        QStringList s;
        for (const QJsonObject& o : l) s << o.value(u"op"_s).toString();
        return s;
    }

    static IcerikKaynagi icerik(const SayfaYazici::KitapVerisi& v)
    {
        IcerikKaynagi k;
        k.bolum = [&v](int i) -> const Bolum* { return i >= 0 && i < v.bolumler.size() ? &v.bolumler[i] : nullptr; };
        k.notIcerigi = [&v](const QString& a) -> std::optional<NotIcerigi> {
            for (const Isaret& i : v.isaretler)
                if (i.anahtar == a) return NotIcerigi{NotBloklari::duzMetinden(i.notMetni), v.notHlc.value(a)};
            return std::nullopt;
        };
        if (!v.kitap.yazar.isEmpty()) k.ozellikler[SayfaYazici::OZELLIK_YAZAR] = v.kitap.yazar;
        k.kelimeNesnesi = v.kelimeNesnesi;
        k.bakilanKelimeler = v.bakilanKelimeler;
        k.kelimeDizinTam = v.kelimeDizinTam;
        k.kelimeVerisiYok = v.kelimeVerisiYok;
        return k;
    }

    // ---- okuma günlüğü sınamalarının yardımcıları ----
    // Sistemin saat dilimiyle an (yaz() günleri sistemin dilimiyle hesaplar).
    static qint64 an(int yil, int ay, int gun, int saat, int dakika)
    {
        return QDateTime(QDate(yil, ay, gun), QTime(saat, dakika), QTimeZone::systemTimeZone()).toMSecsSinceEpoch();
    }
    static void okumaYaz(Depo& d, const QString& gun, const QString& cihaz, qint64 bas, int dk, int b0, int b1)
    {
        d.yerelYaz(u"okuma_kaydi"_s, GUNLUK_KITABI + u':' + gun + u':' + cihaz,
            QJsonObject{{u"duration"_s, double(dk * DAKIKA)}, {u"startTime"_s, double(bas)}, {u"startChapter"_s, b0},
                {u"endTime"_s, double(bas + dk * DAKIKA)}, {u"endChapter"_s, b1}},
            HLC);
    }
    // Kitabın verisi: okuma şeması hazır; bütün bölümler m_bitis'e dek okunmuş sayılır (kitabın bütün metnini sayfaya yazmadan
    // "Bitti": sayfaya yalnız okunan_bolum kaydı olan 1. bölüm yazılır).
    std::optional<SayfaYazici::KitapVerisi> gunlukVerisi(Depo& d, QString* h)
    {
        auto v = SayfaYazici::kitapVerisi(d, *m_kulliyat, GUNLUK_KITABI, h);
        if (!v) return v;
        v->durumYazilir = true;
        v->okunanKayitlari.clear();
        for (int b = 0; b < v->bolumler.size(); ++b)
            v->okunanKayitlari << OkunanBolumKaydi{b, an(2026, 12, 14, 9, 30), m_bitis};
        return v;
    }
    QString gunlukYaz(Depo& d, QHash<QString, QString>& durum, QString* hata)
    {
        SayfaYazici::Baglam c = baglam();
        c.veri = [&](const QString&, QString* h) { return gunlukVerisi(d, h); };
        c.durumOku = [&](const QString& x) { return durum.contains(x) ? std::optional(durum.value(x)) : std::nullopt; };
        c.durumYaz = [&](const QString& x, const QString& y) { durum.insert(x, y); };
        SayfaYazici y(c);
        for (int i = 0; i < 40; ++i) {
            if (!y.yaz(*m_i, m_alan, GUNLUK_KITABI, hata)) return {};
            if (!y.devamVar()) return y.sayfa();
        }
        *hata = u"yazım bitmedi"_s;
        return {};
    }
    // Sayfanın bugünkü hâlinden, okuma verisiyle hesaplanan işlemler (yaz'ın göndereceği).
    QList<QJsonObject> gunlukBekleyen(Depo& d)
    {
        QString h;
        const auto v = gunlukVerisi(d, &h);
        if (!v) return {QJsonObject{{u"hata"_s, h}}};
        const QJsonObject o = oku(m_gunlukSayfa);
        const QJsonObject oz = o.value(u"properties"_s).toObject();
        const KitapSayfasiPlani plan = planla(v->kitap, v->bolumler, v->okunan, v->isaretler, v->yerImleri);
        IcerikKaynagi ic = icerik(*v);
        ic.okuma = [&](const EslemeKaydi& k) { return SayfaYazici::kitapOkumasi(*v, k, QTimeZone::systemTimeZone()); };
        return SayfaYazici::hesapla(plan, EslemeKaydi::parcalardan(oz), o.value(u"blocks"_s).toArray(), ic, oz).islemler;
    }
    // Günlüğün sayfadaki blokları: [başlık metni, ay metinleri…] (kayıttaki kimliklerle) ve aynı metni taşıyan blok sayıları.
    QStringList gunlukMetinleri(const EslemeKaydi& kayit, const QJsonArray& bloklar)
    {
        QHash<QString, QString> metin;
        for (const QJsonValue& v : bloklar) metin.insert(v.toObject().value(u"id"_s).toString(), v.toObject().value(u"text"_s).toString());
        QStringList l{metin.value(kayit.gunluk.baslik, u"<yok>"_s)};
        for (const auto& a : kayit.gunluk.aylar) l << metin.value(a.blok, u"<yok>"_s);
        return l;
    }
    static int metinSayisi(const QJsonArray& bloklar, const QString& metin)
    {
        int n = 0;
        for (const QJsonValue& v : bloklar) n += v.toObject().value(u"text"_s).toString() == metin;
        return n;
    }
    // Birleşik katkılardan beklenen ay metni (kaçışlı satırlar, `\n` ile).
    QString ayMetni(const SayfaYazici::KitapVerisi& v, const EslemeKaydi& kayit, const QString& ay)
    {
        for (const GunlukAyi& a : SayfaYazici::kitapOkumasi(v, kayit, QTimeZone::systemTimeZone()).aylar) {
            if (a.ay != ay) continue;
            QStringList l;
            for (const QString& x : a.satirlar) l << kacis(x);
            return l.join(u'\n');
        }
        return {};
    }

private slots:
    void initTestCase()
    {
        sinama::kulliyatGerek();
        if (motorYolu().isEmpty()) QSKIP("KELAM_ANYTYPE_MOTORU tanımsız; motorlu sayfa testi atlandı");
        m_dizin = std::make_unique<QTemporaryDir>();
        m_i = std::make_unique<AnytypeIstemcisi>();
        QString hata, ifade;
        QVERIFY2(m_i->baslat({motorYolu(), m_dizin->path(), std::chrono::seconds(30)}, &hata), qPrintable(hata));
        QVERIFY2(m_i->hesapOlustur(u"Okur Sayfa"_s, AgKipi::YalnizYerel, &ifade, &hata).has_value(), qPrintable(hata));
        m_alan = m_i->alanOlustur(u"Kitaplar"_s, &hata);
        QVERIFY2(!m_alan.isEmpty(), qPrintable(hata));
        // AnytypeServisi'nin kurduğu özellik ve türün sayfa yazıcının kullandığı kısmı.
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
        // Okuma özellikleri (Aşama 3; AnytypeServisi'nin KITAP_OZELLIKLERI biçimleriyle) ve Durum (okuma şeması; türe sonradan,
        // op kanalıyla eklenir: test_motor_ozellik_bicimleri).
        for (const auto& [anahtar, bicim] : QList<std::pair<QString, QString>>{{u"okur_ilerleme"_s, u"number"_s},
                 {u"okur_baslama"_s, u"date"_s}, {u"okur_son_okuma"_s, u"date"_s}, {u"okur_bitirme"_s, u"date"_s},
                 {u"okur_okuma_sayisi"_s, u"number"_s}, {u"okur_favori"_s, u"checkbox"_s}, {u"okur_not_sayisi"_s, u"number"_s},
                 {u"okur_vurgu_sayisi"_s, u"number"_s}, {u"okur_yer_imi_sayisi"_s, u"number"_s},
                 {u"okur_kelime_sayisi"_s, u"number"_s}}) {
            QVERIFY2(!m_i->ozellikOlustur(m_alan, QJsonObject{{u"key"_s, anahtar}, {u"name"_s, anahtar}, {u"format"_s, bicim}}, &hata)
                          .isEmpty(),
                qPrintable(hata));
            tanimlar << QJsonObject{{u"property"_s, anahtar}};
        }
        QVERIFY2(!m_i->ozellikOlustur(m_alan,
                          QJsonObject{{u"key"_s, u"okur_durum"_s}, {u"name"_s, u"Durum"_s}, {u"format"_s, u"select"_s},
                              {u"options"_s, QJsonArray{QJsonObject{{u"name"_s, u"Okunuyor"_s}}, QJsonObject{{u"name"_s, u"Bitti"_s}}}}},
                          &hata)
                      .isEmpty(),
            qPrintable(hata));
        QVERIFY2(!m_i->turOlustur(m_alan,
                          QJsonObject{{u"name"_s, u"Kitap"_s}, {u"plural_name"_s, u"Kitaplar"_s},
                              {u"api_key"_s, u"okur_kitap"_s}, {u"layout"_s, u"basic"_s},
                              {u"property_definitions"_s, tanimlar}},
                          &hata)
                      .isEmpty(),
            qPrintable(hata));

        // Okur verisi: Sözler 1.–2. Söz okundu; 1. Söz'ün ortasında bir not, 2. Söz'de bir yer imi.
        m_kulliyat = std::make_unique<Kulliyat>(Kaynaklar::herkulKoku());
        m_depo = std::make_unique<Depo>(m_dizin->filePath(u"kelam.sqlite"_s));
        QVERIFY(m_depo->ac());
        const auto kitap = m_kulliyat->kitap(SOZLER);
        QVERIFY(kitap);
        const Bolum b0 = m_kulliyat->bolum(*kitap, 0);
        const int nokta = int(b0.metin.indexOf(u". "_s, b0.metin.size() / 2));
        QVERIFY(nokta > 30);
        Isaret i;
        i.anahtar = u"11111111-1111-4111-8111-111111111111"_s;
        i.kitap = SOZLER;
        i.bolum = 0;
        i.bas = nokta - 25;
        i.son = nokta - 3;
        i.secili = b0.metin.mid(i.bas, i.son - i.bas);
        i.notMetni = u"Bu cümle üzerine **notum**\nikinci satır"_s;
        i.renk = u"#FFEB3B"_s;
        i.olusturma = 1765000000000;
        m_depo->yerelYaz(u"not"_s, i.anahtar, i.belge(), HLC);
        YerImi y;
        y.anahtar = u"22222222-2222-4222-8222-222222222222"_s;
        y.kitap = SOZLER;
        y.bolum = 1;
        y.konum = YerImi::karakterKonumu(40);
        y.olusturma = 1765000000000;
        m_depo->yerelYaz(u"yer_imi"_s, y.anahtar, y.belge(), HLC);
        for (int b : {0, 1})
            m_depo->yerelYaz(okunan_bolum::NS, okunan_bolum::anahtar(SOZLER, b),
                QJsonObject{{u"bookId"_s, SOZLER}, {u"bolum"_s, b}, {u"ilk"_s, 1.0}, {u"son"_s, 2.0}}, HLC);
    }

    void cleanupTestCase()
    {
        if (m_i) m_i->kapat();
    }

    void test_ilk_yazim_kullanici_bloklari_ve_ikinci_yazim()
    {
        QString hata;
        SayfaYazici yazici(baglam());
        QElapsedTimer t;
        t.start();
        QVERIFY2(yazici.yaz(*m_i, m_alan, SOZLER, &hata), qPrintable(hata));
        qInfo() << "ilk yazım:" << t.elapsed() << "ms";
        QVERIFY(!yazici.devamVar());
        const QString sayfa = yazici.sayfa();
        QVERIFY(!sayfa.isEmpty());

        // Geri okuma: Okur blokları planla birebir, metinler çeviricinin çıktısıyla aynı.
        const auto veri = SayfaYazici::kitapVerisi(*m_depo, *m_kulliyat, SOZLER, &hata);
        QVERIFY2(veri, qPrintable(hata));
        const KitapSayfasiPlani plan = planla(veri->kitap, veri->bolumler, veri->okunan, veri->isaretler, veri->yerImleri);
        QJsonObject nesne = oku(sayfa);
        QCOMPARE(nesne.value(u"properties"_s).toObject().value(u"okur_kitap_kimligi"_s).toString(), SOZLER);
        QCOMPARE(nesne.value(u"properties"_s).toObject().value(u"okur_yazar"_s).toString(), veri->kitap.yazar);
        EslemeKaydi kayit = EslemeKaydi::parcalardan(nesne.value(u"properties"_s).toObject());
        QVERIFY(!kayit.bozuk);
        QCOMPARE(kayit.bolumler.size(), plan.bolumler.size());
        QHash<QString, QJsonObject> bloklar;
        QStringList sira;
        for (const QJsonValue& v : nesne.value(u"blocks"_s).toArray()) {
            bloklar.insert(v.toObject().value(u"id"_s).toString(), v.toObject());
            sira << v.toObject().value(u"id"_s).toString();
        }
        const IcerikKaynagi ic = icerik(*veri);
        int esit = 0, toplam = 0;
        for (int p = 0; p < plan.bolumler.size(); ++p) {
            const auto& kb = kayit.bolumler[p];
            QCOMPARE(bloklar.value(kb.toggle).value(u"type"_s).toString(),
                plan.bolumler[p].tur == PlanBolumu::Metin ? u"toggle"_s : u"paragraph"_s);
            const QJsonArray beklenen = SayfaYazici::bolumMetni(plan.bolumler[p], plan, ic);
            QCOMPARE(kb.metin.size(), beklenen.size());
            for (int m = 0; m < beklenen.size(); ++m) {
                const QJsonObject o = bloklar.value(kb.metin[m]);
                QCOMPARE(o.value(u"indent"_s).toInt(), 1);
                QCOMPARE(o.value(u"type"_s).toString(), beklenen[m].toObject().value(u"type"_s).toString());
                ++toplam;
                if (o.value(u"text"_s).toString() == beklenen[m].toObject().value(u"text"_s).toString())
                    ++esit;
                else
                    qInfo().noquote() << "kanonik fark:" << beklenen[m].toObject().value(u"text"_s).toString().left(80)
                                      << "→" << o.value(u"text"_s).toString().left(80);
            }
        }
        qInfo() << "kitap metni blokları:" << toplam << "çevirici çıktısıyla birebir:" << esit;
        QCOMPARE(esit, toplam);
        QVERIFY(bekleyenIslemler(sayfa, *veri).isEmpty());

        // Kullanıcı: ilk bölüm toggle'ının arkasına (not alanına) bir blok; ikinci bölümün kitap metninin içine bir
        // blok; ikinci bölümün ikinci kitap metni bloğunu elle değiştirir.
        QVERIFY(kayit.bolumler.size() >= 2 && kayit.bolumler[1].metin.size() >= 2);
        auto ekle = [&](const QJsonObject& hedef, const QString& metin) {
            QJsonObject op = hedef;
            op[u"op"_s] = u"insert_blocks"_s;
            op[u"blocks"_s] = QJsonArray{QJsonObject{{u"type"_s, u"paragraph"_s}, {u"text"_s, metin}}};
            const auto y = m_i->yamala(m_alan, sayfa, QJsonArray{op}, &hata);
            return y ? y->value(u"created_blocks"_s).toObject().value(u"ops[0].blocks[0]"_s).toString() : QString();
        };
        const QString arada = ekle(QJsonObject{{u"after"_s, kayit.bolumler[0].toggle}}, u"Kullanıcının arada bloğu"_s);
        const QString icerde = ekle(QJsonObject{{u"after"_s, kayit.bolumler[1].metin[0]}}, u"Kitap metnine yazdım"_s);
        QVERIFY2(!arada.isEmpty() && !icerde.isEmpty(), qPrintable(hata));
        const QString degisen = kayit.bolumler[1].metin[1];
        const QString asil = bloklar.value(degisen).value(u"text"_s).toString();
        QVERIFY(m_i->yamala(m_alan, sayfa,
            QJsonArray{QJsonObject{{u"op"_s, u"update_block"_s}, {u"id"_s, degisen},
                {u"set"_s, QJsonObject{{u"text"_s, u"Elle değiştirildi"_s}}}}},
            &hata));

        QVERIFY2(yazici.yaz(*m_i, m_alan, SOZLER, &hata), qPrintable(hata));
        QCOMPARE(yazici.sayfa(), sayfa);
        nesne = oku(sayfa);
        QStringList ids;
        QHash<QString, QJsonObject> son;
        for (const QJsonValue& v : nesne.value(u"blocks"_s).toArray()) {
            ids << v.toObject().value(u"id"_s).toString();
            son.insert(ids.last(), v.toObject());
        }
        QCOMPARE(son.value(arada).value(u"text"_s).toString(), u"Kullanıcının arada bloğu"_s);
        QCOMPARE(son.value(arada).value(u"indent"_s).toInt(), 0);
        QCOMPARE(son.value(icerde).value(u"text"_s).toString(), u"Kitap metnine yazdım"_s);
        QCOMPARE(son.value(icerde).value(u"indent"_s).toInt(), 0);   // toggle'dan çıktı
        const int ic2 = int(ids.indexOf(icerde));
        QVERIFY(ic2 > 0);
        QCOMPARE(son.value(ids[ic2 - 1]).value(u"text"_s).toString(), SayfaYazici::EKLENDI_ETIKETI);
        QCOMPARE(son.value(degisen).value(u"text"_s).toString(), asil);   // kitap metni aslında
        // Arada blok yerinde: ilk bölümün toggle'ı ile notu arasında.
        kayit = EslemeKaydi::parcalardan(nesne.value(u"properties"_s).toObject());
        QVERIFY(ids.indexOf(arada) > ids.indexOf(kayit.bolumler[0].toggle));
        QVERIFY(ids.indexOf(arada) < ids.indexOf(kayit.notlar.first().bloklar.first()));

        // İkinci yazım işlem göndermiyor (sayfa aynen kalır); arama sayfayı bulur (yeni yazıcı, boş durum).
        QVERIFY(bekleyenIslemler(sayfa, *veri).isEmpty());
        const QString onceki = QString::fromUtf8(QJsonDocument(oku(sayfa).value(u"blocks"_s).toArray()).toJson());
        m_durum.clear();
        SayfaYazici ikinci(baglam());
        QVERIFY2(ikinci.yaz(*m_i, m_alan, SOZLER, &hata), qPrintable(hata));
        QCOMPARE(ikinci.sayfa(), sayfa);
        QCOMPARE(QString::fromUtf8(QJsonDocument(oku(sayfa).value(u"blocks"_s).toArray()).toJson()), onceki);
    }

    // İki cihaz aynı sayfaya yazar: okunan bölüm kaydı B'ye henüz gelmemişken B, A'nın yazdığı bölüm metnini silmez.
    void test_ikinci_cihaz_bolum_metnini_silmez()
    {
        const QString kitap = u"herkul:risale:muhakemat"_s;
        QString hata;
        Depo a(m_dizin->filePath(u"a.sqlite"_s)), b(m_dizin->filePath(u"b.sqlite"_s));
        QVERIFY(a.ac() && b.ac());
        QHash<QString, QString> durumA, durumB;
        auto okundu = [&](Depo& d, int bolum) {
            d.yerelYaz(okunan_bolum::NS, okunan_bolum::anahtar(kitap, bolum),
                QJsonObject{{u"bookId"_s, kitap}, {u"bolum"_s, bolum}, {u"ilk"_s, 1.0}, {u"son"_s, 2.0}}, HLC);
        };
        for (int i : {0, 1, 2}) okundu(a, i);
        okundu(b, 4);
        auto yaz = [&](Depo& d, QHash<QString, QString>& durum) -> QString {
            SayfaYazici::Baglam c = baglam();
            c.veri = [&](const QString& k, QString* h) { return SayfaYazici::kitapVerisi(d, *m_kulliyat, k, h); };
            c.durumOku = [&](const QString& x) { return durum.contains(x) ? std::optional(durum.value(x)) : std::nullopt; };
            c.durumYaz = [&](const QString& x, const QString& y) { durum.insert(x, y); };
            SayfaYazici y(c);
            for (int i = 0; i < 40; ++i) {
                if (!y.yaz(*m_i, m_alan, kitap, &hata)) return {};
                if (!y.devamVar()) return y.sayfa();
            }
            return {};
        };
        const QString sayfa = yaz(a, durumA);
        QVERIFY2(!sayfa.isEmpty(), qPrintable(hata));
        QCOMPARE(yaz(b, durumB), sayfa);
        auto bolumler = [&] {
            QStringList l;
            for (const auto& x : sayfaVeKayit(sayfa).second.bolumler) l << x.k;
            return l;
        };
        auto duzen = [&] {
            QStringList l;
            for (const QJsonValue& v : oku(sayfa).value(u"blocks"_s).toArray()) l << v.toObject().value(u"text"_s).toString();
            return l;
        };
        const QStringList sonra = duzen();
        // Beklenen: dört bölümü de okumuş tek cihazın planı.
        auto veri = SayfaYazici::kitapVerisi(b, *m_kulliyat, kitap, &hata);
        QVERIFY(veri);
        QStringList beklenen;
        for (const PlanBolumu& p : planla(veri->kitap, veri->bolumler, {0, 1, 2, 4}, {}, {}).bolumler)
            beklenen << (p.tur == PlanBolumu::Metin ? u"%1.%2-%3.%4"_s.arg(p.basBolum).arg(p.basOfset).arg(p.sonBolum).arg(p.sonOfset)
                                                    : u"u%1-%2"_s.arg(p.basBolum).arg(p.sonBolum));
        QCOMPARE(bolumler(), beklenen);
        // A'nın yeniden yazımı da B'nin bölümünü bırakır; sayfa yerinde durur.
        QCOMPARE(yaz(a, durumA), sayfa);
        QCOMPARE(duzen(), sonra);
    }

    void test_cift_sayfada_en_eskisi_kullanilir()
    {
        // Başka bir cihazın çevrimdışı oluşturduğu ikinci sayfa (§7.6): en eskisi kullanılır, diğeri kaydedilir.
        QString hata;
        QTest::qWait(1100);   // created_date saniye çözünürlüklü: öbür sayfa kesin daha yeni
        const QString ikinci = m_i->nesneOlustur(m_alan,
            QJsonObject{{u"type"_s, u"okur_kitap"_s},
                {u"properties"_s, QJsonObject{{u"name"_s, u"Sözler (öbür cihaz)"_s}, {u"okur_kitap_kimligi"_s, SOZLER}}}},
            u"baska-cihaz"_s, &hata);
        QVERIFY2(!ikinci.isEmpty(), qPrintable(hata));
        QJsonArray s;
        QElapsedTimer t;
        t.start();
        do {
            s = m_i->ara(m_alan, u"okur_kitap"_s, u"okur_kitap_kimligi = \"%1\""_s.arg(SOZLER), &hata);
            if (s.size() >= 2) break;
            QTest::qWait(250);
        } while (t.elapsed() < 10000);
        QCOMPARE(s.size(), 2);
        qInfo().noquote() << "arama sonucu örneği:"
                          << QString::fromUtf8(QJsonDocument(s[0].toObject()).toJson(QJsonDocument::Compact)).left(600);
        SayfaYazici yazici(baglam());
        QVERIFY2(yazici.yaz(*m_i, m_alan, SOZLER, &hata), qPrintable(hata));
        QVERIFY(yazici.sayfa() != ikinci);
        QVERIFY(m_durum.value(u"anytype.cift."_s + SOZLER).contains(ikinci));
        // Öbür sayfaya dokunulmadı.
        QVERIFY(oku(ikinci).value(u"blocks"_s).toArray().isEmpty());
    }

    void test_gorunmeyen_cocuk_silinmez()
    {
        // Birleşmede kalkan toggle'a, okuma ile PATCH arasında kullanıcı bloğu girer: Okur recursive silmez, motor
        // çocuklu bloğun silinmesini reddeder ("has N descendant"); o toggle kalır (kayıtta), yazımın gerisi sürer;
        // sonraki yazım bloğu taşır, toggle'ı siler.
        QString hata;
        const auto kitap = m_kulliyat->kitap(SOZLER);
        const Bolum b0 = m_kulliyat->bolum(*kitap, 0);
        const int nokta = int(b0.metin.indexOf(u". "_s, b0.metin.size() / 4));
        QVERIFY(nokta > 30);
        Isaret i;
        i.anahtar = u"33333333-3333-4333-8333-333333333333"_s;
        i.kitap = SOZLER;
        i.bolum = 0;
        i.bas = nokta - 20;
        i.son = nokta - 2;
        i.secili = b0.metin.mid(i.bas, i.son - i.bas);
        i.notMetni = u"Geçici not"_s;
        i.renk = QString();
        i.olusturma = 1765000000500;
        m_depo->yerelYaz(u"not"_s, i.anahtar, i.belge(), u"1765000000500-0000-sinama"_s);
        SayfaYazici yazici(baglam());
        QVERIFY2(yazici.yaz(*m_i, m_alan, SOZLER, &hata), qPrintable(hata));
        const QString sayfa = yazici.sayfa();
        // Geçici notun ardındaki bölümün toggle'ı birleşmede kalkacak.
        const EslemeKaydi kayit = sayfaVeKayit(sayfa).second;
        QString giden;
        for (int p = 0; p + 1 < kayit.bolumler.size(); ++p)
            if (kayit.bolumler[p].notlar.contains(i.anahtar)) giden = kayit.bolumler[p + 1].toggle;
        QVERIFY(!giden.isEmpty());
        m_depo->yerelSil(u"not"_s, i.anahtar, u"1765000000600-0000-sinama"_s);

        const auto veri = SayfaYazici::kitapVerisi(*m_depo, *m_kulliyat, SOZLER, &hata);
        QVERIFY2(veri, qPrintable(hata));
        const KitapSayfasiPlani plan = planla(veri->kitap, veri->bolumler, veri->okunan, veri->isaretler, veri->yerImleri);
        const QList<QJsonObject> islemler = bekleyenIslemler(sayfa, *veri);
        QVERIFY(turler(islemler).contains(u"delete_block"_s));
        for (const QJsonObject& o : islemler) QVERIFY(!o.contains(u"recursive"_s));
        KancaliHedef hedef(*m_i, m_alan, sayfa);
        QString kullanici;
        hedef.kanca = [&] {
            const auto y = m_i->yamala(m_alan, sayfa,
                QJsonArray{QJsonObject{{u"op"_s, u"insert_blocks"_s}, {u"inside"_s, giden}, {u"position"_s, u"last"_s},
                    {u"blocks"_s, QJsonArray{QJsonObject{{u"type"_s, u"paragraph"_s}, {u"text"_s, u"Eşitlemeden gelen"_s}}}}}},
                &hata);
            if (y) kullanici = y->value(u"created_blocks"_s).toObject().value(u"ops[0].blocks[0]"_s).toString();
        };
        const IcerikKaynagi ic = icerik(*veri);
        QVERIFY2(SayfaYazici::sayfayiYaz(hedef, plan, ic, [] { return true; }, &hata), qPrintable(hata));
        QVERIFY(!kullanici.isEmpty());
        auto blok = [&](const QString& id) {
            for (const QJsonValue& v : oku(sayfa).value(u"blocks"_s).toArray())
                if (v.toObject().value(u"id"_s).toString() == id) return v.toObject();
            return QJsonObject();
        };
        QCOMPARE(blok(kullanici).value(u"text"_s).toString(), u"Eşitlemeden gelen"_s);
        QCOMPARE(blok(kullanici).value(u"indent"_s).toInt(), 1);
        QVERIFY(!blok(giden).isEmpty());   // silme reddedildi, toggle kaldı
        {
            const EslemeKaydi k = sayfaVeKayit(sayfa).second;
            bool kayitta = false;
            for (const auto& b : k.eski) kayitta = kayitta || b.toggle == giden || b.metin.contains(giden);
            QVERIFY(kayitta);   // Okur'un olarak kayıtta
        }

        QVERIFY2(SayfaYazici::sayfayiYaz(hedef, plan, ic, [] { return true; }, &hata), qPrintable(hata));
        QCOMPARE(blok(kullanici).value(u"text"_s).toString(), u"Eşitlemeden gelen"_s);
        QCOMPARE(blok(kullanici).value(u"indent"_s).toInt(), 0);
        QVERIFY(blok(giden).isEmpty());
        QVERIFY(bekleyenIslemler(sayfa, *veri).isEmpty());
    }

    void test_buyuk_kitap_olcumu()
    {
        // Tam okunmuş Sözler: kuyruk işi başına süre (30 sn sınırı), kayıt boyutu; son bölüm okununca yalnız ekleme;
        // büyük bölümün ortasına not → taşıma, silme yok.
        QString hata;
        const auto kitap = m_kulliyat->kitap(SOZLER);
        const int n = int(m_kulliyat->bolumler(*kitap).size());
        for (int b = 0; b < n - 1; ++b)
            m_depo->yerelYaz(okunan_bolum::NS, okunan_bolum::anahtar(SOZLER, b),
                QJsonObject{{u"bookId"_s, SOZLER}, {u"bolum"_s, b}, {u"ilk"_s, 1.0}, {u"son"_s, 2.0}}, HLC);
        // Kayıt yazımı: her işten sonra değişen parçaların boyutu (iş başına en çok bir kayıt yazımı, yalnız bunlar).
        auto parcalar = [&](const QString& sayfa) {
            return sayfa.isEmpty() ? QJsonObject() : oku(sayfa).value(u"properties"_s).toObject();
        };
        auto isler = [&](const QString& ad) {
            qint64 enUzun = 0, toplam = 0, kayitBaytlari = 0;
            int is = 0;
            QJsonObject onceki = parcalar(m_durum.value(u"anytype.sayfa."_s + SOZLER));
            for (bool devam = true; devam; ++is) {
                QVERIFY2(is < 60, "iş sayısı taştı");
                SayfaYazici yazici(baglam());
                QElapsedTimer t;
                t.start();
                QVERIFY2(yazici.yaz(*m_i, m_alan, SOZLER, &hata), qPrintable(hata));
                const qint64 ms = t.elapsed();
                enUzun = std::max(enUzun, ms);
                toplam += ms;
                devam = yazici.devamVar();
                const QJsonObject sonraki = parcalar(yazici.sayfa());
                for (int p = 0; p < EslemeKaydi::PARCA_SAYISI; ++p) {
                    const QString a = EslemeKaydi::parcaAnahtari(p);
                    if (onceki.value(a) != sonraki.value(a)) kayitBaytlari += sonraki.value(a).toString().toUtf8().size();
                }
                onceki = sonraki;
            }
            qInfo().noquote() << u"%1: %2 iş, toplam %3 ms, en uzun iş %4 ms; yazılan kayıt %5 bayt"_s.arg(ad)
                                     .arg(is)
                                     .arg(toplam)
                                     .arg(enUzun)
                                     .arg(kayitBaytlari);
            QVERIFY2(enUzun < 30000, "bir kuyruk işi 30 sn'yi aştı");
        };
        isler(u"ilk yazım (%1 bölümün %2'i)"_s.arg(n).arg(n - 1));
        const QString sayfa = m_durum.value(u"anytype.sayfa."_s + SOZLER);
        const QJsonObject nesne = oku(sayfa);
        const qint64 kayitBayt = kayitBoyutu(nesne);
        const EslemeKaydi kayit = EslemeKaydi::parcalardan(nesne.value(u"properties"_s).toObject());
        QVERIFY(!kayit.bozuk);
        QVERIFY(kayit.eski.isEmpty());
        int okurBloku = 2, enBuyukToggle = 0;
        for (const auto& b : kayit.bolumler) {
            okurBloku += 1 + int(b.metin.size());
            enBuyukToggle = std::max(enBuyukToggle, int(b.metin.size()));
        }
        qint64 enBuyukParca = 0;
        for (int p = 0; p < EslemeKaydi::PARCA_SAYISI; ++p)
            enBuyukParca = std::max<qint64>(enBuyukParca,
                nesne.value(u"properties"_s).toObject().value(EslemeKaydi::parcaAnahtari(p)).toString().toUtf8().size());
        const QString ornek = kayit.bolumler.first().toggle;
        qInfo().noquote() << u"sayfa: %1 blok, %2 bölüm (en büyük toggle %3 blok); kayıt: %4 bayt (en büyük parça %5), "
                             "%6 Okur bloğu, blok başına %7 bayt; kimlik örneği %8 (%9 karakter)"_s
                                 .arg(nesne.value(u"blocks"_s).toArray().size())
                                 .arg(kayit.bolumler.size())
                                 .arg(enBuyukToggle)
                                 .arg(kayitBayt)
                                 .arg(enBuyukParca)
                                 .arg(okurBloku)
                                 .arg(double(kayitBayt) / okurBloku, 0, 'f', 1)
                                 .arg(ornek)
                                 .arg(ornek.size());
        // Ruling P12: ~400; kesim yalnız gövde bloğu başında olur, son sayfanın dipnotları ve ayracı taşabilir.
        QVERIFY2(enBuyukToggle <= TOGGLE_BLOK_SINIRI + 16, qPrintable(QString::number(enBuyukToggle)));

        // Son bölüm okunur: yalnız ekleme (ve başlık güncellemesi), silme ve taşıma yok.
        m_depo->yerelYaz(okunan_bolum::NS, okunan_bolum::anahtar(SOZLER, n - 1),
            QJsonObject{{u"bookId"_s, SOZLER}, {u"bolum"_s, n - 1}, {u"ilk"_s, 1.0}, {u"son"_s, 2.0}}, HLC);
        auto veri = SayfaYazici::kitapVerisi(*m_depo, *m_kulliyat, SOZLER, &hata);
        QVERIFY2(veri, qPrintable(hata));
        QStringList t = turler(bekleyenIslemler(sayfa, *veri));
        qInfo() << "son bölüm: ekleme" << t.count(u"insert_blocks"_s) << "güncelleme" << t.count(u"update_block"_s)
                << "taşıma" << t.count(u"move_block"_s) << "silme" << t.count(u"delete_block"_s);
        QCOMPARE(t.count(u"delete_block"_s), 0);
        QCOMPARE(t.count(u"move_block"_s), 0);
        isler(u"son bölüm"_s);

        // Uzun koşunun sonlarına not: bölünme taşımayla (küçük parça taşınır), silmesiz.
        const Bolum orta = m_kulliyat->bolum(*kitap, n - 1);
        const int nokta = int(orta.metin.indexOf(u". "_s, orta.metin.size() * 7 / 10));
        QVERIFY(nokta > 30);
        Isaret i;
        i.anahtar = u"44444444-4444-4444-8444-444444444444"_s;
        i.kitap = SOZLER;
        i.bolum = n - 1;
        i.bas = nokta - 20;
        i.son = nokta - 2;
        i.secili = orta.metin.mid(i.bas, i.son - i.bas);
        i.notMetni = u"Ortada not"_s;
        i.olusturma = 1765000000700;
        m_depo->yerelYaz(u"not"_s, i.anahtar, i.belge(), u"1765000000700-0000-sinama"_s);
        veri = SayfaYazici::kitapVerisi(*m_depo, *m_kulliyat, SOZLER, &hata);
        QVERIFY2(veri, qPrintable(hata));
        t = turler(bekleyenIslemler(sayfa, *veri));
        qInfo() << "sonlarda bölünme: ekleme" << t.count(u"insert_blocks"_s) << "güncelleme" << t.count(u"update_block"_s)
                << "taşıma" << t.count(u"move_block"_s) << "silme" << t.count(u"delete_block"_s);
        QCOMPARE(t.count(u"delete_block"_s), 0);
        QVERIFY2(t.count(u"move_block"_s) <= TOGGLE_BLOK_SINIRI / 2 + 2, qPrintable(QString::number(t.count(u"move_block"_s))));
        // Nesne geçmişi: bölünmenin motor veri dizinine etkisi; kayıt yalnız değişen parçalarıyla yazılır.
        const QJsonObject onceki = oku(sayfa).value(u"properties"_s).toObject();
        const qint64 dizin0 = motorDiziniBoyutu();
        isler(u"sonlarda bölünme"_s);
        const qint64 dizin1 = motorDiziniBoyutu();
        const QJsonObject sonraki = oku(sayfa).value(u"properties"_s).toObject();
        int degisenParca = 0;
        qint64 yazilanBayt = 0;
        for (int p = 0; p < EslemeKaydi::PARCA_SAYISI; ++p) {
            const QString a = EslemeKaydi::parcaAnahtari(p);
            if (onceki.value(a) == sonraki.value(a)) continue;
            ++degisenParca;
            yazilanBayt += sonraki.value(a).toString().toUtf8().size();
        }
        qInfo().noquote() << u"bölünme: kayıt %1 bayt, değişen parça %2/%3 (%4 bayt yazıldı); motor dizini +%5 bayt"_s
                                 .arg(kayitBoyutu(oku(sayfa)))
                                 .arg(degisenParca)
                                 .arg(EslemeKaydi::PARCA_SAYISI)
                                 .arg(yazilanBayt)
                                 .arg(dizin1 - dizin0);
        QVERIFY(degisenParca < EslemeKaydi::PARCA_SAYISI / 2);
        QVERIFY(bekleyenIslemler(sayfa, *veri).isEmpty());
    }

    void test_cope_atilan_sayfa_kullanilmaz()
    {
        // Önbellekteki sayfa çöpe atılmış: kullanılmaz, yeni sayfa oluşur (aynı Idempotency-Key eskisini döndürmez).
        QString hata;
        const QString eski = m_durum.value(u"anytype.sayfa."_s + SOZLER);
        QVERIFY(!eski.isEmpty());
        QVERIFY2(m_i->istek("DELETE", u"/v2/spaces/%1/objects/%2"_s.arg(m_alan, eski), std::nullopt, &hata), qPrintable(hata));
        const QJsonObject o = oku(eski);
        qInfo().noquote() << "çöpteki nesne alanları:" << o.keys().join(u',') << "özellikler:"
                          << o.value(u"properties"_s).toObject().keys().join(u',');
        // İkinci sayfa (öbür cihaz) da çöpe: arama hiçbirini bulmasın, önbellek kalsın.
        for (const QJsonValue& v : m_i->ara(m_alan, u"okur_kitap"_s, u"okur_kitap_kimligi = \"%1\""_s.arg(SOZLER), &hata)) {
            const QString id = v.toObject().value(u"id"_s).toString();
            if (id != eski) m_i->istek("DELETE", u"/v2/spaces/%1/objects/%2"_s.arg(m_alan, id), std::nullopt, &hata);
        }
        QElapsedTimer t;
        t.start();
        while (!m_i->ara(m_alan, u"okur_kitap"_s, u"okur_kitap_kimligi = \"%1\""_s.arg(SOZLER), &hata).isEmpty()
               && t.elapsed() < 10000)
            QTest::qWait(250);
        qInfo() << "çöpe atıldıktan sonra arama:"
                << m_i->ara(m_alan, u"okur_kitap"_s, u"okur_kitap_kimligi = \"%1\""_s.arg(SOZLER), &hata).size() << "sonuç";
        m_durum.insert(u"anytype.sayfa."_s + SOZLER, eski);
        SayfaYazici yazici(baglam());
        QVERIFY2(yazici.yaz(*m_i, m_alan, SOZLER, &hata), qPrintable(hata));
        QVERIFY(yazici.sayfa() != eski);
        QVERIFY(!oku(yazici.sayfa()).value(u"blocks"_s).toArray().isEmpty());
    }

    void test_tur_ve_hiza_guncellenir()
    {
        // Minor 6: update_block türü ve hizayı değiştirir (motor kabul eder, geri okunur); toggle çocukluyken de
        // paragrafa döner. Sayfada: kullanıcı bir kitap metni bloğunun türünü/hizasını değiştirince Okur düzeltir.
        QString hata;
        const QString nesne = m_i->nesneOlustur(m_alan,
            QJsonObject{{u"type"_s, u"okur_kitap"_s}, {u"properties"_s, QJsonObject{{u"name"_s, u"Tür sınaması"_s}}}},
            u"tur-sinamasi"_s, &hata);
        QVERIFY2(!nesne.isEmpty(), qPrintable(hata));
        QStringList id;
        QVERIFY2(m_i->bloklariEkle(m_alan, nesne, {},
                     QJsonArray{QJsonObject{{u"type"_s, u"toggle"_s}, {u"text"_s, u"T"_s}},
                         QJsonObject{{u"type"_s, u"paragraph"_s}, {u"text"_s, u"Bir iki."_s}, {u"align"_s, u"justify"_s},
                             {u"relative_indent"_s, 1}}},
                     &id, &hata),
            qPrintable(hata));
        auto blok = [&](const QString& b) {
            for (const QJsonValue& v : oku(nesne).value(u"blocks"_s).toArray())
                if (v.toObject().value(u"id"_s).toString() == b) return v.toObject();
            return QJsonObject();
        };
        QCOMPARE(blok(id[1]).value(u"align"_s).toString(), u"justify"_s);
        auto guncelle = [&](const QString& b, const QJsonObject& set) {
            return m_i->yamala(m_alan, nesne, QJsonArray{QJsonObject{{u"op"_s, u"update_block"_s}, {u"id"_s, b}, {u"set"_s, set}}},
                       &hata)
                .has_value();
        };
        QVERIFY2(guncelle(id[1], QJsonObject{{u"type"_s, u"heading_3"_s}, {u"align"_s, u"center"_s}}), qPrintable(hata));
        QCOMPARE(blok(id[1]).value(u"type"_s).toString(), u"heading_3"_s);
        QCOMPARE(blok(id[1]).value(u"align"_s).toString(), u"center"_s);
        QVERIFY2(guncelle(id[1], QJsonObject{{u"type"_s, u"quote"_s}, {u"text"_s, u"Üç"_s}, {u"align"_s, u"justify"_s}}),
            qPrintable(hata));
        QCOMPARE(blok(id[1]).value(u"type"_s).toString(), u"quote"_s);
        QCOMPARE(blok(id[1]).value(u"text"_s).toString(), u"Üç"_s);
        QVERIFY2(guncelle(id[0], QJsonObject{{u"type"_s, u"paragraph"_s}}), qPrintable(hata));   // çocuklu toggle
        QCOMPARE(blok(id[0]).value(u"type"_s).toString(), u"paragraph"_s);
        QCOMPARE(blok(id[1]).value(u"indent"_s).toInt(), 1);

        // Kitap sayfasında elle tür/hiza değişikliği: sonraki yazım aslına döndürür.
        const QString sayfa = m_durum.value(u"anytype.sayfa."_s + SOZLER);
        QVERIFY(!sayfa.isEmpty());
        const auto [bloklar, kayit] = sayfaVeKayit(sayfa);
        QVERIFY(!kayit.bolumler.isEmpty() && kayit.bolumler[0].metin.size() > 1);
        const QString hedef = kayit.bolumler[0].metin[1];
        QJsonObject asil;
        for (const QJsonValue& v : bloklar)
            if (v.toObject().value(u"id"_s).toString() == hedef) asil = v.toObject();
        QVERIFY(!asil.isEmpty());
        QVERIFY2(m_i->yamala(m_alan, sayfa,
                     QJsonArray{QJsonObject{{u"op"_s, u"update_block"_s}, {u"id"_s, hedef},
                         {u"set"_s, QJsonObject{{u"type"_s, u"heading_3"_s}, {u"align"_s, u"right"_s}}}}},
                     &hata),
            qPrintable(hata));
        SayfaYazici yazici(baglam());
        QVERIFY2(yazici.yaz(*m_i, m_alan, SOZLER, &hata), qPrintable(hata));
        QJsonObject son;
        for (const QJsonValue& v : oku(sayfa).value(u"blocks"_s).toArray())
            if (v.toObject().value(u"id"_s).toString() == hedef) son = v.toObject();
        QCOMPARE(son.value(u"type"_s).toString(), asil.value(u"type"_s).toString());
        QCOMPARE(son.value(u"align"_s).toString(), asil.value(u"align"_s).toString());
        QCOMPARE(son.value(u"text"_s).toString(), asil.value(u"text"_s).toString());
    }

    void test_yeniden_isleme_siniri_iletisi()
    {
        // m4: yürütücü motorun "re-rendering work" reddini iletisinden tanır (PATCH yarıya bölünüp yeniden denenir).
        // ~2100 bloklu belgede 512 update_block: 512 × 2100 > 2^20.
        QString hata;
        const QString nesne = m_i->nesneOlustur(m_alan,
            QJsonObject{{u"type"_s, u"okur_kitap"_s}, {u"properties"_s, QJsonObject{{u"name"_s, u"Sınır sınaması"_s}}}},
            u"sinir-sinamasi"_s, &hata);
        QVERIFY2(!nesne.isEmpty(), qPrintable(hata));
        QJsonArray bloklar;
        for (int i = 0; i < 2100; ++i) bloklar << QJsonObject{{u"type"_s, u"paragraph"_s}, {u"text"_s, u"Satır %1"_s.arg(i)}};
        QStringList id;
        QVERIFY2(m_i->bloklariEkle(m_alan, nesne, {}, bloklar, &id, &hata), qPrintable(hata));
        QJsonArray islemler;
        for (int i = 0; i < SayfaYazici::ISLEM_SINIRI; ++i)
            islemler << QJsonObject{{u"op"_s, u"update_block"_s}, {u"id"_s, id[i]}, {u"set"_s, QJsonObject{{u"text"_s, u"x"_s}}}};
        QVERIFY(!m_i->yamala(m_alan, nesne, islemler, &hata).has_value());
        qInfo().noquote() << "motorun reddi:" << hata.left(200);
        QVERIFY2(hata.contains(u"re-rendering work"_s), qPrintable(hata));
        QVERIFY(AnytypeIstemcisi::uygulanmadigiKesin(hata));   // 4xx: uygulanmadı
        QVERIFY(SayfaYazici::paketBoyu(2100) < SayfaYazici::ISLEM_SINIRI);
        QJsonArray sigan;
        for (int i = 0; i < SayfaYazici::paketBoyu(2100); ++i) sigan << islemler[i];
        QVERIFY2(m_i->yamala(m_alan, nesne, sigan, &hata).has_value(), qPrintable(hata));
    }

    void test_kayit_parcasi_boyutu()
    {
        // I-5: kayıt parçası büyük bir kitapta bile birkaç yüz KB; motor 1 MB'lık metin özelliğini kabul edip aynen
        // geri verir (Düzeltme turu 1 ölçümü: 8 MB kabul, 16 MB 413 ile ret).
        QString hata;
        const QString nesne = m_i->nesneOlustur(m_alan,
            QJsonObject{{u"type"_s, u"okur_kitap"_s}, {u"properties"_s, QJsonObject{{u"name"_s, u"Boyut sınaması"_s}}}},
            u"boyut-sinamasi"_s, &hata);
        QVERIFY2(!nesne.isEmpty(), qPrintable(hata));
        QString deger;
        for (int i = 0; deger.size() < 1024 * 1024; ++i) deger += u"%1,"_s.arg(i);
        QVERIFY2(m_i->yamala(m_alan, nesne,
                     QJsonArray{QJsonObject{{u"op"_s, u"set_properties"_s},
                         {u"set"_s, QJsonObject{{EslemeKaydi::parcaAnahtari(3), deger}}}}},
                     &hata)
                     .has_value(),
            qPrintable(hata));
        QCOMPARE(oku(nesne).value(u"properties"_s).toObject().value(EslemeKaydi::parcaAnahtari(3)).toString(), deger);
    }

    // Görev 6: gerçek motorda kelime bağlantıları ve 🔤 listesi. Geri okunan metin çeviricinin çıktısıyla birebir (Aşama 0
    // bulgusu); ikinci yazım işlem göndermez.
    void test_gercek_baglanti()
    {
        QString hata;
        const QString nesne = m_i->nesneOlustur(m_alan,
            QJsonObject{{u"type"_s, u"okur_kitap"_s}, {u"properties"_s, QJsonObject{{u"name"_s, u"Kelime sınaması"_s}}}},
            u"kelime-sinamasi"_s, &hata);
        QVERIFY2(!nesne.isEmpty(), qPrintable(hata));
        auto veri = SayfaYazici::kitapVerisi(*m_depo, *m_kulliyat, SOZLER, &hata);
        QVERIFY2(veri, qPrintable(hata));
        // Okunan 1.–2. Söz'de en sık geçen anlamlı kelime.
        QHash<QString, int> say;
        for (const int b : {0, 1})
            for (const Sayfa& sf : std::as_const(veri->bolumler[b].sayfalar))
                for (const Blok& bl : sf.bloklar)
                    for (const Parca& p : bl.parcalar)
                        if (!p.anlam.isEmpty() && !p.metin.trimmed().isEmpty()) ++say[katliAnahtar(p.metin)];
        QString kelime;
        for (auto it = say.cbegin(); it != say.cend(); ++it)
            if (it.value() > say.value(kelime) || (it.value() == say.value(kelime) && it.key() < kelime)) kelime = it.key();
        QVERIFY(!kelime.isEmpty());
        const auto kelimeli = [kelime, nesne](SayfaYazici::KitapVerisi& v) {
            v.kelimeNesnesi = [kelime, nesne](const QString& y) { return y == kelime ? nesne : QString(); };
            v.bakilanKelimeler = {{kelime, kelime, nesne}, {u"özel"_s, u"[özel] *ad* & <b>"_s, nesne}};
            v.kelimeDizinTam = true;
        };
        SayfaYazici::Baglam b = baglam();
        b.veri = [this, kelimeli](const QString& k, QString* h) {
            auto v = SayfaYazici::kitapVerisi(*m_depo, *m_kulliyat, k, h);
            if (v) kelimeli(*v);
            return v;
        };
        SayfaYazici yazici(b);
        int is = 0;
        do {
            QVERIFY2(yazici.yaz(*m_i, m_alan, SOZLER, &hata), qPrintable(hata));
        } while (yazici.devamVar() && ++is < 50);
        QVERIFY(!yazici.devamVar());
        const QString sayfa = yazici.sayfa();
        kelimeli(*veri);

        auto [bloklarDizisi, kayit] = sayfaVeKayit(sayfa);
        QHash<QString, QJsonObject> bloklar;
        QStringList sira;
        for (const QJsonValue& v : std::as_const(bloklarDizisi)) {
            bloklar.insert(v.toObject().value(u"id"_s).toString(), v.toObject());
            sira << v.toObject().value(u"id"_s).toString();
        }
        const KitapSayfasiPlani plan = planla(veri->kitap, veri->bolumler, SayfaYazici::okunmusBolumler(veri->okunan, kayit),
            veri->isaretler, veri->yerImleri);
        const IcerikKaynagi ic = icerik(*veri);
        QCOMPARE(kayit.bolumler.size(), plan.bolumler.size());
        int bagli = 0, toplam = 0;
        for (int p = 0; p < plan.bolumler.size(); ++p) {
            const QJsonArray beklenen = SayfaYazici::bolumMetni(plan.bolumler[p], plan, ic);
            QCOMPARE(kayit.bolumler[p].metin.size(), beklenen.size());
            for (int m = 0; m < beklenen.size(); ++m) {
                const QString bek = beklenen[m].toObject().value(u"text"_s).toString();
                ++toplam;
                bagli += bek.contains(u"objectId="_s + nesne);
                QCOMPARE(bloklar.value(kayit.bolumler[p].metin[m]).value(u"text"_s).toString(), bek);
            }
        }
        qInfo() << "kelime" << kelime << ":" << bagli << "/" << toplam << "kitap metni bloğu bağlı";
        QVERIFY(bagli > 0);
        // kl.n: kitap metninin yazılışı ve 🔤 öğelerinin girdi anahtarları (A2-25; ASCII olmayan anahtar parçada, A2-26).
        QCOMPARE(kayit.kelimeler.nesneler, (QMap<QString, QString>{{kelime, nesne}, {u"özel"_s, nesne}}));
        // 🔤 bölümü sayfanın sonunda; metni çevirici biçimiyle aynı.
        QCOMPARE(kayit.kelimeler.liste.size(), 1);
        QCOMPARE(sira.value(sira.size() - 2), kayit.kelimeler.baslik);
        QCOMPARE(sira.last(), kayit.kelimeler.liste[0]);
        QCOMPARE(bloklar.value(kayit.kelimeler.baslik).value(u"type"_s).toString(), u"heading_3"_s);
        QCOMPARE(bloklar.value(kayit.kelimeler.baslik).value(u"text"_s).toString(), kacis(SayfaYazici::KELIME_BASLIGI));
        QCOMPARE(bloklar.value(kayit.kelimeler.liste[0]).value(u"text"_s).toString(),
            nesneBaglantisi(kelime, nesne) + SayfaYazici::KELIME_AYRACI + nesneBaglantisi(u"[özel] *ad* & <b>"_s, nesne));
        // Kitabın bölümleri okunmuş kayıtlı: bitirme kayda girer (Aşama 3), kayıt s:3.
        QVERIFY(EslemeKaydi::parcalarMetni(oku(sayfa).value(u"properties"_s).toObject()).contains(u"\\\"s\\\":3"_s));

        // İkinci yazım işlem göndermez.
        const QJsonObject o = oku(sayfa);
        const QJsonObject oz = o.value(u"properties"_s).toObject();
        QVERIFY(SayfaYazici::hesapla(plan, EslemeKaydi::parcalardan(oz), o.value(u"blocks"_s).toArray(), ic, oz).islemler.isEmpty());
        const auto durum = [](const QJsonObject& x) {
            return QString::fromUtf8(QJsonDocument(x.value(u"blocks"_s).toArray()).toJson())
                + EslemeKaydi::parcalarMetni(x.value(u"properties"_s).toObject());
        };
        const QString onceki = durum(o);
        SayfaYazici ikinci(b);
        QVERIFY2(ikinci.yaz(*m_i, m_alan, SOZLER, &hata), qPrintable(hata));
        QCOMPARE(durum(oku(sayfa)), onceki);
    }

    // Motorun (heart v0.51.15, JSON API v2) özellik biçimleri: Aşama 3'ün yazdığı değerler nasıl geri okunur (seçim, tarih,
    // 0/false), tutulmayan seçenek adı ne döner, Kitap türüne özellik op kanalıyla nasıl eklenir (K4). SahteSayfa'nın motor
    // biçimi kipi, ozellik_degeri::ayniDeger'in seçim kuralı ve okuma şemasının K5 kuralı bu davranışa göre yazıldı; motor
    // değişirse burası düşer.
    void test_motor_ozellik_bicimleri()
    {
        using ozellik_degeri::ayniDeger;
        QString hata;
        const QString alanYolu = u"/v2/spaces/"_s + QString::fromLatin1(QUrl::toPercentEncoding(m_alan));
        // Seçenekler: özellik oluşturulurken verilen adlar (create_missing_options yok).
        const auto secenekler = m_i->istek("GET", alanYolu + u"/properties/okur_durum/options"_s, std::nullopt, &hata);
        QVERIFY2(secenekler, qPrintable(hata));
        QStringList adlar;
        for (const QJsonValue& v : secenekler->value(u"data"_s).toArray()) adlar << v.toObject().value(u"name"_s).toString();
        adlar.sort();
        QCOMPARE(adlar, (QStringList{u"Bitti"_s, u"Okunuyor"_s}));
        // Aynı anahtarla ikinci kez oluşturma reddedilir (iki cihazın yarışı ikinci bir özellik doğurmaz: anahtar tekildir).
        QVERIFY(m_i->ozellikOlustur(m_alan,
                        QJsonObject{{u"key"_s, u"okur_durum"_s}, {u"name"_s, u"Durum"_s}, {u"format"_s, u"select"_s}}, &hata)
                    .isEmpty());
        QVERIFY2(hata.contains(u"already exists"_s), qPrintable(hata));
        hata.clear();

        const QString nesne = m_i->nesneOlustur(m_alan,
            QJsonObject{{u"type"_s, u"okur_kitap"_s}, {u"properties"_s, QJsonObject{{u"name"_s, u"Biçim denemesi"_s}}}},
            u"bicim-denemesi"_s, &hata);
        QVERIFY2(!nesne.isEmpty(), qPrintable(hata));
        const auto yaz = [&](const QJsonObject& set, QString* h) {
            return m_i->yamala(m_alan, nesne, QJsonArray{QJsonObject{{u"op"_s, u"set_properties"_s}, {u"set"_s, set}}}, h).has_value();
        };
        const auto ozellik = [&](const QString& ad) { return oku(nesne).value(u"properties"_s).toObject().value(ad); };
        // Yazılan ve okunan biçim: seçim tek öğeli ad dizisi; tarih milisaniyesiz; 0 ve false geri okunur.
        const QJsonObject ilk{{u"okur_durum"_s, u"Okunuyor"_s}, {u"okur_baslama"_s, u"2026-12-14T09:30:00Z"_s},
            {u"okur_ilerleme"_s, 0}, {u"okur_okuma_sayisi"_s, 3}, {u"okur_favori"_s, false}};
        QVERIFY2(yaz(ilk, &hata), qPrintable(hata));
        QJsonObject okunan = oku(nesne).value(u"properties"_s).toObject();
        QCOMPARE(okunan.value(u"okur_durum"_s), QJsonValue(QJsonArray{u"Okunuyor"_s}));
        QCOMPARE(okunan.value(u"okur_baslama"_s), QJsonValue(u"2026-12-14T09:30:00Z"_s));
        QCOMPARE(okunan.value(u"okur_ilerleme"_s), QJsonValue(0));
        QCOMPARE(okunan.value(u"okur_okuma_sayisi"_s), QJsonValue(3));
        QCOMPARE(okunan.value(u"okur_favori"_s), QJsonValue(false));
        for (auto it = ilk.begin(); it != ilk.end(); ++it)
            QVERIFY2(ayniDeger(okunan.value(it.key()), it.value()), qPrintable(it.key()));   // "elle değişti" sayılmaz (C2)
        // Milisaniyeli yazılan tarih de milisaniyesiz okunur; yalnız gün yazılırsa gece yarısı (UTC).
        QVERIFY2(yaz({{u"okur_baslama"_s, u"2026-12-15T10:00:00.000Z"_s}}, &hata), qPrintable(hata));
        QCOMPARE(ozellik(u"okur_baslama"_s), QJsonValue(u"2026-12-15T10:00:00Z"_s));
        QVERIFY2(yaz({{u"okur_baslama"_s, u"2026-12-16"_s}}, &hata), qPrintable(hata));
        QCOMPARE(ozellik(u"okur_baslama"_s), QJsonValue(u"2026-12-16T00:00:00Z"_s));
        // Öbür seçenek; true ve sıfırdan farklı sayı.
        QVERIFY2(yaz({{u"okur_durum"_s, u"Bitti"_s}, {u"okur_favori"_s, true}, {u"okur_ilerleme"_s, 34}}, &hata), qPrintable(hata));
        okunan = oku(nesne).value(u"properties"_s).toObject();
        QCOMPARE(okunan.value(u"okur_durum"_s), QJsonValue(QJsonArray{u"Bitti"_s}));
        QCOMPARE(okunan.value(u"okur_favori"_s), QJsonValue(true));
        QCOMPARE(okunan.value(u"okur_ilerleme"_s), QJsonValue(34));
        // K5'in dayanağı: özelliğin tutmadığı seçenek adı reddedilir ve aynı istekteki öbür özellik de yazılmaz.
        QVERIFY(!yaz({{u"okur_durum"_s, u"Yok"_s}, {u"okur_ilerleme"_s, 55}}, &hata));
        qInfo().noquote() << "olmayan seçeneğin reddi:" << hata;
        // Sahte sayfa aynı iletiyi verir (SahteSayfa.h set_properties); yazıcı kaydı bu ret üzerine özelliksiz yazar.
        QVERIFY2(hata.startsWith(u"JSON API PATCH /v2/"_s)
                     && hata.contains(u": HTTP 400 validation_failed: option does not exist [ops[0].set.okur_durum: property "
                                       "\"okur_durum\" has no option named \"Yok\", and this request did not ask to create one"_s),
            qPrintable(hata));
        QVERIFY(AnytypeIstemcisi::uygulanmadigiKesin(hata));
        hata.clear();
        okunan = oku(nesne).value(u"properties"_s).toObject();
        QCOMPARE(okunan.value(u"okur_durum"_s), QJsonValue(QJsonArray{u"Bitti"_s}));
        QCOMPARE(okunan.value(u"okur_ilerleme"_s), QJsonValue(34));
        // Boş dize seçim olarak reddedilir; nesne biçimi ({"name":…}) kabul edilir ama değeri SİLER: Okur hiç kullanmaz.
        QVERIFY(!yaz({{u"okur_durum"_s, QString()}}, &hata));
        hata.clear();
        QVERIFY2(yaz({{u"okur_durum"_s, QJsonObject{{u"name"_s, u"Okunuyor"_s}}}}, &hata), qPrintable(hata));
        QCOMPARE(ozellik(u"okur_durum"_s), QJsonValue(QJsonArray{}));
        QVERIFY(ozellik_degeri::bos(ozellik(u"okur_durum"_s)));

        // K4: Kitap türüne op kanalıyla ekleme; türün öbür özellikleri durur, tekrarı zararsızdır.
        const auto tur = [&] {
            QString h;
            const auto t = m_i->istek("GET", alanYolu + u"/types/okur_kitap"_s, std::nullopt, &h);
            return t ? QString::fromUtf8(QJsonDocument(*t).toJson(QJsonDocument::Compact)) : u"<hata> "_s + h;
        };
        const QString once = tur();
        qInfo().noquote() << "Kitap türü (ekleme öncesi):" << once.left(3000);
        QVERIFY(once.contains(u"okur_kitap_kimligi"_s) && once.contains(u"okur_ilerleme"_s));
        QVERIFY(!once.contains(u"okur_durum"_s));
        QVERIFY2(m_i->tureOzellikEkle(m_alan, u"okur_kitap"_s, u"okur_durum"_s, u"featured"_s, &hata), qPrintable(hata));
        const QString sonra = tur();
        qInfo().noquote() << "Kitap türü (ekleme sonrası):" << sonra.left(3000);
        QVERIFY(sonra.contains(u"okur_durum"_s));
        for (const char* k : {"okur_kitap_kimligi", "okur_yazar", "okur_ilerleme", "okur_esleme", "okur_esleme_15", "okur_kelime_sayisi"})
            QVERIFY2(sonra.contains(QLatin1String(k)), k);
        QVERIFY2(m_i->tureOzellikEkle(m_alan, u"okur_kitap"_s, u"okur_durum"_s, u"featured"_s, &hata), qPrintable(hata));
        QCOMPARE(tur().count(u"okur_durum"_s), sonra.count(u"okur_durum"_s));
    }

    // Okuma günlüğü ve özellikler gerçek motorda: iki günün (birinde iki cihazın) okuması ve kitabın bitişi → 📖 başlığı ve ay
    // bloğu, satırlar birebir; Durum "Bitti", bitirme tarihi, okuma sayısı; her anahtar geri okunur, ikinci yazım işlem
    // göndermez, elle değişmiş özellik çıkmaz (C2). Durum elle "Okunuyor" yapılınca bir daha yazılmaz.
    void test_gercek_gunluk_ve_ozellikler()
    {
        QString hata;
        m_gunlukA = std::make_unique<Depo>(m_dizin->filePath(u"gunluk-a.sqlite"_s));
        QVERIFY(m_gunlukA->ac());
        Depo& d = *m_gunlukA;
        m_bitis = an(2026, 12, 16, 22, 10);
        okumaYaz(d, u"2026-12-14"_s, u"cihaz-a"_s, an(2026, 12, 14, 9, 30), 25, 0, 0);
        okumaYaz(d, u"2026-12-14"_s, u"cihaz-b"_s, an(2026, 12, 14, 21, 0), 10, 0, 1);
        okumaYaz(d, u"2026-12-16"_s, u"cihaz-a"_s, an(2026, 12, 16, 21, 30), 40, 1, 2);
        d.yerelYaz(okunan_bolum::NS, okunan_bolum::anahtar(GUNLUK_KITABI, 0),
            QJsonObject{{u"bookId"_s, GUNLUK_KITABI}, {u"bolum"_s, 0}, {u"ilk"_s, double(an(2026, 12, 14, 9, 30))},
                {u"son"_s, double(an(2026, 12, 14, 9, 55))}},
            HLC);
        d.yerelYaz(u"kitap"_s, GUNLUK_KITABI,
            QJsonObject{{u"readingProgress"_s, 1.0}, {u"locatorJson"_s, QJsonValue::Null}, {u"lastReadTime"_s, double(m_bitis)},
                {u"isFavorite"_s, true}, {u"rafta"_s, true}},
            HLC);
        m_gunlukSayfa = gunlukYaz(d, m_gunlukDurumA, &hata);
        QVERIFY2(!m_gunlukSayfa.isEmpty(), qPrintable(hata));

        const auto veri = gunlukVerisi(d, &hata);
        QVERIFY2(veri, qPrintable(hata));
        QJsonObject nesne = oku(m_gunlukSayfa);
        QJsonObject oz = nesne.value(u"properties"_s).toObject();
        EslemeKaydi kayit = EslemeKaydi::parcalardan(oz);
        QVERIFY(!kayit.bozuk && !kayit.eksikParca && !kayit.gunlukEksik());
        QVERIFY(kayit.elle.isEmpty());
        // Günlük: başlık ve Aralık bloğu, satırlar birebir.
        QCOMPARE(kayit.gunluk.aylar.keys(), QStringList{u"2026-12"_s});
        const QString aralik = ayMetni(*veri, kayit, u"2026-12"_s);
        qInfo().noquote() << "ay bloğu:" << aralik;
        QCOMPARE(aralik.count(u'\n'), 1);
        QVERIFY2(aralik.startsWith(kacis(u"14 Ara 2026 · 35 dk · "_s)), qPrintable(aralik));
        QVERIFY2(aralik.contains(u'\n' + kacis(u"16 Ara 2026 · 40 dk · "_s)) && aralik.endsWith(kacis(u" · Kitabı bitirdin"_s)),
            qPrintable(aralik));
        QCOMPARE(gunlukMetinleri(kayit, nesne.value(u"blocks"_s).toArray()), (QStringList{kacis(SayfaYazici::GUNLUK_BASLIGI), aralik}));
        QCOMPARE(metinSayisi(nesne.value(u"blocks"_s).toArray(), kacis(SayfaYazici::GUNLUK_BASLIGI)), 1);
        QCOMPARE(kayit.katkilar().value(u"2026-12-14"_s).size(), 2);
        QCOMPARE(kayit.bitirmeler.size(), 1);
        QCOMPARE(kayit.bitirmeler.first().an, m_bitis);
        // Özellikler: her anahtar geri okunur.
        QCOMPARE(oz.value(u"okur_durum"_s), QJsonValue(QJsonArray{u"Bitti"_s}));
        QCOMPARE(oz.value(u"okur_bitirme"_s).toString(), kisa_tarih::rfc3339(m_bitis));
        QVERIFY(QDateTime::fromString(oz.value(u"okur_bitirme"_s).toString(), Qt::ISODate).isValid());   // RFC 3339
        QCOMPARE(oz.value(u"okur_okuma_sayisi"_s).toInt(), 1);
        QCOMPARE(oz.value(u"okur_ilerleme"_s).toInt(), 100);
        QCOMPARE(oz.value(u"okur_baslama"_s).toString(), kisa_tarih::rfc3339(an(2026, 12, 14, 9, 30)));
        QCOMPARE(oz.value(u"okur_son_okuma"_s).toString(), kisa_tarih::rfc3339(m_bitis));
        QCOMPARE(oz.value(u"okur_favori"_s), QJsonValue(true));
        for (const char* k : {"okur_not_sayisi", "okur_vurgu_sayisi", "okur_yer_imi_sayisi", "okur_kelime_sayisi"})
            QVERIFY2(oz.value(QLatin1String(k)).isDouble() && oz.value(QLatin1String(k)).toInt() == 0, k);
        for (auto it = kayit.ozellikler.begin(); it != kayit.ozellikler.end(); ++it)
            QVERIFY2(ozellik_degeri::ayniDeger(oz.value(it.key()), it.value()), qPrintable(it.key()));
        // İkinci yazım: işlem yok, sayfa aynı.
        const QList<QJsonObject> bekleyen = gunlukBekleyen(d);
        QVERIFY2(bekleyen.isEmpty(), qPrintable(QString::fromUtf8(QJsonDocument(QJsonArray::fromVariantList([&] {
            QVariantList l;
            for (const QJsonObject& o : bekleyen) l << o.toVariantMap();
            return l;
        }())).toJson()).left(2000)));
        const QByteArray onceki = QJsonDocument(nesne).toJson();
        QCOMPARE(gunlukYaz(d, m_gunlukDurumA, &hata), m_gunlukSayfa);
        QCOMPARE(QJsonDocument(oku(m_gunlukSayfa)).toJson(), onceki);
        // Kullanıcı Durum'u elle değiştirir: bir daha yazılmaz; öbür özellikler yazılmaya devam eder.
        QVERIFY2(m_i->yamala(m_alan, m_gunlukSayfa,
                         QJsonArray{QJsonObject{{u"op"_s, u"set_properties"_s}, {u"set"_s, QJsonObject{{u"okur_durum"_s, u"Okunuyor"_s}}}}}, &hata)
                     .has_value(),
            qPrintable(hata));
        d.yerelYaz(u"kitap"_s, GUNLUK_KITABI,
            QJsonObject{{u"readingProgress"_s, 1.0}, {u"locatorJson"_s, QJsonValue::Null}, {u"lastReadTime"_s, double(m_bitis)},
                {u"isFavorite"_s, false}, {u"rafta"_s, true}},
            u"1765000000001-0000-sinama"_s);
        QCOMPARE(gunlukYaz(d, m_gunlukDurumA, &hata), m_gunlukSayfa);
        oz = oku(m_gunlukSayfa).value(u"properties"_s).toObject();
        QCOMPARE(oz.value(u"okur_durum"_s), QJsonValue(QJsonArray{u"Okunuyor"_s}));
        QCOMPARE(oz.value(u"okur_favori"_s), QJsonValue(false));
        kayit = EslemeKaydi::parcalardan(oz);
        QCOMPARE(kayit.elle, QStringList{u"okur_durum"_s});
        QVERIFY(gunlukBekleyen(d).isEmpty());
    }

    // A3-17 gerçek motorda: ay girdisini taşıyan kayıt parçası kaybolur → onarım yazımı günlüğe dokunmaz, bitirmeyi korur →
    // sonraki yazım sayfadaki (sahipsiz kalmış) ay bloğunu benimser: metni motorun geri okuduğu hâliyle de birebir tutar, ay
    // ikinci kez yazılmaz.
    void test_onarimdan_sonra_ay_blogu_motorda_benimsenir()
    {
        QVERIFY(!m_gunlukSayfa.isEmpty());
        QString hata;
        Depo& d = *m_gunlukA;
        QJsonObject nesne = oku(m_gunlukSayfa);
        const EslemeKaydi once = EslemeKaydi::parcalardan(nesne.value(u"properties"_s).toObject());
        const QString blok = once.gunluk.aylar.value(u"2026-12"_s).blok;
        QVERIFY(!blok.isEmpty());
        QString ayinMetni;
        for (const QJsonValue& v : nesne.value(u"blocks"_s).toArray())
            if (v.toObject().value(u"id"_s).toString() == blok) ayinMetni = v.toObject().value(u"text"_s).toString();
        QVERIFY(!ayinMetni.isEmpty());
        // Sayfada günlük bir kez: başlık ve ayın metni (kaybolan parça bölüm kayıtlarını da taşıyabilir; o bölümlerin
        // onarımı Aşama 1–2'nin konusu, burada yalnız günlük izlenir).
        const auto gunlukBirKez = [&](const QJsonObject& n) {
            const QJsonArray b = n.value(u"blocks"_s).toArray();
            return metinSayisi(b, kacis(SayfaYazici::GUNLUK_BASLIGI)) == 1 && metinSayisi(b, ayinMetni) == 1;
        };
        QVERIFY(gunlukBirKez(nesne));
        QString parca;
        for (int i = 1; i < EslemeKaydi::PARCA_SAYISI && parca.isEmpty(); ++i) {
            const QString a = EslemeKaydi::parcaAnahtari(i);
            if (QJsonDocument::fromJson(nesne.value(u"properties"_s).toObject().value(a).toString().toUtf8())
                    .object().value(u"a"_s).toObject().contains(u"2026-12"_s))
                parca = a;
        }
        QVERIFY(!parca.isEmpty());
        QVERIFY2(m_i->yamala(m_alan, m_gunlukSayfa,
                         QJsonArray{QJsonObject{{u"op"_s, u"set_properties"_s}, {u"set"_s, QJsonObject{{parca, QString()}}}}}, &hata)
                     .has_value(),
            qPrintable(hata));
        EslemeKaydi eksik = EslemeKaydi::parcalardan(oku(m_gunlukSayfa).value(u"properties"_s).toObject());
        QVERIFY(eksik.eksikParca && !eksik.bozuk);
        // Onarım yazımı.
        QCOMPARE(gunlukYaz(d, m_gunlukDurumA, &hata), m_gunlukSayfa);
        nesne = oku(m_gunlukSayfa);
        const EslemeKaydi onarilan = EslemeKaydi::parcalardan(nesne.value(u"properties"_s).toObject());
        QVERIFY(!onarilan.eksikParca && !onarilan.bozuk);
        QCOMPARE(onarilan.bitirmeler, once.bitirmeler);
        QCOMPARE(onarilan.gunluk.baslik, once.gunluk.baslik);
        QVERIFY(!onarilan.gunluk.aylar.contains(u"2026-12"_s));   // ayın girdisi kayboldu; bloğu sayfada sahipsiz
        QVERIFY(gunlukBirKez(nesne));
        // Sonraki yazım: benimser.
        QCOMPARE(gunlukYaz(d, m_gunlukDurumA, &hata), m_gunlukSayfa);
        nesne = oku(m_gunlukSayfa);
        const EslemeKaydi sonra = EslemeKaydi::parcalardan(nesne.value(u"properties"_s).toObject());
        QCOMPARE(sonra.gunluk.aylar.value(u"2026-12"_s).blok, blok);
        QVERIFY(gunlukBirKez(nesne));
        QCOMPARE(sonra.katkilar(), once.katkilar());
        QCOMPARE(sonra.bitirmeler, once.bitirmeler);
        QVERIFY(gunlukBekleyen(d).isEmpty());
    }

    // İkinci cihaz (yerelinde yalnız kendi günü var) aynı sayfaya yazar: ilk cihazın günleri ve süreleri durur, yeni gün
    // eklenir; ilk cihaz yeniden yazınca ikincinin gününü silmez.
    void test_ikinci_cihaz_gunlugu_silmez()
    {
        QVERIFY(!m_gunlukSayfa.isEmpty());
        QString hata;
        m_gunlukB = std::make_unique<Depo>(m_dizin->filePath(u"gunluk-b.sqlite"_s));
        QVERIFY(m_gunlukB->ac());
        Depo& b = *m_gunlukB;
        okumaYaz(b, u"2026-12-20"_s, u"cihaz-c"_s, an(2026, 12, 20, 8, 0), 15, 2, 2);
        // Okur'un eşitlenen öbür verisi (okunan bölüm, kitap durumu) iki cihazda aynıdır; okuma kaydı henüz gelmemiştir.
        b.yerelYaz(okunan_bolum::NS, okunan_bolum::anahtar(GUNLUK_KITABI, 0),
            QJsonObject{{u"bookId"_s, GUNLUK_KITABI}, {u"bolum"_s, 0}, {u"ilk"_s, double(an(2026, 12, 14, 9, 30))},
                {u"son"_s, double(an(2026, 12, 14, 9, 55))}},
            HLC);
        b.yerelYaz(u"kitap"_s, GUNLUK_KITABI,
            QJsonObject{{u"readingProgress"_s, 1.0}, {u"locatorJson"_s, QJsonValue::Null}, {u"lastReadTime"_s, double(m_bitis)},
                {u"isFavorite"_s, false}, {u"rafta"_s, true}},
            HLC);
        const EslemeKaydi once = EslemeKaydi::parcalardan(oku(m_gunlukSayfa).value(u"properties"_s).toObject());
        QCOMPARE(gunlukYaz(b, m_gunlukDurumB, &hata), m_gunlukSayfa);
        QJsonObject nesne = oku(m_gunlukSayfa);
        EslemeKaydi kayit = EslemeKaydi::parcalardan(nesne.value(u"properties"_s).toObject());
        // İlk cihazın katkıları kayıtta olduğu gibi; ikincinin günü eklendi.
        for (const QString& gun : {u"2026-12-14"_s, u"2026-12-16"_s}) QCOMPARE(kayit.katkilar().value(gun), once.katkilar().value(gun));
        QCOMPARE(kayit.katkilar().value(u"2026-12-20"_s).size(), 1);
        QCOMPARE(kayit.gunluk.aylar.value(u"2026-12"_s).blok, once.gunluk.aylar.value(u"2026-12"_s).blok);
        QCOMPARE(kayit.bitirmeler, once.bitirmeler);
        const auto veriB = gunlukVerisi(b, &hata);
        QVERIFY2(veriB, qPrintable(hata));
        const QString aralik = ayMetni(*veriB, kayit, u"2026-12"_s);
        QCOMPARE(aralik.count(u'\n'), 2);
        QVERIFY2(aralik.startsWith(kacis(u"14 Ara 2026 · 35 dk · "_s)) && aralik.contains(u'\n' + kacis(u"16 Ara 2026 · 40 dk · "_s))
                     && aralik.contains(u'\n' + kacis(u"20 Ara 2026 · 15 dk · "_s)),
            qPrintable(aralik));
        QCOMPARE(gunlukMetinleri(kayit, nesne.value(u"blocks"_s).toArray()), (QStringList{kacis(SayfaYazici::GUNLUK_BASLIGI), aralik}));
        QCOMPARE(metinSayisi(nesne.value(u"blocks"_s).toArray(), kacis(SayfaYazici::GUNLUK_BASLIGI)), 1);
        QVERIFY(gunlukBekleyen(b).isEmpty());
        // İlk cihaz yeniden yazar (20 Ara yerelinde yok): gün silinmez, işlem yok.
        QVERIFY(gunlukBekleyen(*m_gunlukA).isEmpty());
        const QByteArray onceki = QJsonDocument(nesne).toJson();
        QCOMPARE(gunlukYaz(*m_gunlukA, m_gunlukDurumA, &hata), m_gunlukSayfa);
        QCOMPARE(QJsonDocument(oku(m_gunlukSayfa)).toJson(), onceki);
    }

    // Görev 5 düzeltme 2 gerçek motorda: Okur açıkken "Bitti" seçeneği silinmiş. Durum'u taşıyan yama 400 alır; kayıt
    // özelliksiz yazılır, aynı gün art arda okunsa da ay ve bölümler ikilenmez. Seçenek gelince özellikler de yazılır.
    // (Seçeneği sildiği için son sınama.)
    void test_silinen_durum_seceneginde_sayfa_ikilenmez()
    {
        QVERIFY(!m_gunlukSayfa.isEmpty());
        QString hata;
        const QString alanYolu = u"/v2/spaces/"_s + QString::fromLatin1(QUrl::toPercentEncoding(m_alan));
        // Günlüklü eski sayfa çöpe: yeni sayfa açılsın.
        QVERIFY2(m_i->istek("DELETE", alanYolu + u"/objects/"_s + m_gunlukSayfa, std::nullopt, &hata), qPrintable(hata));
        QTRY_VERIFY_WITH_TIMEOUT(
            m_i->ara(m_alan, u"okur_kitap"_s, u"okur_kitap_kimligi = \"%1\""_s.arg(GUNLUK_KITABI), &hata).isEmpty(), 10000);
        const auto secenekler = [&] {
            QString h;
            const auto y = m_i->istek("GET", alanYolu + u"/properties/okur_durum/options"_s, std::nullopt, &h);
            QStringList l;
            for (const QJsonValue& v : y ? y->value(u"data"_s).toArray() : QJsonArray()) l << v.toObject().value(u"name"_s).toString();
            return l;
        };
        // Seçeneği silmek yalnız v1'de var (özellik ve seçenek kimlikleriyle).
        const QString v1 = u"/v1/spaces/"_s + QString::fromLatin1(QUrl::toPercentEncoding(m_alan)) + u"/properties"_s;
        const auto kimlik = [&](const QString& yol, const QString& alan, const QString& deger) {
            const auto y = m_i->istek("GET", yol, std::nullopt, &hata, {{u"limit"_s, u"100"_s}});
            for (const QJsonValue& v : y ? y->value(u"data"_s).toArray() : QJsonArray())
                if (v.toObject().value(alan).toString() == deger) return v.toObject().value(u"id"_s).toString();
            return QString();
        };
        const QString durumOzelligi = kimlik(v1, u"key"_s, u"okur_durum"_s);
        QVERIFY2(!durumOzelligi.isEmpty(), qPrintable(hata));
        const QString etiketler = v1 + u'/' + durumOzelligi + u"/tags"_s, bitti = kimlik(etiketler, u"name"_s, u"Bitti"_s);
        QVERIFY2(!bitti.isEmpty(), qPrintable(hata));
        QVERIFY2(m_i->istek("DELETE", etiketler + u'/' + bitti, std::nullopt, &hata), qPrintable(hata));
        QTRY_VERIFY_WITH_TIMEOUT(!secenekler().contains(u"Bitti"_s), 10000);
        hata.clear();

        Depo d(m_dizin->filePath(u"gunluk-c.sqlite"_s));
        QVERIFY(d.ac());
        d.yerelYaz(okunan_bolum::NS, okunan_bolum::anahtar(GUNLUK_KITABI, 0),
            QJsonObject{{u"bookId"_s, GUNLUK_KITABI}, {u"bolum"_s, 0}, {u"ilk"_s, double(an(2026, 12, 14, 9, 30))},
                {u"son"_s, double(an(2026, 12, 14, 9, 55))}},
            HLC);
        QHash<QString, QString> durum{{u"anytype.sayfa."_s + GUNLUK_KITABI, m_gunlukSayfa}};
        QString sayfa;
        qsizetype blokSayisi = 0;
        for (const int dakika : {10, 20, 30, 40}) {   // aynı gün okudukça
            okumaYaz(d, u"2026-12-14"_s, u"cihaz-a"_s, an(2026, 12, 14, 9, 30), dakika, 0, 0);
            QVERIFY(gunlukYaz(d, durum, &hata).isEmpty());
            QVERIFY2(hata.contains(u"HTTP 400"_s) && hata.contains(u"Bitti"_s), qPrintable(hata));
            sayfa = durum.value(u"anytype.sayfa."_s + GUNLUK_KITABI);
            QVERIFY(!sayfa.isEmpty() && sayfa != m_gunlukSayfa);
            const auto [bloklar, kayit] = sayfaVeKayit(sayfa);
            QCOMPARE(kayit.gunluk.aylar.keys(), QStringList{u"2026-12"_s});
            const auto veri = gunlukVerisi(d, &hata);
            QVERIFY2(veri, qPrintable(hata));
            const QString ay = ayMetni(*veri, kayit, u"2026-12"_s);
            QVERIFY2(ay.contains(u"%1 dk"_s.arg(dakika)), qPrintable(ay));
            QCOMPARE(gunlukMetinleri(kayit, bloklar), (QStringList{kacis(SayfaYazici::GUNLUK_BASLIGI), ay}));
            if (blokSayisi == 0) blokSayisi = bloklar.size();
            QCOMPARE(bloklar.size(), blokSayisi);
            QVERIFY(kayit.elle.isEmpty() && kayit.ozellikler.isEmpty());
        }
        // Seçenek geri gelince iş tamamlanır; hiçbir özellik elle değişmiş sayılmaz.
        QVERIFY2(m_i->istek("POST", etiketler, QJsonObject{{u"name"_s, u"Bitti"_s}, {u"color"_s, u"lime"_s}}, &hata), qPrintable(hata));
        QTRY_VERIFY_WITH_TIMEOUT(secenekler().contains(u"Bitti"_s), 10000);
        QCOMPARE(gunlukYaz(d, durum, &hata), sayfa);
        const QJsonObject oz = oku(sayfa).value(u"properties"_s).toObject();
        QCOMPARE(oz.value(u"okur_durum"_s), QJsonValue(QJsonArray{u"Bitti"_s}));
        const auto [bloklar, kayit] = sayfaVeKayit(sayfa);
        QVERIFY(kayit.elle.isEmpty());
        QCOMPARE(kayit.ozellikler.value(u"okur_durum"_s).toString(), u"Bitti"_s);
        QCOMPARE(bloklar.size(), blokSayisi);
    }
};

QTEST_GUILESS_MAIN(TstAnytypeSayfaMotor)
#include "tst_anytype_sayfa_motor.moc"
