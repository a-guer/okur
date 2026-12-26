// Kendiliğinden eşitleme ve ilk aktarım (Task 7). Motorsuz bölüm: gerçek AnytypeServisi (iş parçacığı, kalıcı kuyruk) ve
// Depo, işleri sayan sahte işleyicilerle. Motorlu bölüm (KELAM_ANYTYPE_MOTORU yoksa QSKIP; LocalOnly): ilk aktarım,
// sunucudan gelen silme, kesinti, değişmeyen sayfada sessizlik. KELAM_ANYTYPE_OLCUM=1: 50 kitaplık çekme ölçümü.

#include "arayuz/AnytypeEsitleyici.h"
#include "arayuz/AnytypeServisi.h"
#include "arayuz/AnytypeVekili.h"
#include "arayuz/VeriServisi.h"
#include "arayuz/VeriVekili.h"
#include "cekirdek/Kaynaklar.h"
#include "cekirdek/anytype/AnytypeIstemcisi.h"
#include "cekirdek/anytype/HerkulAnlamlari.h"
#include "cekirdek/anytype/KelimeYazici.h"
#include "cekirdek/anytype/LugatKoleksiyonu.h"
#include "cekirdek/arama/Katlama.h"
#include "cekirdek/anytype/DefterKaydi.h"
#include "cekirdek/anytype/EslemeKaydi.h"
#include "cekirdek/anytype/KelimeDurumlari.h"
#include "cekirdek/anytype/KitapSayfasiPlani.h"
#include "cekirdek/anytype/NotEsitleyici.h"
#include "cekirdek/anytype/OturumDenetcisi.h"
#include "cekirdek/anytype/SayfaAgaci.h"
#include "cekirdek/anytype/SayfaYazici.h"
#include "cekirdek/depo/Depo.h"
#include "cekirdek/depo/Hlc.h"
#include "cekirdek/hesap/SirDeposu.h"
#include "cekirdek/isaret/IsaretBelgeleri.h"
#include "cekirdek/konum/Konum.h"
#include "cekirdek/kulliyat/Kulliyat.h"
#include "cekirdek/okuma/OkunanBolumler.h"
#include "cekirdek/okuma/Yazicilar.h"
#include "cekirdek/sozluk/SozlukBelgeleri.h"
#include "yardimci/SahteHttpSunucusu.h"
#include "yardimci/Varlik.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMutex>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QThread>
#include <QUuid>
#include <QtTest>

#include "cekirdek/isaret/IsaretRenkleri.h"

#include <csignal>

#include <atomic>
#include <memory>

using namespace Qt::StringLiterals;
using namespace kelam;

namespace {

const QString LEMALAR = u"herkul:risale:lemalar"_s;
const QString MEKTUBAT = u"herkul:risale:mektubat"_s;
const QString SOZLER = u"herkul:risale:sozler"_s;
const QString BU_CIHAZ = u"buCihaz"_s;
const QString TELEFON = u"telefon"_s;

QString motorEnv() { return qEnvironmentVariable("KELAM_ANYTYPE_MOTORU"); }
qint64 simdi() { return QDateTime::currentMSecsSinceEpoch(); }

struct Calisan {
    QThread is;
    std::unique_ptr<AnytypeServisi> servis;

    explicit Calisan(AnytypeServisi::Ayar ayar)
    {
        is.setObjectName(u"kelam-anytype-test"_s);
        servis = std::make_unique<AnytypeServisi>(std::move(ayar));
        servis->moveToThread(&is);
        is.start();
        QMetaObject::invokeMethod(servis.get(), &AnytypeServisi::baslat, Qt::BlockingQueuedConnection);
    }
    ~Calisan() { durdur(); }
    // AnytypeVekili'nin kapanış sırası: yeni iş başlamaz, süren motor çağrısı biter, servis iş parçacığı biterken silinir.
    void durdur()
    {
        if (!servis) return;
        AnytypeServisi* s = servis.release();
        s->kapanisIste();
        QObject::connect(&is, &QThread::finished, s, &QObject::deleteLater);
        QObject::connect(s, &AnytypeServisi::kapatildi, &is, &QThread::quit, Qt::DirectConnection);
        QMetaObject::invokeMethod(s, &AnytypeServisi::kapat, Qt::QueuedConnection);
        is.wait();
    }
    template <typename F> void yurut(F&& f)
    {
        QMetaObject::invokeMethod(servis.get(), std::forward<F>(f), Qt::BlockingQueuedConnection);
    }
    void hazirYap() { yurut([this] { servis->sinamaHazirYap(); }); }
    // Hesaba girilmiş (yeni: hesap burada açılmış) gibi: JSON API sahte sunucuda, alan hazırlama gerçek yoldan.
    void hesapAc(const QUrl& api, bool yeni = false)
    {
        yurut([&] { servis->sinamaHesapAc(api, u"hesap"_s, yeni); });
    }
    AnytypeDurumu durum()
    {
        AnytypeDurumu d = AnytypeDurumu::Hata;
        yurut([&] { d = servis->durum(); });
        return d;
    }
    void haberVer() { QMetaObject::invokeMethod(servis.get(), &AnytypeServisi::kayitlarDegisti, Qt::QueuedConnection); }
    void isEkle(const QString& tur, const QString& anahtar, const QJsonObject& veri = {})
    {
        AnytypeServisi* s = servis.get();
        QMetaObject::invokeMethod(s, [s, is = AnytypeIsi{tur, anahtar, veri}] { s->isEkle(is); }, Qt::QueuedConnection);
    }
    int kuyruk()
    {
        int n = -1;
        yurut([&] { n = servis->kuyrukBoyu(); });
        return n;
    }
};

// Sahte işleyiciler: gelen işleri sırayla tutar; `dusen` kitapların sayfa işi başarısız olur.
struct Sayac {
    mutable QMutex kilit;
    QList<AnytypeIsi> isler;
    QSet<QString> dusen;

    static std::shared_ptr<Sayac> kur(Calisan& c)
    {
        auto s = std::make_shared<Sayac>();
        for (const QString& tur : {KITAP_SAYFASI_ISI, KITAP_CEK_ISI, NOT_YAZ_ISI})
            c.servis->isleyiciEkle(tur, [s](anytype::AnytypeIstemcisi&, const AnytypeIsi& is, QString* hata) {
                QMutexLocker l(&s->kilit);
                s->isler << is;
                if (!s->dusen.contains(is.anahtar)) return true;
                *hata = u"sınama: düştü"_s;
                return false;
            });
        return s;
    }
    QList<AnytypeIsi> al(const QString& tur = {}) const
    {
        QMutexLocker l(&kilit);
        QList<AnytypeIsi> s;
        for (const AnytypeIsi& i : isler)
            if (tur.isEmpty() || i.tur == tur) s << i;
        return s;
    }
    QStringList anahtarlar(const QString& tur) const
    {
        QStringList s;
        for (const AnytypeIsi& i : al(tur)) s << i.anahtar;
        return s;
    }
    // Bir iş türünü daha sayar (kur()'un saydıklarına ek; ör. kelime_sayfasi). yan: işten sonra servis iş parçacığında.
    void say(Calisan& c, const QString& tur, std::function<void(AnytypeServisi*, const AnytypeIsi&)> yan = {})
    {
        AnytypeServisi* servis = c.servis.get();
        c.servis->isleyiciEkle(tur, [this, servis, yan](anytype::AnytypeIstemcisi&, const AnytypeIsi& is, QString* hata) {
            {
                QMutexLocker l(&kilit);
                isler << is;
                if (dusen.contains(is.anahtar)) {
                    *hata = u"sınama: düştü"_s;
                    return false;
                }
            }
            if (yan) yan(servis, is);
            return true;
        });
    }
    void temizle()
    {
        QMutexLocker l(&kilit);
        isler.clear();
    }
    void dusur(const QSet<QString>& k)
    {
        QMutexLocker l(&kilit);
        dusen = k;
    }
};

// Sınamanın kendi Depo bağlantısı: VeriServisi'nin yazdıkları.
// Motorun JSON API'sinin alan (space) uçları: alan listesi, `/sync`, alan açma. Öbür uçlar boş liste ya da bir kimlik döner.
struct SahteAlanlar {
    mutable QMutex kilit;
    QList<std::pair<QString, QString>> alanlar{{u"kisisel"_s, u"Alanım"_s}};   // kimlik, ad
    QJsonObject esitleme{{u"status"_s, u"syncing"_s}, {u"pending_object_count"_s, 3}};
    bool esitlemeYanitsiz = false;   // `/sync` hata döner
    QHash<QString, QString> alanDurumu;   // alan kimliği → `/sync` durumu (yoksa `esitleme`)
    QStringList ozellikler, turler;   // alanda inmiş özellik ve tür anahtarları (GET …/properties, …/types)
    int acilan = 0, yoklama = 0, ozellikAcilan = 0, turAcilan = 0;
    int dusecekTur = 0;              // Kitap türünün ilk bu kadar açılışı düşer
    // Okuma şeması (Aşama 3): okur_durum ayrı sayılır (semaAcilan'a girmez: kitap ve kelime şeması sayıları değişmesin).
    QStringList durumSecenekleri;    // okur_durum'un seçenek adları (GET …/properties/okur_durum/options)
    int durumAcilan = 0, secenekYazimi = 0, turYamasi = 0;   // okur_durum POST'u, seçenek ucuna yazım, tür PATCH'i
    QByteArray durumGovdesi, turYamasiYolu, turYamasiGovdesi;
    bool turYamasiDuser = false;     // Kitap türü PATCH'i hata döner
    // Verisi bu cihaza inmemiş alanlar: motor eşitlemeyi "synced, bekleyen 0", listeleri boş gösterir ve yalnız `warnings`te
    // (path `space_id`) yüklendiğini söyler (heart v0.51.15 LoadingSpaceWarnings; gerçek ağda ölçüldü). Yazım 503 alır.
    QSet<QString> yuklenen;
    bool esitlemeUyarisi = true;     // uyarı `/sync`te de var
    int listeIstegi = 0, dusecekListe = 0, dusecekOzellik = 0;   // ilk bu kadar GET düşer
    int hataKodu = 500;              // düşen isteğin kodu; 0: yanıtsız kopar
    // Alan açma: acmaKodu < 0 olağan; değilse yanıt bu koddur (0: yanıtsız kopar). acmaAcar: alan yine de açılır (listede
    // `acilanGizli` iken görünmez).
    int acmaKodu = -1, acmaGecikmeMs = 0;
    QSet<QByteArray> acmaAnahtarlari;   // istek sayısı değil anahtar: Qt 6.8 kopan POST'u kendisi yeniden gönderir
    bool acmaAcar = false, acilanGizli = false;
    static constexpr auto UYARI = R"([{"path":"space_id","message":"space \"x\" is still loading on this device; results can be incomplete"}])";
    sinama::SahteHttpSunucusu sunucu{[this](const sinama::SahteHttpSunucusu::Istek& i) { return isle(i); }};

    sinama::SahteHttpSunucusu::Yanit isle(const sinama::SahteHttpSunucusu::Istek& i)
    {
        QMutexLocker l(&kilit);
        const auto y = [](const QJsonObject& o, int kod = 200) {
            sinama::SahteHttpSunucusu::Yanit r;
            r.durum = kod;
            r.govde = QJsonDocument(o).toJson(QJsonDocument::Compact);
            return r;
        };
        const auto dus = [&y](int kod) {
            sinama::SahteHttpSunucusu::Yanit r = y({{u"code"_s, u"sinama"_s}, {u"message"_s, u"düştü"_s}}, kod ? kod : 500);
            r.kopar = kod == 0;
            return r;
        };
        const auto acmaDus = [&] {
            sinama::SahteHttpSunucusu::Yanit r = dus(acmaKodu);
            r.gecikmeMs = acmaGecikmeMs;
            return r;
        };
        const QByteArray yol = i.yol.split('?').value(0);
        const bool yukleniyor = yuklenen.contains(QString::fromUtf8(yol.split('/').value(3)));
        const auto uyarili = [&](QJsonObject o) {
            if (yukleniyor) o.insert(u"warnings"_s, QJsonDocument::fromJson(UYARI).array());
            return y(o);
        };
        if (yol == "/v2/spaces" && i.yontem == "POST") {
            const QByteArray anahtar = i.basliklar.value("idempotency-key");
            const bool yinelenen = acmaAnahtarlari.contains(anahtar);
            acmaAnahtarlari << anahtar;
            if (acmaKodu >= 0 && (!acmaAcar || yinelenen)) return acmaDus();
            const QString id = u"acilan%1"_s.arg(++acilan);
            if (acmaKodu >= 0) {
                alanlar << std::pair{id, QJsonDocument::fromJson(i.govde).object().value(u"name"_s).toString()};
                return acmaDus();
            }
            alanlar << std::pair{id, QJsonDocument::fromJson(i.govde).object().value(u"name"_s).toString()};
            return y({{u"id"_s, id}});
        }
        if (yol == "/v2/spaces") {
            ++listeIstegi;
            if (dusecekListe > 0) {
                --dusecekListe;
                return dus(hataKodu);
            }
            QJsonArray d;
            for (const auto& [id, ad] : std::as_const(alanlar))
                if (!(acilanGizli && id.startsWith(u"acilan"))) d << QJsonObject{{u"id"_s, id}, {u"name"_s, ad}};
            return y({{u"data"_s, d}, {u"has_more"_s, false}});
        }
        if (yol.endsWith("/sync")) {
            ++yoklama;
            if (esitlemeYanitsiz) return y({{u"code"_s, u"not_implemented"_s}}, 501);
            const QString alan = QString::fromUtf8(yol.split('/').value(3));
            if (yukleniyor) {
                const QJsonObject o{{u"status"_s, u"synced"_s}, {u"pending_object_count"_s, 0}};
                return esitlemeUyarisi ? uyarili(o) : y(o);
            }
            if (alanDurumu.contains(alan)) return y({{u"status"_s, alanDurumu.value(alan)}, {u"pending_object_count"_s, 0}});
            return y(esitleme);
        }
        if (yukleniyor && (i.yontem == "GET" || yol.endsWith("/search")))
            return uyarili({{u"data"_s, QJsonArray()}, {u"has_more"_s, false}});
        if (i.yontem == "GET" && yol.endsWith("/properties") && dusecekOzellik > 0) {
            --dusecekOzellik;
            return dus(hataKodu);
        }
        if (yol.endsWith("/properties/okur_durum/options")) {
            if (i.yontem != "GET") {
                ++secenekYazimi;
                return y({{u"code"_s, u"validation_failed"_s}}, 400);
            }
            QJsonArray d;
            for (const QString& ad : std::as_const(durumSecenekleri)) d << QJsonObject{{u"name"_s, ad}};
            return y({{u"data"_s, d}, {u"has_more"_s, false}});
        }
        if (i.yontem == "PATCH" && yol.contains("/types/")) {
            ++turYamasi;
            turYamasiYolu = yol;
            turYamasiGovdesi = i.govde;
            if (turYamasiDuser) return y({{u"code"_s, u"validation_failed"_s}}, 400);
            return y({{u"id"_s, u"x"_s}});
        }
        if (const QJsonObject g = QJsonDocument::fromJson(i.govde).object();
            i.yontem == "POST" && yol.endsWith("/properties") && g.value(u"key"_s).toString() == u"okur_durum"_s) {
            ++durumAcilan;
            durumGovdesi = i.govde;
            ozellikler << u"okur_durum"_s;
            for (const QJsonValue& v : g.value(u"options"_s).toArray()) durumSecenekleri << v.toObject().value(u"name"_s).toString();
            return y({{u"id"_s, u"x"_s}});
        }
        if (i.yontem == "POST" && yol.endsWith("/properties")) ++ozellikAcilan;
        if (i.yontem == "POST" && yol.endsWith("/types")) ++turAcilan;
        if (i.yontem == "POST" && yol.endsWith("/types") && dusecekTur > 0) {
            --dusecekTur;
            return y({{u"code"_s, u"validation_failed"_s}}, 400);
        }
        if (i.yontem == "GET" && (yol.endsWith("/properties") || yol.endsWith("/types"))) {
            QJsonArray d;
            for (const QString& k : yol.endsWith("/types") ? turler : ozellikler) d << QJsonObject{{u"key"_s, k}, {u"name"_s, k}};
            return y({{u"data"_s, d}, {u"has_more"_s, false}});
        }
        if (i.yontem == "POST" && !yol.endsWith("/search")) return y({{u"id"_s, u"x"_s}});
        return y({{u"data"_s, QJsonArray()}, {u"has_more"_s, false}});
    }
    template <typename F> auto al(F&& f)
    {
        QMutexLocker l(&kilit);
        return f(*this);
    }
    int acilanSayisi() { return al([](SahteAlanlar& a) { return a.acilan; }); }
    int acmaSayisi() { return al([](SahteAlanlar& a) { return int(a.acmaAnahtarlari.size()); }); }
    int listeSayisi() { return al([](SahteAlanlar& a) { return a.listeIstegi; }); }
    void esitlendi()
    {
        al([](SahteAlanlar& a) { a.esitleme = {{u"status"_s, u"synced"_s}, {u"pending_object_count"_s, 0}}; });
    }
    // Alanda Okur'un bütün özellikleri, Kitap ve Kelime türleri inmiş (öbür cihaz açmış). kelime = false: yalnız kitap şeması
    // (Aşama 1 cihazının açtığı alan).
    void semaIndi(bool kelime = true)
    {
        al([kelime](SahteAlanlar& a) {
            a.ozellikler = QStringList{u"okur_kitap_kimligi"_s, u"okur_yazar"_s, u"okur_ilerleme"_s, u"okur_baslama"_s,
                u"okur_son_okuma"_s, u"okur_bitirme"_s, u"okur_okuma_sayisi"_s, u"okur_favori"_s, u"okur_not_sayisi"_s,
                u"okur_vurgu_sayisi"_s, u"okur_yer_imi_sayisi"_s, u"okur_kelime_sayisi"_s, u"okur_esleme"_s};
            for (int i = 1; i < anytype::EslemeKaydi::PARCA_SAYISI; ++i) a.ozellikler << u"okur_esleme_%1"_s.arg(i);
            a.turler = QStringList{u"okur_kitap"_s};
            if (!kelime) return;
            a.ozellikler << u"okur_kelime_anahtari"_s << u"okur_tdv_listesi"_s << u"okur_ilk_bakis"_s << u"okur_son_bakis"_s
                         << u"okur_bakis_sayisi"_s << u"okur_lugat"_s << u"okur_lugat_kurulum"_s;
            a.turler << u"okur_kelime"_s;
        });
    }
    int semaAcilan() { return al([](SahteAlanlar& a) { return a.ozellikAcilan + a.turAcilan; }); }
    // Alanda okur_durum inmiş (öbür cihaz açmış), verilen seçeneklerle.
    void durumIndi(const QStringList& secenekler = {u"Okunuyor"_s, u"Bitti"_s})
    {
        al([&](SahteAlanlar& a) {
            if (!a.ozellikler.contains(u"okur_durum"_s)) a.ozellikler << u"okur_durum"_s;
            a.durumSecenekleri = secenekler;
        });
    }
    int durumAcilanSayisi() { return al([](SahteAlanlar& a) { return a.durumAcilan; }); }
    int turYamasiSayisi() { return al([](SahteAlanlar& a) { return a.turYamasi; }); }
    int yoklamaSayisi() { return al([](SahteAlanlar& a) { return a.yoklama; }); }
};

// Servisin alanDurumu sinyali (P30): son değer.
int sonSorun(const QSignalSpy& s) { return s.isEmpty() ? 0 : s.last().at(0).toInt(); }

// P46: anahtar zinciri olmayan depoda Anytype ifadesi yalnız bellekte durur. Servisi yeniden başlatıp kayıtlı ifadeyle
// girmesini bekleyen sınamalar, anahtar zinciri yerine onun gibi kalıcı, dosyalı bir depo kullanır.
class DosyaliZincir : public DosyaSirDeposu {
public:
    using DosyaSirDeposu::DosyaSirDeposu;
    SirTuru tur() const override { return SirTuru::AnahtarZinciri; }
};

struct Okur {
    QTemporaryDir dizin;
    std::unique_ptr<Depo> depo;
    int sayac = 0;

    explicit Okur(bool aktarilmis = true)
    {
        depo = std::make_unique<Depo>(dizin.filePath(u"kelam.sqlite"_s));
        if (!depo->ac()) qFatal("depo açılamadı");
        depo->durumYaz(u"cihaz.kurulum"_s, BU_CIHAZ);
        if (aktarilmis) depo->durumYaz(AnytypeEsitleyici::AKTARIM_DURUM, u"bitti"_s);
    }
    QString damga(const QString& cihaz, qint64 ms = 0) { return Hlc::bicim(ms ? ms : simdi(), ++sayac % 9999, cihaz); }
    void not_(const QString& anahtar, const QString& kitap, const QString& metin, const QString& cihaz = BU_CIHAZ, qint64 ms = 0,
        int bolum = 0, int bas = 10, const QString& renk = {})
    {
        Isaret i;
        i.renk = renk;
        i.anahtar = anahtar;
        i.kitap = kitap;
        i.bolum = bolum;
        i.bas = bas;
        i.son = bas + 30;
        i.notMetni = metin;
        i.olusturma = 1765000000000;
        depo->yerelYaz(isaret_ns::NOT, anahtar, i.belge(), damga(cihaz, ms));
    }
    void sil(const QString& ns, const QString& anahtar, const QString& cihaz = BU_CIHAZ) { depo->yerelSil(ns, anahtar, damga(cihaz)); }
    void yerImi(const QString& anahtar, const QString& kitap, int bolum)
    {
        YerImi y;
        y.anahtar = anahtar;
        y.kitap = kitap;
        y.bolum = bolum;
        y.konum = YerImi::karakterKonumu(0);
        depo->yerelYaz(isaret_ns::YER_IMI, anahtar, y.belge(), damga(BU_CIHAZ));
    }
    void okundu(const QString& kitap, int bolum, qint64 son = 2)
    {
        depo->yerelYaz(okunan_bolum::NS, okunan_bolum::anahtar(kitap, bolum),
            QJsonObject{{u"bookId"_s, kitap}, {u"bolum"_s, bolum}, {u"ilk"_s, 1}, {u"son"_s, son}}, damga(BU_CIHAZ));
    }
    // ---- okuma (Aşama 3 Görev 6) ----
    // `cihaz`ın o günkü okuması (belge bütünüyle yazılır: süre günün toplamıdır).
    void okuma(const QString& kitap, qint64 sureMs, const QString& cihaz = BU_CIHAZ, const QDate& gun = {2026, 12, 14})
    {
        const qint64 bas = QDateTime(gun, QTime(9, 0)).toMSecsSinceEpoch();
        depo->yerelYaz(u"okuma_kaydi"_s, OkumaKaydiYazici::kayitAnahtari(kitap, bas, cihaz),
            QJsonObject{{u"duration"_s, sureMs}, {u"startTime"_s, bas}, {u"endTime"_s, bas + sureMs}, {u"startChapter"_s, 0},
                {u"endChapter"_s, 1}},
            damga(cihaz));
    }
    void kitapKaydi(const QString& kitap, double ilerleme, bool favori = false, const QDate& gun = {2026, 12, 14})
    {
        depo->yerelYaz(u"kitap"_s, kitap,
            QJsonObject{{u"readingProgress"_s, ilerleme}, {u"locatorJson"_s, QJsonValue::Null},
                {u"lastReadTime"_s, QDateTime(gun, QTime(9, 0)).toMSecsSinceEpoch()}, {u"isFavorite"_s, favori}, {u"rafta"_s, true}},
            damga(BU_CIHAZ));
    }
    // Eşitleme görüntüsündeki okuma özeti; yoksa boş.
    QString okumaGoruntusu(const QString& kitap) const
    {
        const QString d = depo->durum(AnytypeEsitleyici::GORUNTU_ONEKI + kitap).value_or(QString());
        return QJsonDocument::fromJson(d.toUtf8()).object().value(u"o"_s).toString();
    }
    QString durum(const QString& a) const { return depo->durum(a).value_or(u"<yok>"_s); }
    // ---- sözlük (Aşama 2 Görev 8) ----
    void kelimeAktarilmis() { depo->durumYaz(anytype::kelime_durum::AKTARIM_DURUM, u"bitti"_s); }
    void sozcuk(const QString& tdv, const QString& kub, const QString& katli, qint64 ilk, const QString& tur = TUR_DOGRUDAN,
        const QString& cihaz = BU_CIHAZ)
    {
        Sozcuk z;
        z.tdvId = tdv;
        z.kubbealtiId = kub;
        z.gorunen = katli;
        z.katliAnahtar = katli;
        z.tdvTur = tdv.isEmpty() ? QString() : tur;
        z.ilkBakis = z.sonBakis = ilk;
        depo->yerelYaz(sozluk_ns::SOZCUK, sozcukAnahtari(tdv, kub), z.belge(), damga(cihaz));
    }
    QString bakis(const QString& sozcukAnahtariDegeri, const QString& kitap, const QString& yazilis, qint64 tarih,
        const QString& cihaz = BU_CIHAZ)
    {
        Bakis b;
        b.anahtar = QUuid::createUuid().toString(QUuid::WithoutBraces);
        b.sozcuk = sozcukAnahtariDegeri;
        b.kitapId = kitap;
        b.cevreMetin = u"çevre "_s + yazilis;
        b.tarih = tarih;
        b.katliYazilis = yazilis;
        depo->yerelYaz(sozluk_ns::BAKIS, b.anahtar, b.belge(), damga(cihaz));
        return b.anahtar;
    }
    void kelimeNotu(const QString& anahtar, const QString& sozcukAnahtariDegeri, const QString& metin)
    {
        const SozcukNotu x{anahtar, sozcukAnahtariDegeri, metin, 1000, 1000};
        depo->yerelYaz(sozluk_ns::NOT, anahtar, x.belge(), damga(BU_CIHAZ));
    }
    int kayitliIs() const { return int(depo->durumlar(u"anytype.kuyruk."_s).size()); }

    AnytypeServisi::Ayar ayar() const
    {
        AnytypeServisi::Ayar a;
        a.veriDizini = dizin.path();
        a.ag = anytype::AgKipi::YalnizYerel;
        a.otomatikBaslat = false;
        a.sirFabrikasi = [](const QString& vd) -> std::unique_ptr<SirDeposu> {
            return std::make_unique<DosyaliZincir>(QDir(vd).filePath(u"sirlar.json"_s));
        };
        a.esitlemeErtelemeMs = 150;
        return a;
    }
    // Ağa açık kip, motorsuz (SahteAlanlar): kısa yoklama ve tavan.
    AnytypeServisi::Ayar ikinciCihazAyari() const
    {
        AnytypeServisi::Ayar a = ayar();
        a.ag = anytype::AgKipi::Varsayilan;
        a.oturumAcik = false;
        a.alanYoklamaMs = 100;
        a.alanTavanMs = 1500;
        a.cekmeAraligiMs = 1000;
        a.alanAcmaYanitliMs = 600;
        a.alanAcmaYanitsizMs = 900;
        return a;
    }
    AnytypeServisi::Ayar motorluAyar() const
    {
        AnytypeServisi::Ayar a = ayar();
        a.motorYolu = motorEnv();
        a.motorHazirSn = 60;
        return a;
    }
    bool sakinles(Calisan& c) const
    {
        return QTest::qWaitFor([&] { return c.kuyruk() == 0; }, 120000);
    }
};

constexpr qint64 DAKIKA = 60'000;

// Sanal saatli eşitleyici (Aşama 3 Görev 6): gerçek Depo, bellekte kuyruk (aynı iş birleşir). Saat yalnız ilerlet() ile yürür;
// biten işler anlarıyla tutulur. `calisir` false iken işler kuyrukta bekler.
struct SanalEsitleme {
    using Alan = AnytypeEsitleyici::Baglam::Alan;
    struct Biten {
        AnytypeIsi is;
        qint64 an = 0;
    };
    Okur& o;
    qint64 saat = 1'000'000;
    QList<AnytypeIsi> kuyruk;
    QList<Biten> bitenler;
    Alan alan = Alan::Hazir;
    bool calisir = true;
    std::unique_ptr<AnytypeEsitleyici> e;

    explicit SanalEsitleme(Okur& okur) : o(okur) { kur(); }
    void kur()   // uygulama yeniden açılmış gibi: aynı depo ve saat, yeni eşitleyici
    {
        AnytypeEsitleyici::Baglam b;
        b.depo = [this] { return o.depo.get(); };
        b.acik = [] { return true; };
        b.isEkle = [this](const AnytypeIsi& is) { ekle(is, true); };
        b.devamEkle = [this](const AnytypeIsi& is) { ekle(is, false); };
        b.isVar = [this](const QString& tur, const QString& anahtar) { return bul(tur, anahtar) >= 0; };
        b.sayfalar = [](QString*) { return QList<AnytypeEsitleyici::SayfaBilgisi>(); };
        b.kitapVar = [](const QString&) { return true; };
        b.saat = [this] { return saat; };
        b.simdi = [] { return simdi(); };
        b.aktarim = [](int, int) {};
        b.alanHazir = [this] { return alan; };
        e = std::make_unique<AnytypeEsitleyici>(std::move(b));
    }
    qsizetype bul(const QString& tur, const QString& anahtar) const
    {
        for (qsizetype i = 0; i < kuyruk.size(); ++i)
            if (kuyruk[i].tur == tur && kuyruk[i].anahtar == anahtar) return i;
        return -1;
    }
    void ekle(const AnytypeIsi& is, bool sonVeri)
    {
        const qsizetype i = bul(is.tur, is.anahtar);
        if (i < 0) kuyruk << is;
        else if (sonVeri) kuyruk[i].veri = is.veri;
    }
    void ilerlet(qint64 ms)
    {
        const qint64 hedef = saat + ms;
        for (;;) {
            const auto v = e->sonraki();
            if (!v || *v > hedef) break;
            saat = std::max(saat, *v);
            e->calis();
            while (calisir && !kuyruk.isEmpty()) {
                const AnytypeIsi is = kuyruk.takeFirst();
                bitenler << Biten{is, saat};
                e->isBitti(is, true, false, 0);
            }
        }
        saat = hedef;
    }
    // Kitabın biten sayfa işlerinin anları.
    QList<qint64> anlar(const QString& kitap, const QString& tur = KITAP_SAYFASI_ISI) const
    {
        QList<qint64> l;
        for (const Biten& b : bitenler)
            if (b.is.tur == tur && b.is.anahtar == kitap) l << b.an;
        return l;
    }
};

// Başka cihazın oturum kaydı (§5.5).
struct SahteOturum : anytype::OturumKaynagi {
    QMutex kilit;
    anytype::OturumKaydi kayit;
    std::optional<anytype::OturumKaydi> oku(QString*) override
    {
        QMutexLocker l(&kilit);
        return kayit;
    }
    bool yaz(const anytype::OturumKaydi& k, QString*) override
    {
        QMutexLocker l(&kilit);
        kayit = k;
        return true;
    }
};

const QString N1 = u"11111111-1111-4111-8111-111111111111"_s;
const QString N2 = u"22222222-2222-4222-8222-222222222222"_s;
const QString N3 = u"33333333-3333-4333-8333-333333333333"_s;

// Servisin iş parçacığında, motorla: kuyruğa bir işleyici girer, sonucu beklenir.
bool motorda(Calisan& c, std::function<void(anytype::AnytypeIstemcisi&, const QString& alan)> f)
{
    auto bitti = std::make_shared<std::atomic<bool>>(false);
    c.servis->isleyiciEkle(u"motorda"_s, [f = std::move(f), bitti, s = c.servis.get()](anytype::AnytypeIstemcisi& i, const AnytypeIsi&, QString*) {
        f(i, s->alanKimligi());
        *bitti = true;
        return true;
    });
    c.isEkle(u"motorda"_s, u"1"_s);
    return QTest::qWaitFor([&] { return bitti->load() && c.kuyruk() == 0; }, 60000);
}

struct MotorSayfasi {
    int adet = 0;   // bu kitap kimliğini taşıyan sayfa sayısı
    QString kimlik, etag;
    QStringList metinler;
    QHash<QString, QString> blok;
    anytype::EslemeKaydi kayit;
    QStringList notu(const QString& n) const
    {
        QStringList l;
        for (const QString& id : kayit.notlar.value(n).bloklar) l << blok.value(id, u"<yok>"_s);
        return l;
    }
};

MotorSayfasi sayfaOku(anytype::AnytypeIstemcisi& i, const QString& alan, const QString& kitap)
{
    MotorSayfasi s;
    QString h;
    const QJsonArray l = i.ara(alan, u"okur_kitap"_s, u"%1 = \"%2\""_s.arg(anytype::SayfaYazici::OZELLIK_KITAP, kitap), &h);
    s.adet = int(l.size());
    if (l.isEmpty()) return s;
    s.kimlik = l[0].toObject().value(u"id"_s).toString();
    const auto o = i.nesneOku(alan, s.kimlik, &h);
    if (!o) return s;
    const QJsonObject n = anytype::nesneGovdesi(*o);
    s.etag = o->value(u"etag"_s).toString(n.value(u"etag"_s).toString());
    s.kayit = anytype::EslemeKaydi::parcalardan(n.value(u"properties"_s).toObject());
    for (const QJsonValue& v : n.value(u"blocks"_s).toArray()) {
        const QString m = v.toObject().value(u"text"_s).toString();
        s.metinler << m;
        s.blok.insert(v.toObject().value(u"id"_s).toString(), m);
    }
    return s;
}

// Bu veri dizinindeki motor süreci (yalnız kendimizinki: çalışma dizini/ortamı bu geçici dizin).
qint64 motorPid(const QString& veriDizini)
{
    for (const QString& ad : QDir(u"/proc"_s).entryList(QDir::Dirs)) {
        bool sayi = false;
        const qint64 pid = ad.toLongLong(&sayi);
        if (!sayi) continue;
        QFile c(u"/proc/%1/comm"_s.arg(ad)), e(u"/proc/%1/environ"_s.arg(ad)), a(u"/proc/%1/cmdline"_s.arg(ad));
        if (!c.open(QIODevice::ReadOnly) || !c.readAll().startsWith("grpc-server")) continue;
        const QByteArray ortam = e.open(QIODevice::ReadOnly) ? e.readAll() : QByteArray();
        const QByteArray arg = a.open(QIODevice::ReadOnly) ? a.readAll() : QByteArray();
        if ((ortam + arg + QFile::symLinkTarget(u"/proc/%1/cwd"_s.arg(ad)).toUtf8()).contains(veriDizini.toUtf8())) return pid;
    }
    return 0;
}

// Sürecin kullandığı işlemci zamanı (ms; /proc/<pid>/stat, 100 Hz).
qint64 motorCpuMs(qint64 pid)
{
    QFile f(u"/proc/%1/stat"_s.arg(pid));
    if (!f.open(QIODevice::ReadOnly)) return 0;
    const QByteArray s = f.readAll();
    const QList<QByteArray> l = s.mid(s.lastIndexOf(')') + 2).split(' ');
    return (l.value(11).toLongLong() + l.value(12).toLongLong()) * 10;
}

const QJsonObject SILINDI_SOZLER{{u"metin"_s, u""_s}, {u"kitap"_s, SOZLER}};

// ---- Kelime eşitlemesi (Aşama 2 Görev 8) ----
const QString HAKIKAT = sozcukAnahtari(u"hakikat"_s, {});
const QString SABIR = sozcukAnahtari(u"sabir"_s, {});
const QString ZAMAN = sozcukAnahtari(u"zaman"_s, {});
const QByteArray IZ = "herkul-iz-1";

// Herkul parmak izi hazır (nullopt: dizin kuruluyor) ve kelime_sayfasi işleri sayılır.
void kelimeHazirla(Calisan& c, Sayac& s, const std::optional<QByteArray>& iz = IZ,
    std::function<void(AnytypeServisi*, const AnytypeIsi&)> yan = {})
{
    c.yurut([&] { c.servis->sinamaHerkulParmakIzi(iz); });
    s.say(c, KELIME_SAYFASI_ISI, std::move(yan));
}

QStringList sirali(QStringList l)
{
    l.sort();
    return l;
}

const QJsonObject AKTARIM_VERISI{{u"aktarim"_s, true}};

}  // namespace

#define SAKIN(c) QTRY_COMPARE_WITH_TIMEOUT((c).kuyruk(), 0, 10000)

bool okumaSemasiHazir(Calisan& c)
{
    bool h = false;
    c.yurut([&] { h = c.servis->okumaSemasiHazir(); });
    return h;
}

class TstAnytypeEsitleyici : public QObject {
    Q_OBJECT

private slots:
    // ---- Okur'dan Anytype'a ----
    void test_yerel_not_uc_saniye_sonra_tek_is()
    {
        sinama::kulliyatGerek();
        Okur o;
        AnytypeServisi::Ayar a = o.ayar();
        a.esitlemeErtelemeMs = AnytypeServisi::Ayar().esitlemeErtelemeMs;
        QCOMPARE(a.esitlemeErtelemeMs, 3000);
        Calisan c(std::move(a));
        auto s = Sayac::kur(c);
        c.hazirYap();
        QTest::qWait(300);
        o.not_(u"n1"_s, SOZLER, u"bir"_s);
        c.haberVer();
        QTest::qWait(400);
        o.not_(u"n1"_s, SOZLER, u"bir iki"_s);
        c.haberVer();
        QTest::qWait(2500);   // ikinci yazımdan sonra 3 sn dolmadı
        QCOMPARE(s->al().size(), 0);
        QTRY_COMPARE_WITH_TIMEOUT(s->al().size(), 2, 4000);
        QTest::qWait(500);
        QCOMPARE(s->anahtarlar(KITAP_SAYFASI_ISI), QStringList{SOZLER});
        QCOMPARE(s->anahtarlar(NOT_YAZ_ISI), QStringList{u"n1"_s});
        QCOMPARE(s->al(NOT_YAZ_ISI)[0].veri, (QJsonObject{{u"kitap"_s, SOZLER}}));   // düzenleme metni bilinmiyor
        QCOMPARE(s->al()[0].tur, KITAP_SAYFASI_ISI);
        // Haber gelir ama kayıtlar aynıysa iş yok.
        c.haberVer();
        QTest::qWait(3500);
        QCOMPARE(s->al().size(), 2);
    }

    // m10 (Görev 9b düzeltme turu 1): yalnız vurgunun rengi değişince (metin aynı, yeni HLC) notun işi yeniden kurulur;
    // NotEsitleyici o işte metni yazmaz, zemini tazeler (tst_anytype_not okur_zemini_salt_okunur_yapmaz).
    void test_yalniz_renk_degisince_not_isi()
    {
        sinama::kulliyatGerek();
        Okur o;
        Calisan c(o.ayar());
        auto s = Sayac::kur(c);
        c.hazirYap();
        QTest::qWait(300);
        o.not_(u"n1"_s, SOZLER, u"vurgunun notu"_s, BU_CIHAZ, 0, 0, 10, renkBasvurusu(2, TUR_VURGU));
        c.haberVer();
        QTRY_COMPARE_WITH_TIMEOUT(s->anahtarlar(NOT_YAZ_ISI), QStringList{u"n1"_s}, 6000);
        QTest::qWait(300);
        s->temizle();
        o.not_(u"n1"_s, SOZLER, u"vurgunun notu"_s, BU_CIHAZ, 0, 0, 10, renkBasvurusu(4, TUR_VURGU));
        c.haberVer();
        QTRY_COMPARE_WITH_TIMEOUT(s->anahtarlar(NOT_YAZ_ISI), QStringList{u"n1"_s}, 6000);
        QCOMPARE(s->al(NOT_YAZ_ISI)[0].veri, (QJsonObject{{u"kitap"_s, SOZLER}}));
    }

    void test_sunucudan_gelen_not()
    {
        sinama::kulliyatGerek();
        Okur o;
        Calisan c(o.ayar());
        auto s = Sayac::kur(c);
        c.hazirYap();
        QTest::qWait(300);
        o.not_(u"n1"_s, SOZLER, u"telefondan"_s, TELEFON);
        c.haberVer();
        QTRY_COMPARE_WITH_TIMEOUT(s->anahtarlar(KITAP_SAYFASI_ISI), QStringList{SOZLER}, 3000);
        QTest::qWait(400);
        // Biçimli hâlini yazan cihaz önce gelsin: bu cihaz düz metni ezerek yazmaz.
        QCOMPARE(s->al(NOT_YAZ_ISI).size(), 0);
        // Bekleme süresi dolunca kitap bir kez çekilir (NotEsitleyici satır farkıyla yazar).
        s->temizle();
        o.not_(u"n1"_s, SOZLER, u"telefondan 2"_s, TELEFON, simdi() - anytype::NotEsitleyici::BEKLEME_MS + 700);
        o.not_(u"n2"_s, SOZLER, u"yeni"_s, TELEFON);
        c.haberVer();
        QTRY_COMPARE_WITH_TIMEOUT(s->anahtarlar(KITAP_CEK_ISI), QStringList{SOZLER}, 6000);
    }

    void test_silinen_ve_bosalan_not()
    {
        sinama::kulliyatGerek();
        Okur o;
        Calisan c(o.ayar());
        auto s = Sayac::kur(c);
        o.not_(u"n1"_s, SOZLER, u"bir"_s);
        o.not_(u"n2"_s, SOZLER, u"iki"_s);
        o.not_(u"n3"_s, SOZLER, QString());   // yalnız vurgu
        c.hazirYap();
        QTRY_COMPARE_WITH_TIMEOUT(s->anahtarlar(NOT_YAZ_ISI), (QStringList{u"n1"_s, u"n2"_s}), 3000);
        SAKIN(c);
        s->temizle();
        o.sil(isaret_ns::NOT, u"n1"_s, TELEFON);   // sunucudan mezar: belgesi yok, kitabı görüntüden bilinir
        o.not_(u"n2"_s, SOZLER, QString(), TELEFON);
        o.sil(isaret_ns::NOT, u"n3"_s);
        c.haberVer();
        QTRY_COMPARE_WITH_TIMEOUT(s->al(NOT_YAZ_ISI).size(), 2, 3000);
        SAKIN(c);
        QStringList yazilan = s->anahtarlar(NOT_YAZ_ISI);
        yazilan.sort();   // notların kendi aralarındaki sırası önemsiz
        QCOMPARE(yazilan, (QStringList{u"n1"_s, u"n2"_s}));
        for (const AnytypeIsi& i : s->al(NOT_YAZ_ISI)) QCOMPARE(i.veri, SILINDI_SOZLER);
        QCOMPARE(s->anahtarlar(KITAP_SAYFASI_ISI), QStringList{SOZLER});
    }

    void test_anytypea_hic_gitmemis_mezar_ve_kaybolan_kayit()
    {
        sinama::kulliyatGerek();
        Okur o;
        Calisan c(o.ayar());
        auto s = Sayac::kur(c);
        o.not_(u"eski"_s, SOZLER, u"x"_s);
        o.sil(isaret_ns::NOT, u"eski"_s);
        o.not_(u"n1"_s, LEMALAR, u"bir"_s);
        c.hazirYap();
        QTRY_COMPARE_WITH_TIMEOUT(s->anahtarlar(KITAP_SAYFASI_ISI), QStringList{LEMALAR}, 3000);
        SAKIN(c);
        s->temizle();
        // Okur hesabı değişti: kayıtlar mezarsız silinir. Anytype'taki notlar silinmiş sayılmaz.
        o.depo->hesapVerisiniSil();
        c.haberVer();
        QTest::qWait(600);
        QCOMPARE(s->al().size(), 0);
        o.not_(u"n2"_s, LEMALAR, u"yeni hesap"_s);
        c.haberVer();
        QTRY_COMPARE_WITH_TIMEOUT(s->anahtarlar(NOT_YAZ_ISI), QStringList{u"n2"_s}, 3000);
    }

    void test_yer_imi_ve_okunan_bolum()
    {
        sinama::kulliyatGerek();
        Okur o;
        Calisan c(o.ayar());
        auto s = Sayac::kur(c);
        c.hazirYap();
        QTest::qWait(300);
        auto isBekle = [&](const QString& kitap) {
            c.haberVer();
            QTRY_COMPARE_WITH_TIMEOUT(s->anahtarlar(KITAP_SAYFASI_ISI), QStringList{kitap}, 3000);
            SAKIN(c);
            QCOMPARE(s->al(NOT_YAZ_ISI).size(), 0);
            s->temizle();
        };
        o.yerImi(u"y1"_s, SOZLER, 3);
        isBekle(SOZLER);
        o.sil(isaret_ns::YER_IMI, u"y1"_s);
        isBekle(SOZLER);
        o.okundu(LEMALAR, 0);
        isBekle(LEMALAR);
        o.okundu(LEMALAR, 1);
        isBekle(LEMALAR);
        // Aynı bölümün yalnız `son` zamanı ilerledi: sayfada değişecek bir şey yok.
        o.okundu(LEMALAR, 1, 400'000);
        c.haberVer();
        QTest::qWait(600);
        QCOMPARE(s->al().size(), 0);
        // Külliyatta olmayan kitap: iş sonsuza dek denenirdi.
        o.yerImi(u"y2"_s, u"herkul:yok"_s, 0);
        c.haberVer();
        QTest::qWait(600);
        QCOMPARE(s->al().size(), 0);
    }

    void test_defterin_bicimli_isi_ezilmez()
    {
        sinama::kulliyatGerek();
        Okur o;
        AnytypeServisi::Ayar a = o.ayar();
        Calisan c(std::move(a));
        auto s = Sayac::kur(c);
        o.not_(u"n1"_s, SOZLER, u"kalın"_s);
        const QJsonObject bicimli{{u"metin"_s, u"**kalın**"_s}, {u"kitap"_s, SOZLER}};
        c.isEkle(NOT_YAZ_ISI, u"n1"_s, bicimli);   // Defter kaydı yazdı ve işi ekledi; kuyruk henüz işlenmiyor
        QTRY_COMPARE(c.kuyruk(), 1);
        c.hazirYap();
        QTRY_COMPARE_WITH_TIMEOUT(s->anahtarlar(KITAP_SAYFASI_ISI), QStringList{SOZLER}, 3000);
        SAKIN(c);
        QCOMPARE(s->al(NOT_YAZ_ISI)[0].veri, bicimli);
    }

    void test_anytypetan_gelen_metin_yankilanmaz()
    {
        sinama::kulliyatGerek();
        Okur o;
        Calisan c(o.ayar());
        auto s = Sayac::kur(c);
        o.not_(u"n1"_s, SOZLER, u"bir"_s);
        c.hazirYap();
        QTRY_COMPARE_WITH_TIMEOUT(s->al(NOT_YAZ_ISI).size(), 1, 3000);
        SAKIN(c);
        s->temizle();
        auto yazildi = [&](const QString& metin) {
            const QString beklenen = o.depo->kayit(isaret_ns::NOT, u"n1"_s)->hlc;
            o.not_(u"n1"_s, SOZLER, metin);
            const QString damga = o.depo->kayit(isaret_ns::NOT, u"n1"_s)->hlc;
            return std::pair{beklenen, damga};
        };
        auto [b1, d1] = yazildi(u"anytype'tan"_s);
        c.yurut([&] { c.servis->sinamaEsitleyici()->okuraYazildi(SOZLER, u"n1"_s, b1, d1, true); });
        c.haberVer();
        QTest::qWait(600);
        QCOMPARE(s->al().size(), 0);
        // Arada Okur'da yazılmış, henüz iş olmamış değişiklik (ör. renk) yutulmaz.
        o.not_(u"n1"_s, SOZLER, u"okur"_s);
        auto [b2, d2] = yazildi(u"anytype 2"_s);
        c.yurut([&] { c.servis->sinamaEsitleyici()->okuraYazildi(SOZLER, u"n1"_s, b2, d2, true); });
        c.haberVer();
        QTRY_COMPARE_WITH_TIMEOUT(s->anahtarlar(KITAP_SAYFASI_ISI), QStringList{SOZLER}, 3000);
    }

    // ---- Kapılar: iş sessizce birikmez, açılınca açık kapanır ----
    void test_anytype_hazir_degilken_is_eklenmez()
    {
        sinama::kulliyatGerek();
        Okur o;
        Calisan c(o.ayar());
        auto s = Sayac::kur(c);
        o.not_(u"n1"_s, SOZLER, u"bir"_s);
        c.haberVer();
        c.yurut([&] { c.servis->kitapCek(SOZLER); });
        QTest::qWait(600);
        QCOMPARE(c.kuyruk(), 0);
        QCOMPARE(o.kayitliIs(), 0);
        c.hazirYap();   // yeni haber gelmeden
        QTRY_COMPARE_WITH_TIMEOUT(s->anahtarlar(KITAP_SAYFASI_ISI), QStringList{SOZLER}, 3000);
        QTRY_COMPARE_WITH_TIMEOUT(s->anahtarlar(NOT_YAZ_ISI), QStringList{u"n1"_s}, 3000);
    }

    void test_ifade_onaylanmadan_is_eklenmez()
    {
        sinama::kulliyatGerek();
        Okur o(false);
        Calisan c(o.ayar());
        auto s = Sayac::kur(c);
        c.servis->onayAyarla(false);
        o.not_(u"n1"_s, SOZLER, u"bir"_s);
        c.hazirYap();
        c.haberVer();
        QTest::qWait(600);
        QCOMPARE(c.kuyruk(), 0);
        QCOMPARE(s->al().size(), 0);
        QCOMPARE(o.durum(AnytypeEsitleyici::AKTARIM_DURUM), u"<yok>"_s);
        c.servis->onayAyarla(true);
        QTRY_COMPARE_WITH_TIMEOUT(o.durum(AnytypeEsitleyici::AKTARIM_DURUM), u"bitti"_s, 3000);
        QCOMPARE(s->anahtarlar(KITAP_SAYFASI_ISI), QStringList{SOZLER});
    }

    void test_kaydetmeyen_kipte_is_eklenmez()
    {
        sinama::kulliyatGerek();
        Okur o;
        SahteOturum oturum;
        AnytypeServisi::Ayar a = o.ayar();
        a.oturumAcik = true;
        a.cihaz = u"A"_s;
        a.cihazAdi = u"Ev"_s;
        a.oturumAraligiMs = 100;
        const qint64 t = simdi();
        oturum.kayit.cihaz = u"B"_s;
        oturum.kayit.ad = u"Cep"_s;
        oturum.kayit.acilis = t - 60000;
        oturum.kayit.nabiz = t;
        Calisan c(std::move(a));
        auto s = Sayac::kur(c);
        c.yurut([&] {
            c.servis->sinamaHazirYap();
            c.servis->sinamaOturumKur(oturum, u"A"_s, u"Ev"_s, t);
        });
        auto durum = [&] {
            int d = -1;
            c.yurut([&] { d = int(c.servis->sinamaDenetci()->durum()); });
            return d;
        };
        QTRY_COMPARE_WITH_TIMEOUT(durum(), int(anytype::OturumDenetcisi::Durum::Kaydetmiyor), 5000);
        o.not_(u"n1"_s, SOZLER, u"bir"_s, TELEFON);   // Okur sunucusundan gelir (yerel yazım bu kipte kapalı)
        c.haberVer();
        c.yurut([&] { c.servis->kitapCek(SOZLER); });
        QTest::qWait(800);
        QCOMPARE(c.kuyruk(), 0);
        QCOMPARE(o.kayitliIs(), 0);
        {
            QMutexLocker l(&oturum.kilit);   // öbür cihaz oturumu bıraktı
            oturum.kayit = {};
        }
        QTRY_COMPARE_WITH_TIMEOUT(s->anahtarlar(KITAP_SAYFASI_ISI), QStringList{SOZLER}, 8000);
    }

    // ---- İlk aktarım ----
    void test_ilk_aktarim_yarida_kalir_surer_bir_kez_yapilir()
    {
        sinama::kulliyatGerek();
        Okur o(false);
        o.not_(u"n1"_s, SOZLER, u"bir"_s);
        o.yerImi(u"y1"_s, MEKTUBAT, 2);
        o.not_(u"n2"_s, LEMALAR, QString());   // yalnız vurgu da kayıttır
        o.okundu(u"herkul:risale:barla-lahikasi"_s, 0);   // yalnız okunmuş kitap aktarılmaz
        {
            Calisan c(o.ayar());
            auto s = Sayac::kur(c);
            s->dusur({MEKTUBAT});
            QSignalSpy ilerleme(c.servis.get(), &AnytypeServisi::aktarimDegisti);
            c.hazirYap();
            QTRY_VERIFY_WITH_TIMEOUT(s->anahtarlar(KITAP_SAYFASI_ISI).contains(MEKTUBAT), 3000);
            QCOMPARE(s->anahtarlar(KITAP_SAYFASI_ISI).mid(0, 2), (QStringList{LEMALAR, MEKTUBAT}));
            for (const AnytypeIsi& i : s->al(KITAP_SAYFASI_ISI)) QVERIFY(i.veri.value(AnytypeEsitleyici::ILK).toBool());
            QTRY_VERIFY(ilerleme.size() >= 2);
            QCOMPARE(ilerleme[0], (QVariantList{0, 3}));
            QCOMPARE(ilerleme[1], (QVariantList{1, 3}));
            QCOMPARE(o.durum(AnytypeEsitleyici::AKTARIM_SON), LEMALAR);
            QVERIFY(o.durum(AnytypeEsitleyici::AKTARIM_DURUM) != u"bitti"_s);
        }   // uygulama kapandı
        {
            Calisan c(o.ayar());
            auto s = Sayac::kur(c);
            QSignalSpy ilerleme(c.servis.get(), &AnytypeServisi::aktarimDegisti);
            c.hazirYap();
            QTRY_COMPARE_WITH_TIMEOUT(o.durum(AnytypeEsitleyici::AKTARIM_DURUM), u"bitti"_s, 5000);
            SAKIN(c);
            QCOMPARE(s->anahtarlar(KITAP_SAYFASI_ISI), (QStringList{MEKTUBAT, SOZLER}));
            QVERIFY(s->al(KITAP_SAYFASI_ISI)[0].veri.value(AnytypeEsitleyici::ILK).toBool());
            QTRY_VERIFY(!ilerleme.isEmpty() && ilerleme.last() == (QVariantList{0, 0}));   // bitti: gösterge kalkar
            QCOMPARE(o.durum(AnytypeEsitleyici::AKTARIM_SON), SOZLER);
        }
        Calisan c(o.ayar());
        auto s = Sayac::kur(c);
        c.hazirYap();
        c.haberVer();
        QTest::qWait(800);
        QCOMPARE(s->al().size(), 0);
    }

    void test_aktarim_surerken_degisen_not_kaybolmaz()
    {
        sinama::kulliyatGerek();
        Okur o(false);
        o.not_(u"n1"_s, LEMALAR, u"bir"_s);
        o.not_(u"n2"_s, SOZLER, u"iki"_s);
        {
            Calisan c(o.ayar());
            auto s = Sayac::kur(c);
            s->dusur({LEMALAR});
            c.hazirYap();
            QTRY_VERIFY_WITH_TIMEOUT(!s->al(KITAP_SAYFASI_ISI).isEmpty(), 3000);
        }
        // Uygulama kapalıyken (ya da haber kaybolmuşken): ilk kitabın notu silindi, sıradakinin notu değişti.
        o.sil(isaret_ns::NOT, u"n1"_s);
        o.not_(u"n2"_s, SOZLER, u"iki değişti"_s);
        Calisan c(o.ayar());
        auto s = Sayac::kur(c);
        c.hazirYap();
        QTRY_COMPARE_WITH_TIMEOUT(o.durum(AnytypeEsitleyici::AKTARIM_DURUM), u"bitti"_s, 5000);
        SAKIN(c);
        QCOMPARE(s->anahtarlar(KITAP_SAYFASI_ISI), (QStringList{LEMALAR, SOZLER}));
        QCOMPARE(s->al(NOT_YAZ_ISI).size(), 1);
        QCOMPARE(s->al(NOT_YAZ_ISI)[0].anahtar, u"n1"_s);
        QCOMPARE(s->al(NOT_YAZ_ISI)[0].veri, (QJsonObject{{u"metin"_s, u""_s}, {u"kitap"_s, LEMALAR}}));
    }

    void test_dusen_kitap_aktarimi_tikamaz()
    {
        sinama::kulliyatGerek();
        Okur o(false);
        o.not_(u"n1"_s, LEMALAR, u"bir"_s);
        o.not_(u"n2"_s, SOZLER, u"iki"_s);
        Calisan c(o.ayar());
        auto s = Sayac::kur(c);
        s->dusur({LEMALAR});
        c.hazirYap();
        QTRY_VERIFY_WITH_TIMEOUT(s->anahtarlar(KITAP_SAYFASI_ISI).contains(SOZLER), 15000);
        QTRY_COMPARE_WITH_TIMEOUT(o.durum(AnytypeEsitleyici::AKTARIM_DURUM), u"bitti"_s, 3000);
        QCOMPARE(c.kuyruk(), 1);   // düşen kitabın işi kuyrukta; servis artan aralıkla dener
    }

    void test_ilk_yazim_sonraki_isle_unutulmaz()
    {
        Okur o;
        Calisan c(o.ayar());
        auto s = Sayac::kur(c);
        const QJsonObject ilk{{AnytypeEsitleyici::ILK, true}};
        c.isEkle(KITAP_SAYFASI_ISI, SOZLER, ilk);
        c.isEkle(KITAP_SAYFASI_ISI, SOZLER);
        c.isEkle(KITAP_SAYFASI_ISI, LEMALAR);
        c.yurut([&] { c.servis->devamEkle({KITAP_SAYFASI_ISI, LEMALAR, ilk}); });   // yarım kalan ilk yazım
        QCOMPARE(c.kuyruk(), 2);
        c.hazirYap();
        SAKIN(c);
        for (const AnytypeIsi& i : s->al(KITAP_SAYFASI_ISI)) QCOMPARE(i.veri, ilk);
    }

    void test_ilk_yazimin_ek_bolumleri()
    {
        Okur o;
        o.yerImi(u"y1"_s, SOZLER, 7);
        o.yerImi(u"y2"_s, LEMALAR, 9);
        o.yerImi(u"y3"_s, SOZLER, 8);
        o.sil(isaret_ns::YER_IMI, u"y3"_s);
        auto konum = [&](const QJsonObject& k) {
            o.depo->yerelYaz(u"kitap"_s, SOZLER,
                QJsonObject{{u"readingProgress"_s, 0.5}, {u"locatorJson"_s, QString::fromUtf8(QJsonDocument(k).toJson())}},
                o.damga(BU_CIHAZ));
        };
        QCOMPARE(AnytypeEsitleyici::ekBolumler(*o.depo, SOZLER, 36), QSet<int>{7});
        konum({{u"href"_s, u"OEBPS/chapter-0004.xhtml"_s}, {u"progression"_s, 0.2}});
        const QSet<int> e = AnytypeEsitleyici::ekBolumler(*o.depo, SOZLER, 36);
        QCOMPARE(e.size(), 2);
        QVERIFY(e.contains(7) && e.contains(konum::hreftenBolum(u"OEBPS/chapter-0004.xhtml"_s).value()));
        QVERIFY(AnytypeEsitleyici::ekBolumler(*o.depo, SOZLER, 5).size() == 1);   // kitapta olmayan bölüm sayılmaz
    }

    // ---- Anytype'tan çekme ----
    void test_yalniz_degisen_kitap_cekilir()
    {
        sinama::kulliyatGerek();
        Okur o;
        AnytypeServisi::Ayar a = o.ayar();
        QCOMPARE(a.cekmeAraligiMs, 60000);
        a.cekmeAraligiMs = 150;
        Calisan c(std::move(a));
        auto s = Sayac::kur(c);
        struct Sayfalar {
            QMutex kilit;
            QList<AnytypeEsitleyici::SayfaBilgisi> l;
            int sorgu = 0;
        };
        auto p = std::make_shared<Sayfalar>();
        p->l = {{u"s1"_s, SOZLER, 1000}, {u"s2"_s, LEMALAR, 1000}, {u"s3"_s, u"herkul:yok"_s, 1000}, {u"s4"_s, QString(), 1}};
        c.yurut([&] {
            c.servis->sinamaSayfalar([p] {
                QMutexLocker l(&p->kilit);
                ++p->sorgu;
                return p->l;
            });
        });
        QSignalSpy durumlar(c.servis.get(), &AnytypeServisi::durumDegisti);
        c.hazirYap();
        auto cekilen = [&] {
            QStringList l = s->anahtarlar(KITAP_CEK_ISI);
            l.sort();
            return l;
        };
        QTRY_COMPARE_WITH_TIMEOUT(cekilen(), (QStringList{LEMALAR, SOZLER}), 3000);   // açılışta hepsi
        auto sorgu = [&] { QMutexLocker l(&p->kilit); return p->sorgu; };
        const int once = sorgu();
        QTRY_VERIFY_WITH_TIMEOUT(sorgu() >= once + 4, 5000);
        QCOMPARE(s->al().size(), 2);   // değişen yok: iş yok
        {
            QMutexLocker l(&p->kilit);
            p->l[1].degisme = 2000;
        }
        s->temizle();
        QTRY_COMPARE_WITH_TIMEOUT(cekilen(), QStringList{LEMALAR}, 3000);
        QTest::qWait(500);
        QCOMPARE(s->al().size(), 1);
        // Çekme durum göstergesini oynatmaz (yalnız ilk "hazır").
        QCOMPARE(durumlar.size(), 1);
        // Defter açıldı: değişiklik beklenmeden.
        s->temizle();
        c.yurut([&] { c.servis->kitapCek(SOZLER); });
        QTRY_COMPARE_WITH_TIMEOUT(s->anahtarlar(KITAP_CEK_ISI), QStringList{SOZLER}, 3000);
    }

    // Görev 7, K37: kelime çekme turu tek sorguyla Kelime sayfalarına bakar; yalnız değişim tarihi görülenden farklı ve Okur'da
    // en az bir `sozcuk_notu`'su olan sayfalar `kelime_cek` alır (nesne → anahtar `anytype.kelime.*`'tan); sürecin ilk turunda
    // hepsi. Lügat paneli açılınca (kelimeCek) beklemeden.
    void test_kelime_cekme_yalniz_degisenler()
    {
        Okur o;
        const auto sozcuk = [&](const QString& tdv, const QString& katli) {
            Sozcuk z;
            z.tdvId = tdv;
            z.gorunen = katli;
            z.katliAnahtar = katli;
            z.ilkBakis = z.sonBakis = 1000;
            o.depo->yerelYaz(sozluk_ns::SOZCUK, sozcukAnahtari(tdv, {}), z.belge(), o.damga(BU_CIHAZ));
        };
        const auto not_ = [&](const QString& n, const QString& tdv) {
            const SozcukNotu x{n, sozcukAnahtari(tdv, {}), u"not"_s, 1000, 1000};
            o.depo->yerelYaz(sozluk_ns::NOT, n, x.belge(), o.damga(BU_CIHAZ));
        };
        sozcuk(u"hakikat"_s, u"hakikat"_s);
        sozcuk(u"sabir"_s, u"sabir"_s);
        sozcuk(u"bos"_s, u"bos"_s);
        not_(u"n1"_s, u"hakikat"_s);
        not_(u"n2"_s, u"sabir"_s);
        not_(u"n3"_s, u"bos"_s);
        o.depo->yerelSil(sozluk_ns::NOT, u"n3"_s, o.damga(BU_CIHAZ));   // mezar not sayılmaz
        for (const auto& [a, d] : {std::pair{u"anytype.kelime.hakikat"_s, u"k1"_s}, {u"anytype.kelime.sabir"_s, u"k2"_s},
                 {u"anytype.kelime.bos"_s, u"k3"_s}, {u"anytype.kelime.hakikat.yetim"_s, u"k9"_s},
                 {u"anytype.kelime.saltokunur.n1"_s, u"1"_s}, {u"anytype.kelime.~lugatsiz.sabir"_s, u"1"_s}})
            o.depo->durumYaz(a, d);
        AnytypeServisi::Ayar a = o.ayar();
        a.cekmeAraligiMs = 150;
        Calisan c(std::move(a));
        auto s = Sayac::kur(c);
        c.yurut([&] { c.servis->sinamaHerkulParmakIzi(std::nullopt); });   // kelime aktarımı bu sınamanın konusu değil
        c.servis->isleyiciEkle(KELIME_CEK_ISI, [s](anytype::AnytypeIstemcisi&, const AnytypeIsi& is, QString*) {
            QMutexLocker l(&s->kilit);
            s->isler << is;
            return true;
        });
        struct Sayfalar {
            QMutex kilit;
            QList<AnytypeEsitleyici::SayfaBilgisi> l;
            int sorgu = 0;
        };
        auto p = std::make_shared<Sayfalar>();
        p->l = {{u"k1"_s, {}, 1000}, {u"k2"_s, {}, 1000}, {u"k3"_s, {}, 1000}, {u"k9"_s, {}, 1000}, {u"k1"_s + u"x"_s, {}, 5}};
        c.yurut([&] {
            c.servis->sinamaKelimeSayfalari([p] {
                QMutexLocker l(&p->kilit);
                ++p->sorgu;
                return p->l;
            });
        });
        c.hazirYap();
        auto cekilen = [&] {
            QStringList l = s->anahtarlar(KELIME_CEK_ISI);
            l.sort();
            return l;
        };
        QTRY_COMPARE_WITH_TIMEOUT(cekilen(), (QStringList{u"hakikat"_s, u"sabir"_s}), 3000);   // açılışta notlu olanların hepsi
        auto sorgu = [&] {
            QMutexLocker l(&p->kilit);
            return p->sorgu;
        };
        const int once = sorgu();
        QTRY_VERIFY_WITH_TIMEOUT(sorgu() >= once + 4, 5000);
        QCOMPARE(s->al(KELIME_CEK_ISI).size(), 2);   // değişen yok: iş yok
        {
            QMutexLocker l(&p->kilit);
            p->l[1].degisme = 2000;
            p->l[2].degisme = 2000;   // notsuz kelime: değişse de çekilmez
        }
        s->temizle();
        QTRY_COMPARE_WITH_TIMEOUT(cekilen(), QStringList{u"sabir"_s}, 3000);
        QTest::qWait(500);
        QCOMPARE(s->al(KELIME_CEK_ISI).size(), 1);
        // Lügat paneli bir kelimeyle açıldı: değişiklik beklenmeden.
        s->temizle();
        c.yurut([&] { c.servis->kelimeCek(u"hakikat"_s); });
        QTRY_COMPARE_WITH_TIMEOUT(s->anahtarlar(KELIME_CEK_ISI), QStringList{u"hakikat"_s}, 3000);
    }

    // ---- Kelime eşitlemesi (Aşama 2 Görev 8, C4): görüntü uzlaştırmasından kelime_sayfasi ----

    // Yerel bakış: 3 sn sessizlikten sonra tek iş; iki hızlı bakış tek işte birleşir. Aynı kayıtlarla yeni haber iş getirmez.
    void test_bakis_isi_uretir()
    {
        Okur o;
        o.kelimeAktarilmis();
        AnytypeServisi::Ayar a = o.ayar();
        a.esitlemeErtelemeMs = AnytypeServisi::Ayar().esitlemeErtelemeMs;
        Calisan c(std::move(a));
        auto s = Sayac::kur(c);
        kelimeHazirla(c, *s);
        c.hazirYap();
        QTest::qWait(300);
        o.sozcuk(u"hakikat"_s, {}, u"hakikat"_s, 1000);
        o.bakis(HAKIKAT, SOZLER, u"hakikat"_s, 1000);
        c.haberVer();
        QTest::qWait(400);
        o.bakis(HAKIKAT, SOZLER, u"hakikatin"_s, 2000);
        c.haberVer();
        QTest::qWait(2500);   // ikinci bakıştan sonra 3 sn dolmadı
        QCOMPARE(s->al(KELIME_SAYFASI_ISI).size(), 0);
        QTRY_COMPARE_WITH_TIMEOUT(s->anahtarlar(KELIME_SAYFASI_ISI), QStringList{u"hakikat"_s}, 4000);
        QTest::qWait(500);
        QCOMPARE(s->al().size(), 1);   // kitap işi yok: kitabın sayfası yok
        QCOMPARE(s->al(KELIME_SAYFASI_ISI)[0].veri, QJsonObject());
        // Görüntü: 16 hex özet, sonra bakışların kitapları (satır satır).
        QCOMPARE(o.durum(anytype::kelime_durum::GORUNTU_ONEKI + u"hakikat"_s).split(u'\n'),
            (QStringList{o.durum(anytype::kelime_durum::GORUNTU_ONEKI + u"hakikat"_s).left(16), SOZLER}));
        c.haberVer();
        QTest::qWait(3500);
        QCOMPARE(s->al().size(), 1);
    }

    // Okur sunucusundan gelen bakış da (VeriServisi'nin uygulananlar haberi) iş üretir.
    void test_uzaktan_gelen_bakis()
    {
        Okur o;
        o.kelimeAktarilmis();
        o.sozcuk(u"sabir"_s, {}, u"sabir"_s, 1000, TUR_DOGRUDAN, TELEFON);
        Calisan c(o.ayar());
        auto s = Sayac::kur(c);
        kelimeHazirla(c, *s);
        c.hazirYap();
        QTRY_COMPARE_WITH_TIMEOUT(s->anahtarlar(KELIME_SAYFASI_ISI), QStringList{u"sabir"_s}, 3000);   // görüntüsü yok
        SAKIN(c);
        s->temizle();
        o.bakis(SABIR, LEMALAR, u"sabir"_s, 5000, TELEFON);
        c.haberVer();
        QTRY_COMPARE_WITH_TIMEOUT(s->anahtarlar(KELIME_SAYFASI_ISI), QStringList{u"sabir"_s}, 3000);
        QTest::qWait(400);
        QCOMPARE(s->al().size(), 1);
    }

    // madde_acilis ve tdv_gizli "TDV Listesinde"yi değiştirir: maddenin (tdvId) iki sözcüğü → iki anahtar (A2-11).
    void test_madde_acilis_ve_gizli_isi()
    {
        Okur o;
        o.kelimeAktarilmis();
        o.sozcuk(u"hakikat"_s, u"1"_s, u"hakikat"_s, 1000, TUR_ILGILI);
        o.sozcuk(u"hakikat"_s, u"2"_s, u"hakiki"_s, 2000, TUR_ILGILI);
        o.sozcuk(u"sabir"_s, {}, u"sabir"_s, 3000, TUR_ILGILI);
        Calisan c(o.ayar());
        auto s = Sayac::kur(c);
        kelimeHazirla(c, *s);
        c.hazirYap();
        QTRY_COMPARE_WITH_TIMEOUT(sirali(s->anahtarlar(KELIME_SAYFASI_ISI)), (QStringList{u"hakikat"_s, u"hakiki"_s, u"sabir"_s}),
            3000);
        SAKIN(c);
        s->temizle();
        o.depo->yerelYaz(sozluk_ns::ACILIS, acilisAnahtariKur(u"tdv"_s, u"hakikat"_s, BU_CIHAZ), Acilis{1, 4000}.belge(),
            o.damga(BU_CIHAZ));
        c.haberVer();
        QTRY_COMPARE_WITH_TIMEOUT(sirali(s->anahtarlar(KELIME_SAYFASI_ISI)), (QStringList{u"hakikat"_s, u"hakiki"_s}), 3000);
        SAKIN(c);
        QTest::qWait(300);
        QCOMPARE(s->al().size(), 2);
        s->temizle();
        o.depo->yerelYaz(sozluk_ns::GIZLI, u"hakikat"_s, gizliBelgesi(5000), o.damga(BU_CIHAZ));
        c.haberVer();
        QTRY_COMPARE_WITH_TIMEOUT(sirali(s->anahtarlar(KELIME_SAYFASI_ISI)), (QStringList{u"hakikat"_s, u"hakiki"_s}), 3000);
        QTest::qWait(300);
        QCOMPARE(s->al().size(), 2);
    }

    // Kapı kapalıyken (Anytype hazır değil) bakış ve not silme iş olarak saklanmaz; kapı açılınca aynı karşılaştırma iki işi
    // üretir (yeni haber gelmeden).
    void test_kapaliyken_degisiklik_kaybolmaz()
    {
        Okur o;
        o.kelimeAktarilmis();
        o.sozcuk(u"hakikat"_s, {}, u"hakikat"_s, 1000);
        o.sozcuk(u"sabir"_s, {}, u"sabir"_s, 2000);
        o.kelimeNotu(u"kn1"_s, SABIR, u"sabır acıdır"_s);
        {
            Calisan c(o.ayar());
            auto s = Sayac::kur(c);
            kelimeHazirla(c, *s);
            c.hazirYap();
            QTRY_COMPARE_WITH_TIMEOUT(sirali(s->anahtarlar(KELIME_SAYFASI_ISI)), (QStringList{u"hakikat"_s, u"sabir"_s}), 3000);
            SAKIN(c);
        }
        o.bakis(HAKIKAT, SOZLER, u"hakikat"_s, 9000);
        o.depo->yerelSil(sozluk_ns::NOT, u"kn1"_s, o.damga(BU_CIHAZ));
        Calisan c(o.ayar());
        auto s = Sayac::kur(c);
        kelimeHazirla(c, *s);
        c.haberVer();
        QTest::qWait(600);
        QCOMPARE(c.kuyruk(), 0);
        QCOMPARE(o.kayitliIs(), 0);
        QCOMPARE(s->al().size(), 0);
        c.hazirYap();
        QTRY_COMPARE_WITH_TIMEOUT(sirali(s->anahtarlar(KELIME_SAYFASI_ISI)), (QStringList{u"hakikat"_s, u"sabir"_s}), 3000);
    }

    // Sunucudan gelen not mezarı: Okur'da notun canlı satırı yok, yalnız görüntü farkı var → iş.
    void test_uzaktan_silinen_not_is_uretir()
    {
        Okur o;
        o.kelimeAktarilmis();
        o.sozcuk(u"sabir"_s, {}, u"sabir"_s, 1000);
        o.kelimeNotu(u"kn1"_s, SABIR, u"not"_s);
        Calisan c(o.ayar());
        auto s = Sayac::kur(c);
        kelimeHazirla(c, *s);
        c.hazirYap();
        QTRY_COMPARE_WITH_TIMEOUT(s->anahtarlar(KELIME_SAYFASI_ISI), QStringList{u"sabir"_s}, 3000);
        SAKIN(c);
        s->temizle();
        o.depo->yerelSil(sozluk_ns::NOT, u"kn1"_s, o.damga(TELEFON));
        c.haberVer();
        QTRY_COMPARE_WITH_TIMEOUT(s->anahtarlar(KELIME_SAYFASI_ISI), QStringList{u"sabir"_s}, 3000);
    }

    // Sözlükten düşen kelimenin görüntüsü düşer (sayfaya dokunulmaz: iş yok).
    void test_sozlukten_dusen_kelime_is_uretmez()
    {
        Okur o;
        o.kelimeAktarilmis();
        o.sozcuk(u"sabir"_s, {}, u"sabir"_s, 1000);
        Calisan c(o.ayar());
        auto s = Sayac::kur(c);
        kelimeHazirla(c, *s);
        c.hazirYap();
        QTRY_COMPARE_WITH_TIMEOUT(s->anahtarlar(KELIME_SAYFASI_ISI), QStringList{u"sabir"_s}, 3000);
        SAKIN(c);
        s->temizle();
        o.depo->yerelSil(sozluk_ns::SOZCUK, SABIR, o.damga(BU_CIHAZ));
        c.haberVer();
        QTRY_COMPARE_WITH_TIMEOUT(o.durum(anytype::kelime_durum::GORUNTU_ONEKI + u"sabir"_s), u"<yok>"_s, 3000);
        QCOMPARE(s->al().size(), 0);
    }

    // Kubbealtı önbelleği dolunca ya da değişince (özete girmez, A2-11) kelimenin işi; aynı değer iş getirmez.
    void test_kubbealti_onbellegi_dolunca_is()
    {
        Okur o;
        o.kelimeAktarilmis();
        o.sozcuk(u"sabir"_s, u"700001"_s, u"sabir"_s, 1000);
        Calisan c(o.ayar());
        auto s = Sayac::kur(c);
        kelimeHazirla(c, *s);
        c.hazirYap();
        QTRY_COMPARE_WITH_TIMEOUT(s->anahtarlar(KELIME_SAYFASI_ISI), QStringList{u"sabir"_s}, 3000);
        SAKIN(c);
        s->temizle();
        const QString anahtar = u"anytype.kubbealti.700001"_s;
        o.depo->durumYaz(anahtar, uR"({"anlamlar":[{"metin":"dayanmak","sira":1}],"baslik":"sabır"})"_s);
        c.haberVer();
        QTRY_COMPARE_WITH_TIMEOUT(s->anahtarlar(KELIME_SAYFASI_ISI), QStringList{u"sabir"_s}, 3000);
        SAKIN(c);
        s->temizle();
        c.haberVer();
        QTest::qWait(600);
        QCOMPARE(s->al().size(), 0);
    }

    // Herkul dizini (parmak izi) hazır değilken iş ve görüntü yazılmaz; hazır olunca yeni haber beklenmeden.
    void test_herkul_hazir_degilken_bekler()
    {
        Okur o;
        o.kelimeAktarilmis();
        o.sozcuk(u"sabir"_s, {}, u"sabir"_s, 1000);
        AnytypeServisi::Ayar a = o.ayar();
        a.alanYoklamaMs = 200;
        Calisan c(std::move(a));
        auto s = Sayac::kur(c);
        kelimeHazirla(c, *s, std::nullopt);
        c.hazirYap();
        QTest::qWait(800);
        QCOMPARE(s->al().size(), 0);
        QCOMPARE(o.durum(anytype::kelime_durum::GORUNTU_ONEKI + u"sabir"_s), u"<yok>"_s);
        c.yurut([&] { c.servis->sinamaHerkulParmakIzi(IZ); });
        QTRY_COMPARE_WITH_TIMEOUT(s->anahtarlar(KELIME_SAYFASI_ISI), QStringList{u"sabir"_s}, 3000);
        // Parmak izi değişti (külliyat güncellendi, A2-12): bütün kelimeler bir kez.
        SAKIN(c);
        s->temizle();
        c.yurut([&] { c.servis->sinamaHerkulParmakIzi(QByteArray("herkul-iz-2")); });
        c.haberVer();
        QTRY_COMPARE_WITH_TIMEOUT(s->anahtarlar(KELIME_SAYFASI_ISI), QStringList{u"sabir"_s}, 3000);
    }

    // M1 (Görev 6 denetimi): var olan kelimeye sayfası olan bir kitapta bakılınca kitabın 🔤'sü için kitap işi.
    void test_kitapta_bakis_kitap_isi()
    {
        sinama::kulliyatGerek();
        Okur o;
        o.kelimeAktarilmis();
        o.okundu(SOZLER, 0);
        o.okundu(LEMALAR, 0);
        o.sozcuk(u"hakikat"_s, {}, u"hakikat"_s, 1000);
        o.depo->durumYaz(u"anytype.sayfa."_s + SOZLER, u"sayfa-s"_s);
        Calisan c(o.ayar());
        auto s = Sayac::kur(c);
        kelimeHazirla(c, *s);
        c.hazirYap();
        QTRY_COMPARE_WITH_TIMEOUT(sirali(s->anahtarlar(KITAP_SAYFASI_ISI)), (QStringList{LEMALAR, SOZLER}), 3000);
        SAKIN(c);
        s->temizle();
        o.bakis(HAKIKAT, SOZLER, u"hakikat"_s, 5000);
        o.bakis(HAKIKAT, LEMALAR, u"hakikat"_s, 5000);   // sayfası yok: açılmaz
        c.haberVer();
        QTRY_COMPARE_WITH_TIMEOUT(s->anahtarlar(KITAP_SAYFASI_ISI), QStringList{SOZLER}, 3000);
        QTRY_COMPARE_WITH_TIMEOUT(s->anahtarlar(KELIME_SAYFASI_ISI), QStringList{u"hakikat"_s}, 3000);
        SAKIN(c);
        s->temizle();
        c.haberVer();
        QTest::qWait(600);
        QCOMPARE(s->al().size(), 0);
    }

    // ---- Kelime ilk aktarımı (§7.7; K31, K20) ----

    // A1 aktarımı bitince başlar; anahtarlar ilk bakış sırasıyla teker teker {"aktarim":true}; kuyrukta aynı anda tek aktarım
    // işi. Yarıda kalırsa sıradakinden sürer; bir kez yapılır.
    void test_ilk_aktarim_kelime_surer()
    {
        Okur o;
        o.sozcuk(u"zaman"_s, {}, u"zaman"_s, 3000);
        o.sozcuk(u"hakikat"_s, {}, u"hakikat"_s, 1000);
        o.sozcuk(u"sabir"_s, {}, u"sabir"_s, 2000);
        {
            Calisan c(o.ayar());
            auto s = Sayac::kur(c);
            kelimeHazirla(c, *s);
            s->dusur({u"sabir"_s});
            QSignalSpy ilerleme(c.servis.get(), &AnytypeServisi::kelimeAktarimDegisti);
            c.hazirYap();
            QTRY_VERIFY_WITH_TIMEOUT(s->anahtarlar(KELIME_SAYFASI_ISI).contains(u"sabir"_s), 5000);
            QCOMPARE(s->anahtarlar(KELIME_SAYFASI_ISI), (QStringList{u"hakikat"_s, u"sabir"_s}));
            for (const AnytypeIsi& i : s->al(KELIME_SAYFASI_ISI)) QCOMPARE(i.veri, AKTARIM_VERISI);
            QCOMPARE(c.kuyruk(), 1);   // yalnız sabir: zaman sırasını bekliyor
            QCOMPARE(o.durum(anytype::kelime_durum::AKTARIM_SON), u"hakikat"_s);
            QCOMPARE(o.durum(anytype::kelime_durum::AKTARIM_DURUM), u"suruyor"_s);
            QTRY_VERIFY(ilerleme.size() >= 2);
            QCOMPARE(ilerleme[0], (QVariantList{0, 3}));
            QCOMPARE(ilerleme[1], (QVariantList{1, 3}));
        }   // uygulama kapandı
        {
            Calisan c(o.ayar());
            auto s = Sayac::kur(c);
            kelimeHazirla(c, *s);
            QSignalSpy ilerleme(c.servis.get(), &AnytypeServisi::kelimeAktarimDegisti);
            c.hazirYap();
            QTRY_COMPARE_WITH_TIMEOUT(o.durum(anytype::kelime_durum::AKTARIM_DURUM), u"bitti"_s, 5000);
            SAKIN(c);
            QCOMPARE(s->anahtarlar(KELIME_SAYFASI_ISI), (QStringList{u"sabir"_s, u"zaman"_s}));
            for (const AnytypeIsi& i : s->al(KELIME_SAYFASI_ISI)) QCOMPARE(i.veri, AKTARIM_VERISI);
            QCOMPARE(o.durum(anytype::kelime_durum::AKTARIM_SON), u"zaman"_s);
            QTRY_VERIFY(!ilerleme.isEmpty() && ilerleme.last() == (QVariantList{0, 0}));
        }
        Calisan c(o.ayar());
        auto s = Sayac::kur(c);
        kelimeHazirla(c, *s);
        c.hazirYap();
        c.haberVer();
        QTest::qWait(800);
        QCOMPARE(s->al().size(), 0);
    }

    // Kitapların ilk aktarımı sürerken kelime aktarımı başlamaz; o bitince başlar.
    void test_kelime_aktarimi_kitap_aktarimini_bekler()
    {
        sinama::kulliyatGerek();
        Okur o(false);
        o.not_(u"n1"_s, SOZLER, u"bir"_s);
        o.sozcuk(u"sabir"_s, {}, u"sabir"_s, 1000);
        Calisan c(o.ayar());
        auto s = Sayac::kur(c);
        kelimeHazirla(c, *s);
        s->dusur({SOZLER});
        c.hazirYap();
        QTRY_VERIFY_WITH_TIMEOUT(!s->al(KITAP_SAYFASI_ISI).isEmpty(), 3000);
        QTest::qWait(500);
        QCOMPARE(s->al(KELIME_SAYFASI_ISI).size(), 0);
        QCOMPARE(o.durum(anytype::kelime_durum::AKTARIM_DURUM), u"<yok>"_s);
        s->dusur({});
        QTRY_COMPARE_WITH_TIMEOUT(o.durum(AnytypeEsitleyici::AKTARIM_DURUM), u"bitti"_s, 8000);
        QTRY_COMPARE_WITH_TIMEOUT(s->anahtarlar(KELIME_SAYFASI_ISI), QStringList{u"sabir"_s}, 5000);
        QTRY_COMPARE_WITH_TIMEOUT(o.durum(anytype::kelime_durum::AKTARIM_DURUM), u"bitti"_s, 3000);
    }

    // Genel denetim M-1 (dal sonu): kelime aktarımı Okur sunucusunun ilk çekmesi bitmeden başlamaz. Taze cihazda sözlük henüz
    // inmemişken boş dizinle "bitti" işaretlenmez; sonradan inen kelimeler aktarım işaretiyle gider (gösterge, A2-24 birikimi).
    void test_kelime_aktarimi_okur_cekmesini_bekler()
    {
        Okur o;
        Calisan c(o.ayar());
        auto s = Sayac::kur(c);
        kelimeHazirla(c, *s);
        c.yurut([&] { c.servis->sinamaOkurCekmesi(AnytypeServisi::OkurCekmesiBekleniyor); });
        c.hazirYap();
        QTest::qWait(800);
        QCOMPARE(o.durum(anytype::kelime_durum::AKTARIM_DURUM), u"<yok>"_s);
        o.sozcuk(u"sabir"_s, {}, u"sabir"_s, 1000);   // sözlük Okur sunucusundan indi
        c.yurut([&] { c.servis->sinamaOkurCekmesi(AnytypeServisi::OkurCekmesiBitti); });
        c.haberVer();
        QTRY_COMPARE_WITH_TIMEOUT(s->anahtarlar(KELIME_SAYFASI_ISI), QStringList{u"sabir"_s}, 5000);
        for (const AnytypeIsi& i : s->al(KELIME_SAYFASI_ISI)) QCOMPARE(i.veri, AKTARIM_VERISI);
        QTRY_COMPARE_WITH_TIMEOUT(o.durum(anytype::kelime_durum::AKTARIM_DURUM), u"bitti"_s, 5000);
    }

    // Aktarım sürerken yayılım kitap işi eklemez, kitaplar kalıcı listede birikir (yeniden açılışta korunur); sonda kitap başına
    // bir iş, sonra liste silinir ve yayılım doğrudan iş ekler (A2-24, Görev 6 M2).
    void test_aktarim_sonunda_kitap_isleri()
    {
        sinama::kulliyatGerek();
        Okur o;
        o.sozcuk(u"hakikat"_s, {}, u"hakikat"_s, 1000);
        o.sozcuk(u"sabir"_s, {}, u"sabir"_s, 2000);
        o.sozcuk(u"zaman"_s, {}, u"zaman"_s, 3000);
        const auto yayilim = [](AnytypeServisi* servis, const AnytypeIsi& is) {
            const QStringList kitaplar = is.anahtar == u"hakikat"_s ? QStringList{SOZLER}
                : is.anahtar == u"sabir"_s                         ? QStringList{LEMALAR, SOZLER}
                                                                   : QStringList();
            servis->kitapYayilimi(kitaplar, is.veri.value(u"aktarim"_s).toBool());
        };
        {
            Calisan c(o.ayar());
            auto s = Sayac::kur(c);
            kelimeHazirla(c, *s, IZ, yayilim);
            s->dusur({u"sabir"_s});
            c.hazirYap();
            QTRY_VERIFY_WITH_TIMEOUT(s->anahtarlar(KELIME_SAYFASI_ISI).contains(u"sabir"_s), 5000);
            QTest::qWait(300);
            QCOMPARE(s->al(KITAP_SAYFASI_ISI).size(), 0);
            QCOMPARE(o.durum(anytype::kelime_durum::AKTARIM_KITAPLAR), u"[\"%1\"]"_s.arg(SOZLER));
        }
        Calisan c(o.ayar());
        auto s = Sayac::kur(c);
        kelimeHazirla(c, *s, IZ, yayilim);
        c.hazirYap();
        QTRY_COMPARE_WITH_TIMEOUT(o.durum(anytype::kelime_durum::AKTARIM_DURUM), u"bitti"_s, 5000);
        SAKIN(c);
        QCOMPARE(sirali(s->anahtarlar(KITAP_SAYFASI_ISI)), (QStringList{LEMALAR, SOZLER}));
        QCOMPARE(o.durum(anytype::kelime_durum::AKTARIM_KITAPLAR), u"<yok>"_s);
        s->temizle();
        c.yurut([&] { c.servis->kitapYayilimi({MEKTUBAT}, true); });
        QTRY_COMPARE_WITH_TIMEOUT(s->anahtarlar(KITAP_SAYFASI_ISI), QStringList{MEKTUBAT}, 3000);
    }

    // Ertelenen iş (deneme sayılmaz; iş kuyrukta kalır) iki aktarımda da tek anlamlıdır (8a düzeltme 1, m7): sıradakine
    // geçilir. Kitap işi (A2-31 R2) kitap aktarımını, kelime işi (Herkul dizini kuruluyor) kelime aktarımını tıkamaz;
    // ertelenen kelimenin görüntüsü vardır, kitap sayfaları onu işi bitene dek "bilinmiyor" sayar (A2-41).
    void test_ertelenen_is_aktarimda()
    {
        sinama::kulliyatGerek();
        Okur o(false);
        o.not_(u"n1"_s, LEMALAR, u"bir"_s);
        o.not_(u"n2"_s, SOZLER, u"iki"_s);
        o.sozcuk(u"hakikat"_s, {}, u"hakikat"_s, 1000);
        o.sozcuk(u"sabir"_s, {}, u"sabir"_s, 2000);
        Calisan c(o.ayar());
        auto s = Sayac::kur(c);
        kelimeHazirla(c, *s);
        struct Durum {
            QMutex kilit;
            QStringList isler;
            bool herkulHazir = false;
        };
        auto d = std::make_shared<Durum>();
        AnytypeServisi* servis = c.servis.get();
        for (const QString& tur : {KITAP_SAYFASI_ISI, KELIME_SAYFASI_ISI})
            c.servis->isleyiciEkle(tur, [d, servis](anytype::AnytypeIstemcisi&, const AnytypeIsi& is, QString* hata) {
                QMutexLocker l(&d->kilit);
                d->isler << is.anahtar;
                if (is.anahtar == LEMALAR || (is.anahtar == u"hakikat"_s && !d->herkulHazir)) {
                    servis->sinamaIsiErtele(60'000);
                    *hata = u"sınama: ertelendi"_s;
                    return false;
                }
                return true;
            });
        const auto isler = [d] {
            QMutexLocker l(&d->kilit);
            return d->isler;
        };
        c.hazirYap();
        QTRY_COMPARE_WITH_TIMEOUT(o.durum(AnytypeEsitleyici::AKTARIM_DURUM), u"bitti"_s, 5000);
        QCOMPARE(isler().mid(0, 2), (QStringList{LEMALAR, SOZLER}));
        QTRY_VERIFY_WITH_TIMEOUT(isler().contains(u"hakikat"_s), 5000);
        QTRY_VERIFY_WITH_TIMEOUT(isler().contains(u"sabir"_s), 5000);
        QTRY_COMPARE_WITH_TIMEOUT(o.durum(anytype::kelime_durum::AKTARIM_DURUM), u"bitti"_s, 5000);
        QCOMPARE(c.kuyruk(), 2);   // ertelenen kitap ve kelime işi kuyrukta
        {
            QMutexLocker l(&d->kilit);
            d->herkulHazir = true;
        }
        c.isEkle(KELIME_SAYFASI_ISI, u"hakikat"_s, AKTARIM_VERISI);   // ertelemenin dolması beklenmesin
        QTRY_COMPARE_WITH_TIMEOUT(isler().count(u"hakikat"_s), 2, 5000);
    }

    // A2-41 (8a düzeltme 1, I1): aktarım sürerken ilk bakışı sıradakinden eski bir kelime dizine girerse atlanmaz; sıradaki
    // kelime her adımda güncel dizinde görüntüsü olmayan ilki, aktarım ancak her kelimenin görüntüsü varken biter.
    void test_aktarimda_eski_kelime_atlanmaz()
    {
        Okur o;
        o.sozcuk(u"hakikat"_s, {}, u"hakikat"_s, 1000);
        o.sozcuk(u"zaman"_s, {}, u"zaman"_s, 3000);
        Calisan c(o.ayar());
        auto s = Sayac::kur(c);
        kelimeHazirla(c, *s);
        s->dusur({u"zaman"_s});
        c.hazirYap();
        QTRY_VERIFY_WITH_TIMEOUT(s->anahtarlar(KELIME_SAYFASI_ISI).contains(u"zaman"_s), 5000);
        o.sozcuk(u"eski"_s, {}, u"eski"_s, 500);   // telefonun eski bakışı Okur sunucusundan indi
        c.haberVer();
        QTest::qWait(400);
        s->dusur({});
        QTRY_COMPARE_WITH_TIMEOUT(o.durum(anytype::kelime_durum::AKTARIM_DURUM), u"bitti"_s, 8000);
        SAKIN(c);
        QList<AnytypeIsi> eski;
        for (const AnytypeIsi& i : s->al(KELIME_SAYFASI_ISI))
            if (i.anahtar == u"eski"_s) eski << i;
        QCOMPARE(eski.size(), 1);
        QCOMPARE(eski[0].veri, AKTARIM_VERISI);   // aktarımın işi (bittikten sonraki olağan iş değil)
    }

    // 8a düzeltme 1 (m4): sözlükten düşen kelimenin bakış kitaplarından sayfası olanlara 🔤 için kitap işi.
    void test_dusen_kelimenin_kitaplari_yazilir()
    {
        sinama::kulliyatGerek();
        Okur o;
        o.kelimeAktarilmis();
        o.sozcuk(u"sabir"_s, {}, u"sabir"_s, 1000);
        o.bakis(SABIR, SOZLER, u"sabir"_s, 1000);
        o.bakis(SABIR, LEMALAR, u"sabir"_s, 1000);
        o.depo->durumYaz(u"anytype.sayfa."_s + SOZLER, u"sayfa-s"_s);
        Calisan c(o.ayar());
        auto s = Sayac::kur(c);
        kelimeHazirla(c, *s);
        c.hazirYap();
        QTRY_COMPARE_WITH_TIMEOUT(s->anahtarlar(KELIME_SAYFASI_ISI), QStringList{u"sabir"_s}, 3000);
        SAKIN(c);
        s->temizle();
        o.depo->yerelSil(sozluk_ns::SOZCUK, SABIR, o.damga(BU_CIHAZ));
        c.haberVer();
        QTRY_COMPARE_WITH_TIMEOUT(s->anahtarlar(KITAP_SAYFASI_ISI), QStringList{SOZLER}, 3000);
        QCOMPARE(o.durum(anytype::kelime_durum::GORUNTU_ONEKI + u"sabir"_s), u"<yok>"_s);
        QCOMPARE(s->al(KELIME_SAYFASI_ISI).size(), 0);
    }

    // 8a düzeltme 1 (m1): Herkul dizini beklenirken sözlük dizini her yoklamada yeniden kurulmaz (kayıtlar değişmedikçe
    // kurulan dizin kullanılır), yoklama seyrekleşir; aktarım da her kelimede dizini baştan kurmaz.
    void test_dizin_yalniz_degisince_kurulur()
    {
        Okur o;
        o.sozcuk(u"hakikat"_s, {}, u"hakikat"_s, 1000);
        o.sozcuk(u"sabir"_s, {}, u"sabir"_s, 2000);
        o.sozcuk(u"zaman"_s, {}, u"zaman"_s, 3000);
        AnytypeServisi::Ayar a = o.ayar();
        a.alanYoklamaMs = 50;
        Calisan c(std::move(a));
        auto s = Sayac::kur(c);
        kelimeHazirla(c, *s, std::nullopt);
        const auto kurma = [&c] {
            int n = 0;
            c.yurut([&] { n = c.servis->sinamaKelimeDizinKurmaSayisi(); });
            return n;
        };
        c.hazirYap();
        QTest::qWait(1500);
        QCOMPARE(s->al().size(), 0);
        QVERIFY2(kurma() <= 1, qPrintable(QString::number(kurma())));
        c.yurut([&] { c.servis->sinamaHerkulParmakIzi(IZ); });
        QTRY_COMPARE_WITH_TIMEOUT(o.durum(anytype::kelime_durum::AKTARIM_DURUM), u"bitti"_s, 8000);
        QCOMPARE(s->anahtarlar(KELIME_SAYFASI_ISI), (QStringList{u"hakikat"_s, u"sabir"_s, u"zaman"_s}));
        QVERIFY2(kurma() <= 1, qPrintable(QString::number(kurma())));
        o.bakis(SABIR, SOZLER, u"sabir"_s, 5000);
        c.haberVer();
        QTRY_COMPARE_WITH_TIMEOUT(s->anahtarlar(KELIME_SAYFASI_ISI).size(), 4, 3000);
        QCOMPARE(kurma(), 2);
    }

    // 8a düzeltme 1 (m2): eksik kayıt yüzünden ertelenen kitap işi kelime dizini tam olmadan yeniden eklenince (çift
    // birleştirmenin "kalan onarılmalı"sı, yeni not) beklemesi sıfırlanmaz; kelime aktarımı bitince eklenen iş hemen koşar.
    void test_eksik_kayitta_ertelenen_kitap_isi_bekler()
    {
        sinama::kulliyatGerek();
        Okur o;
        o.okundu(SOZLER, 0);
        o.sozcuk(u"hakikat"_s, {}, u"hakikat"_s, 1000);
        Calisan c(o.ayar());
        auto s = Sayac::kur(c);
        kelimeHazirla(c, *s, std::nullopt);   // Herkul dizini yok: kelime aktarımı ilerlemez
        struct Durum {
            QMutex kilit;
            int sayi = 0;
            bool ertele = true;
        };
        auto d = std::make_shared<Durum>();
        AnytypeServisi* servis = c.servis.get();
        c.servis->isleyiciEkle(KITAP_SAYFASI_ISI, [d, servis](anytype::AnytypeIstemcisi&, const AnytypeIsi&, QString* hata) {
            QMutexLocker l(&d->kilit);
            ++d->sayi;
            if (!d->ertele) return true;
            servis->sinamaEksikKayitErtele();
            *hata = u"sınama: eksik kayıt"_s;
            return false;
        });
        const auto sayi = [d] {
            QMutexLocker l(&d->kilit);
            return d->sayi;
        };
        o.depo->durumYaz(anytype::kelime_durum::AKTARIM_DURUM, u"suruyor"_s);
        c.hazirYap();
        QTRY_COMPARE_WITH_TIMEOUT(sayi(), 1, 3000);
        c.isEkle(KITAP_SAYFASI_ISI, SOZLER);
        QTest::qWait(600);
        QCOMPARE(sayi(), 1);
        {
            QMutexLocker l(&d->kilit);
            d->ertele = false;
        }
        o.depo->durumYaz(anytype::kelime_durum::AKTARIM_DURUM, u"bitti"_s);
        c.isEkle(KITAP_SAYFASI_ISI, SOZLER);
        QTRY_COMPARE_WITH_TIMEOUT(sayi(), 2, 3000);
        SAKIN(c);
    }

    // R1-m2 (8a): aktarım bittikten sonra da (bilinmeyen kelime varken) eksik kayıt yüzünden ertelenen kitap işi, yeniden
    // eklenince (yeni not, kelime yayılımı) beklemesini sıfırlamaz; nedenin değişmesi (bir kelime işi bitti) sıfırlar.
    void test_eksik_ertelenen_kitap_isi_aktarim_sonrasi_da_bekler()
    {
        sinama::kulliyatGerek();
        Okur o;
        o.okundu(SOZLER, 0);
        o.sozcuk(u"hakikat"_s, {}, u"hakikat"_s, 1000);
        Calisan c(o.ayar());
        auto s = Sayac::kur(c);
        kelimeHazirla(c, *s, std::nullopt);
        struct Durum {
            QMutex kilit;
            int sayi = 0;
            bool ertele = true;
        };
        auto d = std::make_shared<Durum>();
        AnytypeServisi* servis = c.servis.get();
        c.servis->isleyiciEkle(KITAP_SAYFASI_ISI, [d, servis](anytype::AnytypeIstemcisi&, const AnytypeIsi&, QString* hata) {
            QMutexLocker l(&d->kilit);
            ++d->sayi;
            if (!d->ertele) return true;
            servis->sinamaEksikKayitErtele();
            *hata = u"sınama: eksik kayıt"_s;
            return false;
        });
        const auto sayi = [d] {
            QMutexLocker l(&d->kilit);
            return d->sayi;
        };
        o.depo->durumYaz(anytype::kelime_durum::AKTARIM_DURUM, u"bitti"_s);
        c.hazirYap();
        QTRY_COMPARE_WITH_TIMEOUT(sayi(), 1, 3000);
        c.isEkle(KITAP_SAYFASI_ISI, SOZLER);
        QTest::qWait(600);
        QCOMPARE(sayi(), 1);
        {
            QMutexLocker l(&d->kilit);
            d->ertele = false;
        }
        // Bir kelime işi bitti (dizin değişti): yeniden eklenen kitap işi hemen koşar.
        c.isEkle(KELIME_SAYFASI_ISI, u"hakikat"_s);
        QTRY_VERIFY_WITH_TIMEOUT(s->anahtarlar(KELIME_SAYFASI_ISI).contains(u"hakikat"_s), 3000);
        c.isEkle(KITAP_SAYFASI_ISI, SOZLER);
        // Bekleyen iş kelime işi bitince kendiliğinden de koşar (m7): eklenen iş ona yetişirse birleşir (2), yetişmezse ayrıca
        // koşar (3; yük altında).
        QTRY_VERIFY_WITH_TIMEOUT(sayi() >= 2, 3000);
        SAKIN(c);
        QVERIFY(sayi() <= 3);
    }

    // Android Görev 8 denetimi m7 (dal sonu): kelime işinin KENDİ yayılımı (işleyici sürerken kitapYayilimi → isEkle) eksik kayıt
    // yüzünden ertelenmiş kitap işine birleşince bekleme, iş bitip nesil artınca sıfırlanır (ertelemenin nedeni tam o anda kalktı);
    // kitap işi 2 dakikalık beklemeyi sürmez.
    void test_kelime_isinin_kendi_yayilimi_ertelenen_kitap_isini_bekletmez()
    {
        sinama::kulliyatGerek();
        Okur o;
        o.okundu(SOZLER, 0);
        o.sozcuk(u"hakikat"_s, {}, u"hakikat"_s, 1000);
        Calisan c(o.ayar());
        auto s = Sayac::kur(c);
        kelimeHazirla(c, *s, std::nullopt,
            [](AnytypeServisi* servis, const AnytypeIsi&) { servis->kitapYayilimi({SOZLER}, false); });
        struct Durum {
            QMutex kilit;
            int sayi = 0;
            bool ertele = true;
        };
        auto d = std::make_shared<Durum>();
        AnytypeServisi* servis = c.servis.get();
        c.servis->isleyiciEkle(KITAP_SAYFASI_ISI, [d, servis](anytype::AnytypeIstemcisi&, const AnytypeIsi&, QString* hata) {
            QMutexLocker l(&d->kilit);
            ++d->sayi;
            if (!d->ertele) return true;
            servis->sinamaEksikKayitErtele();
            *hata = u"sınama: eksik kayıt"_s;
            return false;
        });
        const auto sayi = [d] {
            QMutexLocker l(&d->kilit);
            return d->sayi;
        };
        o.depo->durumYaz(anytype::kelime_durum::AKTARIM_DURUM, u"bitti"_s);
        c.hazirYap();
        QTRY_COMPARE_WITH_TIMEOUT(sayi(), 1, 3000);
        {
            QMutexLocker l(&d->kilit);
            d->ertele = false;
        }
        // Kelime işi koşar; yayılımı ertelenmiş kitap işine birleşir; iş bitince kitap işi hemen koşar.
        c.isEkle(KELIME_SAYFASI_ISI, u"hakikat"_s);
        QTRY_VERIFY_WITH_TIMEOUT(s->anahtarlar(KELIME_SAYFASI_ISI).contains(u"hakikat"_s), 3000);
        QTRY_COMPARE_WITH_TIMEOUT(sayi(), 2, 3000);
        SAKIN(c);
    }

    // 8c düzeltme turu 1 (M5): bölme kuralı (kitap sayfası planı) değişince sayfası olan her kitap bir kez yeniden yazılır;
    // görüntüsü olup sayfası açılmamış kitap (yalnız okunmuş, aktarımın tabanı) açılmaz. Sürüm yazılınca bir daha olmaz.
    void plan_surumu_degisince_sayfalar_bir_kez_yazilir()
    {
        sinama::kulliyatGerek();
        Okur o;
        o.not_(u"n1"_s, SOZLER, u"bir"_s);
        o.not_(u"n2"_s, LEMALAR, u"iki"_s);
        o.okundu(MEKTUBAT, 1);
        Calisan c(o.ayar());
        auto s = Sayac::kur(c);
        c.hazirYap();
        c.haberVer();
        auto sayfalar = [&] {
            QStringList l = s->anahtarlar(KITAP_SAYFASI_ISI);
            l.sort();
            return l;
        };
        QTRY_COMPARE_WITH_TIMEOUT(sayfalar(), (QStringList{LEMALAR, MEKTUBAT, SOZLER}), 3000);
        QTRY_COMPARE(o.durum(AnytypeEsitleyici::PLAN_SURUMU), QString::number(anytype::PLAN_SURUMU));
        QTRY_COMPARE(c.kuyruk(), 0);
        // Eski planla yazılmış kurulum: sürüm eski, iki kitabın sayfası var, üçüncüsünün yok.
        o.depo->durumYaz(AnytypeEsitleyici::PLAN_SURUMU, u"1"_s);
        o.depo->durumYaz(u"anytype.sayfa."_s + SOZLER, u"sayfa-s"_s);
        o.depo->durumYaz(u"anytype.sayfa."_s + LEMALAR, u"sayfa-l"_s);
        s->temizle();
        c.haberVer();
        QTRY_COMPARE_WITH_TIMEOUT(sayfalar(), (QStringList{LEMALAR, SOZLER}), 3000);
        QTRY_COMPARE(o.durum(AnytypeEsitleyici::PLAN_SURUMU), QString::number(anytype::PLAN_SURUMU));
        QTest::qWait(500);
        QCOMPARE(sayfalar(), (QStringList{LEMALAR, SOZLER}));
        // Bir kez: sonraki değişiklik haberi yeni iş getirmez.
        s->temizle();
        c.haberVer();
        QTest::qWait(800);
        QCOMPARE(s->al().size(), 0);
    }

    // ---- İnceleme düzeltmeleri (P24) ----

    // Bu cihazda açılmamış hesapta ilk aktarım, alanın ilk eşitlemesi bitmeden başlamaz; sayfa açabilecek işler de bekler.
    void test_ilk_aktarim_alanin_esitlenmesini_bekler()
    {
        sinama::kulliyatGerek();
        Okur o(false);
        o.not_(u"n1"_s, SOZLER, u"bir"_s);
        AnytypeServisi::Ayar a = o.ayar();
        a.ag = anytype::AgKipi::Varsayilan;
        a.alanYoklamaMs = 100;
        a.alanTavanMs = 1500;
        a.cekmeAraligiMs = 1000;   // tavandan sonra seyrek yoklama
        Calisan c(std::move(a));
        auto s = Sayac::kur(c);
        auto esitleme = std::make_shared<QMutex>();
        auto yanit = std::make_shared<QJsonObject>(QJsonObject{{u"status"_s, u"syncing"_s}, {u"pending_object_count"_s, 7}});
        c.servis->sinamaAlanEsitlemesi([esitleme, yanit] {
            QMutexLocker l(esitleme.get());
            return *yanit;
        });
        QSignalSpy bekleme(c.servis.get(), &AnytypeServisi::aktarimBeklemesi);
        c.hazirYap();
        c.isEkle(NOT_YAZ_ISI, u"n1"_s, QJsonObject{{u"kitap"_s, SOZLER}});   // Defter'den: sayfa açabilir
        QTRY_VERIFY_WITH_TIMEOUT(!bekleme.isEmpty() && bekleme.last().at(0).toInt() == 1, 3000);
        QTest::qWait(500);
        QCOMPARE(s->al().size(), 0);
        QCOMPARE(o.durum(AnytypeEsitleyici::AKTARIM_DURUM), u"<yok>"_s);
        // Beş dakikalık tavan (burada 1,5 sn) dolunca kullanıcıya söylenir, beklemeyi sürdürür.
        QTRY_VERIFY_WITH_TIMEOUT(bekleme.last().at(0).toInt() == 2, 4000);
        QCOMPARE(s->al().size(), 0);
        {
            QMutexLocker l(esitleme.get());
            *yanit = QJsonObject{{u"status"_s, u"synced"_s}, {u"pending_object_count"_s, 0}};
        }
        QTRY_COMPARE_WITH_TIMEOUT(o.durum(AnytypeEsitleyici::AKTARIM_DURUM), u"bitti"_s, 5000);
        SAKIN(c);
        QCOMPARE(s->anahtarlar(KITAP_SAYFASI_ISI), QStringList{SOZLER});
        QCOMPARE(s->anahtarlar(NOT_YAZ_ISI), QStringList{u"n1"_s});
        QCOMPARE(bekleme.last().at(0).toInt(), 0);
        QCOMPARE(o.durum(u"anytype.alan.esitlendi"_s), u"1"_s);
    }

    // Var olan hesapta "Kitaplar" alanı görünmüyorsa hesabın ilk eşitlemesi beklenir; bitince de yoksa açılır.
    void test_ikinci_cihazda_alan_esitlenmeden_acilmaz()
    {
        sinama::kulliyatGerek();
        Okur o(false);
        o.not_(u"n1"_s, SOZLER, u"bir"_s);
        SahteAlanlar a;
        Calisan c(o.ikinciCihazAyari());
        auto s = Sayac::kur(c);
        QSignalSpy bekleme(c.servis.get(), &AnytypeServisi::aktarimBeklemesi);
        c.hesapAc(a.sunucu.adres());
        c.isEkle(NOT_YAZ_ISI, u"n1"_s, QJsonObject{{u"kitap"_s, SOZLER}});
        QTRY_VERIFY_WITH_TIMEOUT(!bekleme.isEmpty() && bekleme.last().at(0).toInt() == 1, 3000);
        QCOMPARE(c.durum(), AnytypeDurumu::Hazir);
        QTRY_VERIFY_WITH_TIMEOUT(bekleme.last().at(0).toInt() == 2, 4000);   // tavan: kullanıcıya söylenir, beklemeyi sürdürür
        QCOMPARE(a.acilanSayisi(), 0);
        QCOMPARE(s->al().size(), 0);
        QCOMPARE(c.kuyruk(), 1);
        const int once = a.al([](SahteAlanlar& x) { return x.yoklama; });
        a.esitlendi();
        QTRY_COMPARE_WITH_TIMEOUT(o.durum(AnytypeEsitleyici::AKTARIM_DURUM), u"bitti"_s, 5000);
        QCOMPARE(a.acilanSayisi(), 1);
        QVERIFY(a.al([](SahteAlanlar& x) { return x.yoklama; }) - once >= 3);
        QCOMPARE(o.durum(u"anytype.alan"_s), u"acilan1"_s);
        SAKIN(c);
        QCOMPARE(s->anahtarlar(KITAP_SAYFASI_ISI), QStringList{SOZLER});
        QCOMPARE(s->anahtarlar(NOT_YAZ_ISI), QStringList{u"n1"_s});
        QCOMPARE(bekleme.last().at(0).toInt(), 0);
    }

    // Beklenirken öbür cihazın alanı inerse o kullanılır; ilk aktarım onun eşitlenmesini de bekler.
    void test_beklenirken_inen_alan_kullanilir()
    {
        Okur o(false);
        o.not_(u"n1"_s, SOZLER, u"bir"_s);
        SahteAlanlar a;
        Calisan c(o.ikinciCihazAyari());
        auto s = Sayac::kur(c);
        QSignalSpy bekleme(c.servis.get(), &AnytypeServisi::aktarimBeklemesi);
        c.hesapAc(a.sunucu.adres());
        QTRY_VERIFY_WITH_TIMEOUT(a.al([](SahteAlanlar& x) { return x.yoklama; }) >= 2, 3000);
        a.al([](SahteAlanlar& x) { x.alanlar << std::pair{u"telefonun"_s, u"Kitaplar"_s}; });
        QTRY_COMPARE_WITH_TIMEOUT(o.durum(u"anytype.alan"_s), u"telefonun"_s, 3000);
        QTest::qWait(500);
        QCOMPARE(o.durum(AnytypeEsitleyici::AKTARIM_DURUM), u"<yok>"_s);
        QVERIFY(bekleme.last().at(0).toInt() > 0);
        a.esitlendi();
        QTRY_COMPARE_WITH_TIMEOUT(o.durum(AnytypeEsitleyici::AKTARIM_DURUM), u"bitti"_s, 5000);
        QCOMPARE(a.acilanSayisi(), 0);
    }

    // Çevrimdışı ya da durumunu hiç bildirmeyen motorda alan açılmaz; servis çalışır, kullanıcıya durum söylenir.
    void test_esitleme_bilinmezken_alan_acilmaz_data()
    {
        QTest::addColumn<QString>("durum");
        QTest::newRow("çevrimdışı") << u"offline"_s;
        QTest::newRow("bağlanıyor") << u"connecting"_s;
        QTest::newRow("yanıt yok") << QString();
        QTest::newRow("hesabın hiçbir alanı inmemiş") << u"synced"_s;
    }
    void test_esitleme_bilinmezken_alan_acilmaz()
    {
        QFETCH(QString, durum);
        Okur o(false);
        o.not_(u"n1"_s, SOZLER, u"bir"_s);
        SahteAlanlar a;
        a.al([&](SahteAlanlar& x) {
            x.esitlemeYanitsiz = durum.isEmpty();
            x.esitleme = {{u"status"_s, durum}, {u"pending_object_count"_s, 0}};
            if (durum == u"synced"_s) x.alanlar.clear();
        });
        Calisan c(o.ikinciCihazAyari());
        auto s = Sayac::kur(c);
        QSignalSpy bekleme(c.servis.get(), &AnytypeServisi::aktarimBeklemesi);
        c.hesapAc(a.sunucu.adres());
        QTRY_VERIFY_WITH_TIMEOUT(!bekleme.isEmpty() && bekleme.last().at(0).toInt() == 2, 4000);
        QTest::qWait(500);
        QCOMPARE(a.acilanSayisi(), 0);
        QCOMPARE(c.durum(), AnytypeDurumu::Hazir);
        QCOMPARE(o.durum(u"anytype.alan"_s), u"<yok>"_s);
        // Beklerken hesaptan çıkılabilir.
        c.yurut([&] { c.servis->cikis(); });
        QTRY_COMPARE_WITH_TIMEOUT(c.durum(), AnytypeDurumu::Kurulmamis, 3000);
        QTRY_COMPARE_WITH_TIMEOUT(bekleme.last().at(0).toInt(), 0, 3000);
        a.al([](SahteAlanlar& x) { x.alanlar = {{u"kisisel"_s, u"Alanım"_s}}; });
        a.esitlendi();
        QTest::qWait(500);
        QCOMPARE(a.acilanSayisi(), 0);
    }

    // Beklenen alanın hazırlığı düşerse yeniden denenir, ikinci bir alan açılmaz; üç kez düşerse hata gösterilir.
    void test_beklenen_alanin_hazirligi_yeniden_denenir_data()
    {
        QTest::addColumn<int>("dusen");
        QTest::newRow("iki kez düşer") << 2;
        QTest::newRow("hep düşer") << 100;
    }
    void test_beklenen_alanin_hazirligi_yeniden_denenir()
    {
        QFETCH(int, dusen);
        Okur o(false);
        SahteAlanlar a;
        a.al([&](SahteAlanlar& x) { x.dusecekTur = dusen; });
        a.esitlendi();
        Calisan c(o.ikinciCihazAyari());
        auto s = Sayac::kur(c);
        QSignalSpy bekleme(c.servis.get(), &AnytypeServisi::aktarimBeklemesi);
        c.hesapAc(a.sunucu.adres());
        if (dusen < 3) {
            QTRY_COMPARE_WITH_TIMEOUT(o.durum(AnytypeEsitleyici::AKTARIM_DURUM), u"bitti"_s, 5000);
            QCOMPARE(c.durum(), AnytypeDurumu::Hazir);
        } else {
            QTRY_VERIFY_WITH_TIMEOUT(c.durum() != AnytypeDurumu::Hazir, 5000);
        }
        QCOMPARE(a.acilanSayisi(), 1);
        QTRY_COMPARE_WITH_TIMEOUT(bekleme.last().at(0).toInt(), 0, 2000);
    }

    // Hesap açılınca ve yerel ağda alan hemen açılır.
    void test_bu_cihazda_acilan_hesapta_alan_hemen_acilir_data()
    {
        QTest::addColumn<bool>("yerel");
        QTest::newRow("yeni hesap") << false;
        QTest::newRow("yerel ağ") << true;
    }
    void test_bu_cihazda_acilan_hesapta_alan_hemen_acilir()
    {
        QFETCH(bool, yerel);
        Okur o(false);
        SahteAlanlar a;
        AnytypeServisi::Ayar y = o.ikinciCihazAyari();
        if (yerel) y.ag = anytype::AgKipi::YalnizYerel;
        Calisan c(std::move(y));
        auto s = Sayac::kur(c);
        c.hesapAc(a.sunucu.adres(), !yerel);
        QCOMPARE(a.acilanSayisi(), 1);
        QCOMPARE(a.al([](SahteAlanlar& x) { return x.yoklama; }), 0);
        QCOMPARE(c.durum(), AnytypeDurumu::Hazir);
    }

    // ---- Yarım kalan alan açma, inmemiş alan, geçici hata (telefonun AlanHazirligiTest / AlanYuklemeTest'i) ----

    // D1: alanı açılamayan yeni hesap, sonraki açılışta var olan hesap gibi bekler: bu arada başka cihazda "Kitaplar" açılmış
    // olabilir. Eski sürümün bıraktığı izler (hesap.burada, alan.esitlendi) de beklemeyi kaldırmaz.
    void test_alani_acilamayan_yeni_hesap_sonra_bekler_data()
    {
        QTest::addColumn<bool>("eskiSurum");
        QTest::newRow("bu sürüm") << false;
        QTest::newRow("eski sürümün izleri") << true;
    }
    void test_alani_acilamayan_yeni_hesap_sonra_bekler()
    {
        QFETCH(bool, eskiSurum);
        Okur o(false);
        SahteAlanlar a;
        if (eskiSurum) {
            for (const auto& [k, d] : {std::pair{u"anytype.hesap"_s, u"hesap"_s}, {u"anytype.hesap.burada"_s, u"hesap"_s},
                     {u"anytype.alan.esitlendi"_s, u"1"_s}})
                o.depo->durumYaz(k, d);
        } else {
            a.al([](SahteAlanlar& x) { x.acmaKodu = 400; });
            Calisan c(o.ikinciCihazAyari());
            c.hesapAc(a.sunucu.adres(), true);
            QCOMPARE(c.durum(), AnytypeDurumu::Kurulmamis);   // 4xx kesin: hemen biter
            QCOMPARE(a.acmaSayisi(), 1);
            a.al([](SahteAlanlar& x) { x.acmaKodu = -1; });
        }
        const int once = a.acmaSayisi();
        Calisan c(o.ikinciCihazAyari());
        auto s = Sayac::kur(c);
        c.hesapAc(a.sunucu.adres());
        QCOMPARE(c.durum(), AnytypeDurumu::Hazir);
        QTest::qWait(500);
        QCOMPARE(a.acmaSayisi(), once);
        // Öbür cihazın alanı indi, şeması iniyor: o da ikinci kez açılmaz.
        a.al([](SahteAlanlar& x) { x.alanlar << std::pair{u"telefonun"_s, u"Kitaplar"_s}; });
        QTRY_COMPARE_WITH_TIMEOUT(o.durum(u"anytype.alan"_s), u"telefonun"_s, 3000);
        QTest::qWait(500);
        QCOMPARE(a.semaAcilan(), 0);
        a.semaIndi();
        a.esitlendi();
        QTRY_COMPARE_WITH_TIMEOUT(o.durum(AnytypeEsitleyici::AKTARIM_DURUM), u"bitti"_s, 5000);
        QCOMPARE(a.acmaSayisi(), once);
        QCOMPARE(a.semaAcilan(), 0);
    }

    // D1: sonucu bilinmeyen açma isteği kendiliğinden yinelenmez: ne o oturumda ne yeniden açılışta. Süre dolunca hata gösterilir;
    // sonra alanlar eşitlenmişken "Yeni alan aç" hemen çıkar, yalnız basınca açılır.
    void test_sonucu_belirsiz_acma_yinelenmez_data()
    {
        QTest::addColumn<int>("kod");
        QTest::newRow("500") << 500;
        QTest::newRow("yanıt yok") << 0;
    }
    void test_sonucu_belirsiz_acma_yinelenmez()
    {
        QFETCH(int, kod);
        Okur o(false);
        SahteAlanlar a;
        a.al([&](SahteAlanlar& x) { x.acmaKodu = kod; });
        a.esitlendi();
        {
            Calisan c(o.ikinciCihazAyari());
            QSignalSpy hata(c.servis.get(), &AnytypeServisi::hata);
            c.hesapAc(a.sunucu.adres(), true);
            QCOMPARE(c.durum(), AnytypeDurumu::Hazir);   // giriş yanmaz, alan listede aranır
            QCOMPARE(hata.size(), 0);
            QTRY_VERIFY_WITH_TIMEOUT(c.durum() != AnytypeDurumu::Hazir, 5000);
            QCOMPARE(hata.size(), 1);
            QCOMPARE(hata.at(0).at(0).toString(), u"Anytype'ta Kitaplar alanı hazırlanamadı. Yeniden dene."_s);
            QCOMPARE(a.acmaSayisi(), 1);
        }
        a.al([](SahteAlanlar& x) { x.acmaKodu = -1; });
        AnytypeServisi::Ayar y = o.ikinciCihazAyari();
        y.alanTavanMs = 60'000;
        Calisan c(std::move(y));
        QSignalSpy alan(c.servis.get(), &AnytypeServisi::alanDurumu);
        c.hesapAc(a.sunucu.adres());
        QCOMPARE(c.durum(), AnytypeDurumu::Hazir);
        QTRY_COMPARE_WITH_TIMEOUT(sonSorun(alan), 1, 4000);
        QTest::qWait(500);
        QCOMPARE(a.acmaSayisi(), 1);
        QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::yeniAlanAc, Qt::QueuedConnection);
        QTRY_COMPARE_WITH_TIMEOUT(o.durum(u"anytype.alan"_s), u"acilan1"_s, 4000);
        QCOMPARE(a.acmaSayisi(), 2);
        QTRY_COMPARE_WITH_TIMEOUT(sonSorun(alan), 0, 2000);
        QCOMPARE(o.durum(u"anytype.alan.acma"_s), u"<yok>"_s);
    }

    // Eşitlenme beklendikten sonra yapılan açma belirsiz düştü: alan listede aranırken "Yeni alan aç" bir an bile çıkmaz.
    void test_yoklamada_belirsiz_acmada_dugme_cikmaz()
    {
        Okur o(false);
        SahteAlanlar a;
        a.al([](SahteAlanlar& x) { x.acmaKodu = 500; });
        a.esitlendi();
        AnytypeServisi::Ayar y = o.ikinciCihazAyari();
        y.alanTavanMs = 60'000;
        Calisan c(std::move(y));
        QSignalSpy alan(c.servis.get(), &AnytypeServisi::alanDurumu);
        c.hesapAc(a.sunucu.adres());
        QCOMPARE(c.durum(), AnytypeDurumu::Hazir);
        QTRY_VERIFY_WITH_TIMEOUT(c.durum() != AnytypeDurumu::Hazir, 6000);
        QCOMPARE(a.acmaSayisi(), 1);
        for (const auto& l : std::as_const(alan)) QCOMPARE(l.at(0).toInt(), 0);
    }

    // Açma isteği sürerken (ya da düştükten sonra) yeniden basılan "Yeni alan aç" ikinci bir istek için onay sayılmaz.
    void test_acma_surerken_basmak_ikinci_onay_degil()
    {
        Okur o(false);
        SahteAlanlar a;   // "syncing"
        a.al([](SahteAlanlar& x) {
            x.acmaKodu = 500;
            x.acmaGecikmeMs = 500;
        });
        AnytypeServisi::Ayar y = o.ikinciCihazAyari();
        y.alanTavanMs = 200;
        Calisan c(std::move(y));
        QSignalSpy alan(c.servis.get(), &AnytypeServisi::alanDurumu);
        c.hesapAc(a.sunucu.adres());
        QTRY_COMPARE_WITH_TIMEOUT(sonSorun(alan), 1, 4000);
        const auto bas = [&] { QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::yeniAlanAc, Qt::QueuedConnection); };
        bas();
        QTRY_COMPARE_WITH_TIMEOUT(a.acmaSayisi(), 1, 2000);
        bas();
        QTRY_COMPARE_WITH_TIMEOUT(sonSorun(alan), 0, 4000);   // istek düştü, alan listede aranıyor
        bas();
        QTRY_VERIFY_WITH_TIMEOUT(c.durum() != AnytypeDurumu::Hazir, 6000);
        QCOMPARE(a.acmaSayisi(), 1);
    }

    // Bu hesabın saklanan alanı listede yok (motor yükleyemeyip "yok" saydı ya da kullanıcı sildi): eşitlenmiş okumalardan sonra
    // da kendiliğinden yenisi açılmaz, "Yeni alan aç" beklenir; alana bağlı kayıtlar o ana dek kalır. Alan geri gelirse ya da
    // başka bir "Kitaplar" görünürse o kullanılır.
    void test_kayip_saklanan_alanin_yerine_kendiliginden_acilmaz_data()
    {
        QTest::addColumn<QString>("gelen");   // boş: "Yeni alan aç"a basılır
        QTest::newRow("onay") << QString();
        QTest::newRow("geri geldi") << u"benim"_s;
        QTest::newRow("başka Kitaplar") << u"oteki"_s;
    }
    void test_kayip_saklanan_alanin_yerine_kendiliginden_acilmaz()
    {
        QFETCH(QString, gelen);
        Okur o(true);
        const QString esitlenen = u"anytype.esitlenen."_s + SOZLER;
        for (const auto& [k, d] : {std::pair{u"anytype.hesap"_s, u"hesap"_s}, {u"anytype.alan"_s, u"benim"_s},
                 {u"anytype.alan.esitlendi"_s, u"1"_s}, {u"anytype.tur.kitap"_s, u"okur_kitap"_s}, {esitlenen, u"{}"_s}})
            o.depo->durumYaz(k, d);
        SahteAlanlar a;
        a.semaIndi();
        a.durumIndi();
        a.esitlendi();
        AnytypeServisi::Ayar y = o.ikinciCihazAyari();
        y.alanTavanMs = 60'000;
        for (int acilis = 0; acilis < 2; ++acilis) {   // yeniden açılışta da
            Calisan c(y);
            QSignalSpy alan(c.servis.get(), &AnytypeServisi::alanDurumu);
            c.hesapAc(a.sunucu.adres());
            QTRY_COMPARE_WITH_TIMEOUT(sonSorun(alan), 1, 4000);
            QTest::qWait(500);
            QCOMPARE(a.acmaSayisi(), 0);
            QCOMPARE(c.durum(), AnytypeDurumu::Hazir);
            QCOMPARE(o.durum(u"anytype.alan"_s), u"benim"_s);
            QCOMPARE(o.durum(esitlenen), u"{}"_s);
            if (acilis == 0) continue;
            if (gelen.isEmpty()) {
                QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::yeniAlanAc, Qt::QueuedConnection);
            } else {
                a.al([&](SahteAlanlar& x) { x.alanlar << std::pair{gelen, u"Kitaplar"_s}; });
                QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::alaniYenidenAra, Qt::QueuedConnection);
            }
            QTRY_COMPARE_WITH_TIMEOUT(sonSorun(alan), 0, 4000);
            QCOMPARE(o.durum(u"anytype.alan"_s), gelen.isEmpty() ? u"acilan1"_s : gelen);
            QCOMPARE(a.acmaSayisi(), gelen.isEmpty() ? 1 : 0);
        }
    }

    // Saklanan alan başka bir Anytype hesabınınsa bu hesapta kayıp sayılmaz (yeniden açılıştan sonra da): alan eskisi gibi
    // eşitlenince açılır.
    void test_baska_hesabin_alani_kayip_sayilmaz()
    {
        Okur o(false);
        o.depo->durumYaz(u"anytype.hesap"_s, u"onceki-hesap"_s);
        o.depo->durumYaz(u"anytype.alan"_s, u"onceki-alan"_s);
        SahteAlanlar a;   // "syncing"
        AnytypeServisi::Ayar y = o.ikinciCihazAyari();
        y.alanTavanMs = 60'000;
        {
            Calisan c(y);
            c.hesapAc(a.sunucu.adres());
            QCOMPARE(o.durum(u"anytype.hesap"_s), u"hesap"_s);
        }
        a.esitlendi();
        Calisan c(y);
        c.hesapAc(a.sunucu.adres());
        QTRY_COMPARE_WITH_TIMEOUT(o.durum(u"anytype.tur.kitap"_s), u"okur_kitap"_s, 4000);
        QCOMPARE(o.durum(u"anytype.alan"_s), u"acilan1"_s);
        QCOMPARE(o.durum(u"anytype.alan.hesap"_s), u"<yok>"_s);
        QCOMPARE(a.acmaSayisi(), 1);
    }

    // O hesaba dönülünce alan yine onundur: listede yoksa kendiliğinden açılmaz.
    void test_alanin_hesabina_donunce_alan_yine_saklanan()
    {
        Okur o(false);
        o.depo->durumYaz(u"anytype.hesap"_s, u"araya-giren"_s);
        o.depo->durumYaz(u"anytype.alan"_s, u"benim"_s);
        o.depo->durumYaz(u"anytype.alan.hesap"_s, u"hesap"_s);
        SahteAlanlar a;
        a.esitlendi();
        AnytypeServisi::Ayar y = o.ikinciCihazAyari();
        y.alanTavanMs = 60'000;
        Calisan c(y);
        QSignalSpy alan(c.servis.get(), &AnytypeServisi::alanDurumu);
        c.hesapAc(a.sunucu.adres());
        QTRY_COMPARE_WITH_TIMEOUT(sonSorun(alan), 1, 4000);
        QCOMPARE(a.acmaSayisi(), 0);
    }

    // D1: motor alanı açtı ama yanıt düştü: alan listede çıkınca kullanılır (araya yeniden açılış girse de), ikincisi açılmaz.
    void test_acilip_yaniti_dusen_alan_bulunur_data()
    {
        QTest::addColumn<bool>("yenidenAcilis");
        QTest::newRow("aynı oturum") << false;
        QTest::newRow("yeniden açılış") << true;
    }
    void test_acilip_yaniti_dusen_alan_bulunur()
    {
        QFETCH(bool, yenidenAcilis);
        Okur o(false);
        SahteAlanlar a;
        a.al([](SahteAlanlar& x) {
            x.acmaKodu = 0;
            x.acmaAcar = x.acilanGizli = true;
        });
        a.esitlendi();
        AnytypeServisi::Ayar y = o.ikinciCihazAyari();
        y.alanAcmaYanitsizMs = 60'000;
        auto c = std::make_unique<Calisan>(y);
        c->hesapAc(a.sunucu.adres(), true);
        QCOMPARE(c->durum(), AnytypeDurumu::Hazir);
        QTest::qWait(300);
        if (yenidenAcilis) {
            c = std::make_unique<Calisan>(y);
            c->hesapAc(a.sunucu.adres());
        }
        QTest::qWait(700);   // art arda üç "synced" okumaya yeter
        QCOMPARE(a.acmaSayisi(), 1);
        a.al([](SahteAlanlar& x) { x.acilanGizli = false; });
        QTRY_COMPARE_WITH_TIMEOUT(o.durum(u"anytype.tur.kitap"_s), u"okur_kitap"_s, 4000);
        QCOMPARE(o.durum(u"anytype.alan"_s), u"acilan1"_s);
        QCOMPARE(o.durum(u"anytype.alan.acma"_s), u"<yok>"_s);
        QCOMPARE(a.acmaSayisi(), 1);
    }

    // Az önce burada açılan alanın hazırlığı geçici hatayla düşerse eşitlenme beklenmeden sürer.
    void test_yeni_acilan_alanin_hazirligi_surer()
    {
        Okur o(false);
        SahteAlanlar a;   // "syncing"
        a.al([](SahteAlanlar& x) { x.dusecekOzellik = 2; });
        Calisan c(o.ikinciCihazAyari());
        auto s = Sayac::kur(c);
        c.hesapAc(a.sunucu.adres(), true);
        QCOMPARE(c.durum(), AnytypeDurumu::Hazir);
        QTRY_COMPARE_WITH_TIMEOUT(o.durum(u"anytype.tur.kitap"_s), u"okur_kitap"_s, 4000);
        QCOMPARE(a.acmaSayisi(), 1);
        QCOMPARE(o.durum(u"anytype.alan.esitlendi"_s), u"1"_s);
    }

    // D2, ölçülen sıra: boş liste → iki alan, sahte "synced" + uyarı → "syncing" 108 → "synced". Hiçbir şey açılmaz.
    void test_inmemis_alanda_hicbir_sey_acilmaz_data()
    {
        QTest::addColumn<bool>("esitlemeUyarisi");
        QTest::newRow("uyarı eşitlemede de") << true;
        QTest::newRow("uyarı yalnız listelerde") << false;
    }
    void test_inmemis_alanda_hicbir_sey_acilmaz()
    {
        QFETCH(bool, esitlemeUyarisi);
        Okur o(false);
        o.not_(u"n1"_s, SOZLER, u"bir"_s);
        SahteAlanlar a;
        a.al([&](SahteAlanlar& x) {
            x.alanlar.clear();
            x.esitlemeUyarisi = esitlemeUyarisi;
            x.yuklenen = {u"kisisel"_s, u"telefonun"_s};
        });
        Calisan c(o.ikinciCihazAyari());
        auto s = Sayac::kur(c);
        c.hesapAc(a.sunucu.adres());
        QCOMPARE(c.durum(), AnytypeDurumu::Hazir);
        QTest::qWait(300);
        a.al([](SahteAlanlar& x) { x.alanlar = {{u"kisisel"_s, u"Alanım"_s}, {u"telefonun"_s, u"Kitaplar"_s}}; });
        QTest::qWait(1200);   // art arda üç "synced" okumaya fazlasıyla yeter
        QCOMPARE(a.semaAcilan(), 0);
        QCOMPARE(a.acmaSayisi(), 0);
        QCOMPARE(s->al().size(), 0);
        a.semaIndi();
        a.durumIndi();
        a.al([](SahteAlanlar& x) {   // veri iniyor
            x.yuklenen.clear();
            x.esitleme = {{u"status"_s, u"syncing"_s}, {u"pending_object_count"_s, 108}};
        });
        QTRY_COMPARE_WITH_TIMEOUT(o.durum(u"anytype.tur.kitap"_s), u"okur_kitap"_s, 4000);
        QCOMPARE(o.durum(AnytypeEsitleyici::AKTARIM_DURUM), u"<yok>"_s);
        a.esitlendi();
        QTRY_COMPARE_WITH_TIMEOUT(o.durum(AnytypeEsitleyici::AKTARIM_DURUM), u"bitti"_s, 5000);
        QCOMPARE(o.durum(u"anytype.alan"_s), u"telefonun"_s);
        QCOMPARE(a.semaAcilan(), 0);
        QCOMPARE(a.durumAcilanSayisi(), 0);
        QCOMPARE(a.acmaSayisi(), 0);
    }

    // D2: başka alan yüklenirken "Kitaplar" görünmüyor: sahte "synced" okumalarla açılmaz.
    void test_yuklenen_ilk_alan_esitlenmis_sayilmaz()
    {
        Okur o(false);
        SahteAlanlar a;
        a.al([](SahteAlanlar& x) { x.yuklenen = {u"kisisel"_s}; });
        a.esitlendi();
        Calisan c(o.ikinciCihazAyari());
        c.hesapAc(a.sunucu.adres());
        QTest::qWait(1000);
        QCOMPARE(a.acmaSayisi(), 0);
        a.al([](SahteAlanlar& x) { x.yuklenen.clear(); });
        QTRY_COMPARE_WITH_TIMEOUT(a.acmaSayisi(), 1, 4000);
    }

    // D2: alan hiç inmiyor (öbür cihaz verisini göndermeden kapandı): giriş durur, süre dolunca söylenir, inince sürer.
    void test_inmeyen_alan_soylenir()
    {
        Okur o(false);
        SahteAlanlar a;
        a.semaIndi();
        a.durumIndi();
        a.esitlendi();
        a.al([](SahteAlanlar& x) {
            x.alanlar << std::pair{u"telefonun"_s, u"Kitaplar"_s};
            x.yuklenen = {u"telefonun"_s};
        });
        AnytypeServisi::Ayar y = o.ikinciCihazAyari();
        y.alanInmediMs = 1000;
        y.alanTavanMs = 500;
        Calisan c(std::move(y));
        QSignalSpy bekleme(c.servis.get(), &AnytypeServisi::aktarimBeklemesi);
        QSignalSpy alan(c.servis.get(), &AnytypeServisi::alanDurumu);
        QSignalSpy hata(c.servis.get(), &AnytypeServisi::hata);
        c.hesapAc(a.sunucu.adres());
        QCOMPARE(c.durum(), AnytypeDurumu::Hazir);
        QTRY_COMPARE_WITH_TIMEOUT(bekleme.isEmpty() ? 0 : bekleme.last().at(0).toInt(), 1, 1000);
        QTRY_COMPARE_WITH_TIMEOUT(bekleme.last().at(0).toInt(), 3, 4000);
        QTest::qWait(1500);
        QCOMPARE(bekleme.last().at(0).toInt(), 3);
        QCOMPARE(sonSorun(alan), 0);   // yeni alan önerilmez
        QCOMPARE(c.durum(), AnytypeDurumu::Hazir);
        QCOMPARE(hata.size(), 0);
        const int once = a.listeSayisi();
        a.al([](SahteAlanlar& x) { x.yuklenen.clear(); });
        QTRY_COMPARE_WITH_TIMEOUT(bekleme.last().at(0).toInt(), 0, 4000);   // yoklama sürüyordu
        QVERIFY(a.listeSayisi() > once);
        QCOMPARE(a.semaAcilan() + a.acmaSayisi() + a.durumAcilanSayisi(), 0);
    }

    // D2: yazma kapısı ve çıkış penceresi de aynı okumaya bakar: yüklenen alanın "synced"i sayılmaz.
    void test_yuklenen_alanda_yazma_kapisi_kapali()
    {
        Okur o(true);
        SahteAlanlar a;
        a.semaIndi();
        a.durumIndi();
        a.esitlendi();
        a.al([](SahteAlanlar& x) { x.alanlar << std::pair{u"telefonun"_s, u"Kitaplar"_s}; });
        AnytypeServisi::Ayar y = o.ikinciCihazAyari();
        y.kapiYoklamaMs = 100;
        Calisan c(std::move(y));
        auto s = Sayac::kur(c);
        QSignalSpy yuklenmemis(c.servis.get(), &AnytypeServisi::yuklenmemisDegisti);
        c.hesapAc(a.sunucu.adres());
        QCOMPARE(o.durum(u"anytype.tur.kitap"_s), u"okur_kitap"_s);
        a.al([](SahteAlanlar& x) { x.yuklenen = {u"telefonun"_s}; });
        c.yurut([&] { c.servis->sinamaYazmaKapisi(false, true); });
        c.isEkle(KITAP_SAYFASI_ISI, SOZLER);
        QTest::qWait(1000);
        QCOMPARE(s->al().size(), 0);
        QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::yuklenmemisiYokla, Qt::QueuedConnection);
        QTRY_VERIFY_WITH_TIMEOUT(!yuklenmemis.isEmpty(), 2000);
        QCOMPARE(yuklenmemis.last().at(0).toInt(), -1);   // "hepsi yüklendi" denmez
        a.al([](SahteAlanlar& x) { x.yuklenen.clear(); });
        QTRY_COMPARE_WITH_TIMEOUT(s->anahtarlar(KITAP_SAYFASI_ISI), QStringList{SOZLER}, 4000);
    }

    // D3: alan aşamasındaki geçici hata (5xx, yanıt yok) girişi yakmaz: yeniden denenir, var olan alan bulunur.
    void test_gecici_alan_hatasi_girisi_yakmaz_data()
    {
        QTest::addColumn<int>("kod");
        QTest::addColumn<bool>("liste");
        QTest::newRow("liste 500") << 500 << true;
        QTest::newRow("liste yanıtsız") << 0 << true;
        QTest::newRow("özellikler 502") << 502 << false;
    }
    void test_gecici_alan_hatasi_girisi_yakmaz()
    {
        QFETCH(int, kod);
        QFETCH(bool, liste);
        Okur o(false);
        SahteAlanlar a;
        a.semaIndi();
        a.durumIndi();
        a.esitlendi();
        a.al([&](SahteAlanlar& x) {
            x.alanlar << std::pair{u"telefonun"_s, u"Kitaplar"_s};
            x.hataKodu = kod;
            (liste ? x.dusecekListe : x.dusecekOzellik) = 3;
        });
        Calisan c(o.ikinciCihazAyari());
        QSignalSpy durum(c.servis.get(), &AnytypeServisi::durumDegisti);
        QSignalSpy hata(c.servis.get(), &AnytypeServisi::hata);
        c.hesapAc(a.sunucu.adres());
        QCOMPARE(c.durum(), AnytypeDurumu::Hazir);
        QTRY_COMPARE_WITH_TIMEOUT(o.durum(AnytypeEsitleyici::AKTARIM_DURUM), u"bitti"_s, 5000);
        QCOMPARE(o.durum(u"anytype.alan"_s), u"telefonun"_s);
        QCOMPARE(hata.size(), 0);
        for (const auto& d : durum) QVERIFY(d.at(0).value<AnytypeDurumu>() != AnytypeDurumu::Hata);
        QCOMPARE(a.semaAcilan() + a.acmaSayisi(), 0);
    }

    // D3: düzelmeyen 5xx sınırlı sayıda, aralığı açılarak denenir, sonra hata gösterilir; 4xx hemen biter.
    void test_kalici_alan_hatasi_sinirli_denenir_data()
    {
        QTest::addColumn<int>("kod");
        QTest::addColumn<int>("deneme");
        QTest::newRow("500") << 500 << 5;
        QTest::newRow("403") << 403 << 1;
    }
    void test_kalici_alan_hatasi_sinirli_denenir()
    {
        QFETCH(int, kod);
        QFETCH(int, deneme);
        Okur o(false);
        SahteAlanlar a;
        a.al([&](SahteAlanlar& x) {
            x.hataKodu = kod;
            x.dusecekListe = 1000;
        });
        Calisan c(o.ikinciCihazAyari());
        QSignalSpy hata(c.servis.get(), &AnytypeServisi::hata);
        QElapsedTimer t;
        t.start();
        c.hesapAc(a.sunucu.adres());
        if (deneme == 1) QCOMPARE(c.durum(), AnytypeDurumu::Kurulmamis);
        QTRY_COMPARE_WITH_TIMEOUT(hata.size(), 1, 8000);
        QCOMPARE(hata.at(0).at(0).toString(), u"Anytype'ta Kitaplar alanı hazırlanamadı. Yeniden dene."_s);
        QVERIFY(c.durum() != AnytypeDurumu::Hazir);
        if (deneme > 1) QVERIFY2(t.elapsed() >= 1500, qPrintable(QString::number(t.elapsed())));   // 100 + 200 + 400 + 800
        QTest::qWait(500);
        QCOMPARE(a.listeSayisi(), deneme);
    }

    // Y1: saklanan alan, kimliği küçük ama daha yüklenen başka bir "Kitaplar" için bırakılmaz; o inince geçilir.
    void test_calisan_alan_yuklenen_icin_birakilmaz_data()
    {
        QTest::addColumn<bool>("hazir");
        QTest::newRow("hazır") << true;
        QTest::newRow("hazırlığı yarım") << false;
    }
    void test_calisan_alan_yuklenen_icin_birakilmaz()
    {
        QFETCH(bool, hazir);
        Okur o(true);
        for (const auto& [k, d] : {std::pair{u"anytype.alan"_s, u"zz-benim"_s}, {u"anytype.alan.esitlendi"_s, u"1"_s},
                 {u"anytype.tur.kitap"_s, u"okur_kitap"_s}, {u"anytype.esitlenen."_s + SOZLER, u"{}"_s}})
            if (hazir || k != u"anytype.tur.kitap"_s) o.depo->durumYaz(k, d);
        SahteAlanlar a;
        a.semaIndi();
        a.durumIndi();
        a.esitlendi();
        a.al([](SahteAlanlar& x) {
            x.alanlar = {{u"zz-benim"_s, u"Kitaplar"_s}, {u"aa-oteki"_s, u"Kitaplar"_s}};
            x.yuklenen = {u"aa-oteki"_s};
        });
        for (const bool indi : {false, true}) {
            if (indi) a.al([](SahteAlanlar& x) { x.yuklenen.clear(); });
            Calisan c(o.ikinciCihazAyari());
            QSignalSpy alan(c.servis.get(), &AnytypeServisi::alanDurumu);
            QSignalSpy bekleme(c.servis.get(), &AnytypeServisi::aktarimBeklemesi);
            c.hesapAc(a.sunucu.adres());
            QCOMPARE(o.durum(u"anytype.alan"_s), indi ? u"aa-oteki"_s : u"zz-benim"_s);
            QCOMPARE(o.durum(u"anytype.esitlenen."_s + SOZLER), indi ? u"<yok>"_s : u"{}"_s);
            QTRY_VERIFY_WITH_TIMEOUT(!alan.isEmpty() && alan.last().at(1).toBool(), 2000);   // iki alan olduğu yine söylenir
            if (!indi) QVERIFY(bekleme.isEmpty() || bekleme.last().at(0).toInt() == 0);
        }
        QCOMPARE(a.semaAcilan() + a.acmaSayisi(), 0);
    }

    // Ağsız (yerel) hesapta ya da aktarım bir kez başlamışsa beklenmez.
    void test_yerel_hesapta_alan_beklenmez()
    {
        Okur o(false);
        o.not_(u"n1"_s, SOZLER, u"bir"_s);
        AnytypeServisi::Ayar a = o.ayar();
        Calisan c(std::move(a));
        auto s = Sayac::kur(c);
        c.servis->sinamaAlanEsitlemesi([] { return QJsonObject{{u"status"_s, u"syncing"_s}}; });
        c.hazirYap();
        QTRY_COMPARE_WITH_TIMEOUT(o.durum(AnytypeEsitleyici::AKTARIM_DURUM), u"bitti"_s, 3000);
    }

    // ---- P30: "Kitaplar" alanı beklemesinin çıkışı ----

    // Süre dolmadan kullanıcıya bir şey sunulmaz; dolunca "bulunamadı" (Yeniden bak, Yeni alan aç). Basılmadan alan açılmaz.
    // "Yeniden bak" hemen yoklar, süreyi sıfırlamaz. Görünen alan bağlanamıyorsa "Yeni alan aç" yerine "bağlanılamıyor"
    // ve basılsa da açılmaz; bağlanınca basmak alanı açar.
    void test_sure_dolunca_yeni_alan_yalniz_basinca_acilir()
    {
        Okur o(false);
        o.not_(u"n1"_s, SOZLER, u"bir"_s);
        SahteAlanlar a;   // tek alan, hiç eşitlenmiyor
        Calisan c(o.ikinciCihazAyari());
        auto s = Sayac::kur(c);
        QSignalSpy alan(c.servis.get(), &AnytypeServisi::alanDurumu);
        QSignalSpy hata(c.servis.get(), &AnytypeServisi::hata);
        c.hesapAc(a.sunucu.adres());
        QTest::qWait(700);
        QCOMPARE(sonSorun(alan), 0);   // süre (burada 1,5 sn) dolmadı
        QTRY_COMPARE_WITH_TIMEOUT(sonSorun(alan), 1, 4000);
        QTest::qWait(600);
        QCOMPARE(a.acilanSayisi(), 0);
        QCOMPARE(s->al().size(), 0);
        // Yeniden bak: tavandan sonra yoklama seyrek (1 sn), basınca hemen.
        QTest::qWait(150);
        int once = a.yoklamaSayisi();
        QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::alaniYenidenAra, Qt::QueuedConnection);
        QTRY_VERIFY_WITH_TIMEOUT(a.yoklamaSayisi() > once, 500);
        QCOMPARE(sonSorun(alan), 1);   // süre sıfırlanmadı
        // Görünen alan çevrimdışı: düğme yerine "bağlanılamıyor"; basılsa da açılmaz.
        a.al([](SahteAlanlar& x) { x.alanDurumu.insert(u"kisisel"_s, u"offline"_s); });
        QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::alaniYenidenAra, Qt::QueuedConnection);
        QTRY_COMPARE_WITH_TIMEOUT(sonSorun(alan), 2, 1000);
        const int hataOnce = int(hata.size());
        QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::yeniAlanAc, Qt::QueuedConnection);
        QTRY_VERIFY_WITH_TIMEOUT(hata.size() > hataOnce, 1000);
        QTest::qWait(300);
        QCOMPARE(a.acilanSayisi(), 0);
        // Bağlandı: basınca açılır, bekleme biter, işler yürür.
        a.al([](SahteAlanlar& x) { x.alanDurumu.clear(); });
        QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::alaniYenidenAra, Qt::QueuedConnection);
        QTRY_COMPARE_WITH_TIMEOUT(sonSorun(alan), 1, 1000);
        QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::yeniAlanAc, Qt::QueuedConnection);
        QTRY_COMPARE_WITH_TIMEOUT(o.durum(u"anytype.alan"_s), u"acilan1"_s, 2000);
        QCOMPARE(a.acilanSayisi(), 1);
        QTRY_COMPARE_WITH_TIMEOUT(sonSorun(alan), 0, 2000);
        QCOMPARE(o.durum(u"anytype.alan.bekleme"_s), u"<yok>"_s);
        QTRY_COMPARE_WITH_TIMEOUT(o.durum(AnytypeEsitleyici::AKTARIM_DURUM), u"bitti"_s, 5000);   // bu cihazda açıldı
    }

    // "Yeni alan aç"ta liste yeniden okunur: bu arada "Kitaplar" inmişse yenisi açılmaz, o kullanılır.
    void test_yeni_alan_ac_inen_kitaplari_kullanir()
    {
        Okur o(false);
        SahteAlanlar a;
        Calisan c(o.ikinciCihazAyari());
        QSignalSpy alan(c.servis.get(), &AnytypeServisi::alanDurumu);
        c.hesapAc(a.sunucu.adres());
        QTRY_COMPARE_WITH_TIMEOUT(sonSorun(alan), 1, 4000);
        a.semaIndi();
        a.al([](SahteAlanlar& x) { x.alanlar << std::pair{u"telefonun"_s, u"Kitaplar"_s}; });
        QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::yeniAlanAc, Qt::QueuedConnection);
        QTRY_COMPARE_WITH_TIMEOUT(o.durum(u"anytype.alan"_s), u"telefonun"_s, 2000);
        QTRY_COMPARE_WITH_TIMEOUT(sonSorun(alan), 0, 2000);
        QCOMPARE(a.acilanSayisi(), 0);
        QCOMPARE(a.semaAcilan(), 0);
    }

    // Beklemenin başı kalıcıdır: Okur'u kısa kısa açan kullanıcı da süre dolunca düğmeleri görür.
    void test_bekleme_suresi_yeniden_acilista_korunur()
    {
        Okur o(false);
        SahteAlanlar a;
        QString bas;
        {
            Calisan c(o.ikinciCihazAyari());
            QSignalSpy bekleme(c.servis.get(), &AnytypeServisi::aktarimBeklemesi);
            c.hesapAc(a.sunucu.adres());
            QTRY_VERIFY_WITH_TIMEOUT(!bekleme.isEmpty() && bekleme.last().at(0).toInt() == 1, 3000);
            bas = o.durum(u"anytype.alan.bekleme"_s);
            QVERIFY(bas.toLongLong() > simdi() - 60'000);
        }
        // Başlangıç on dakika önceymiş gibi: yeni açılışta süre dolmuş sayılır, baş değişmez.
        const QString eski = QString::number(simdi() - 10 * 60'000);
        o.depo->durumYaz(u"anytype.alan.bekleme"_s, eski);
        AnytypeServisi::Ayar y = o.ikinciCihazAyari();
        y.alanTavanMs = 60'000;
        Calisan c(std::move(y));
        QSignalSpy alan(c.servis.get(), &AnytypeServisi::alanDurumu);
        c.hesapAc(a.sunucu.adres());
        QTRY_COMPARE_WITH_TIMEOUT(sonSorun(alan), 1, 2000);
        QCOMPARE(o.durum(u"anytype.alan.bekleme"_s), eski);
        a.esitlendi();   // hesap eşitlendi, "Kitaplar" yok: açılır, kalıcı baş silinir
        QTRY_COMPARE_WITH_TIMEOUT(o.durum(u"anytype.alan"_s), u"acilan1"_s, 5000);
        QTRY_COMPARE_WITH_TIMEOUT(sonSorun(alan), 0, 2000);
        QCOMPARE(o.durum(u"anytype.alan.bekleme"_s), u"<yok>"_s);
    }

    // İki "Kitaplar" alanı: her cihaz kimliği küçük olanı seçer; Ayarlar'a söylenir.
    void test_iki_kitaplar_alaninda_kucuk_kimlik_secilir()
    {
        Okur o(false);
        SahteAlanlar a;
        a.al([](SahteAlanlar& x) {
            x.alanlar = {{u"zz-telefon"_s, u"Kitaplar"_s}, {u"kisisel"_s, u"Alanım"_s}, {u"aa-masa"_s, u"Kitaplar"_s}};
        });
        a.semaIndi();
        a.esitlendi();
        Calisan c(o.ikinciCihazAyari());
        QSignalSpy alan(c.servis.get(), &AnytypeServisi::alanDurumu);
        c.hesapAc(a.sunucu.adres());
        QCOMPARE(o.durum(u"anytype.alan"_s), u"aa-masa"_s);
        QTRY_VERIFY_WITH_TIMEOUT(!alan.isEmpty() && alan.last().at(1).toBool(), 2000);
        QCOMPARE(sonSorun(alan), 0);
        QCOMPARE(a.acilanSayisi(), 0);
    }

    // Seçilen alan saklanandan farklıysa alana bağlı kayıtlar silinir, işaretli bütün kitaplar yeni alana yeniden
    // aktarılır; gönderilmemiş yazı (Defter kaydı, önceki sürümler, kuyruk) kalır.
    void test_alan_degisince_alana_bagli_kayitlar_temizlenir()
    {
        sinama::kulliyatGerek();
        Okur o(true);
        o.not_(u"n1"_s, SOZLER, u"bir"_s);
        o.not_(u"n2"_s, MEKTUBAT, u"iki"_s);
        for (const auto& [k, d] : {std::pair{u"anytype.alan"_s, u"eski"_s}, {u"anytype.alan.esitlendi"_s, u"1"_s},
                 {u"anytype.esitlenen."_s + SOZLER, u"{}"_s}, {u"anytype.esitlenen."_s + MEKTUBAT, u"{}"_s},
                 {u"anytype.aktarim.son"_s, SOZLER}, {u"anytype.sayfa."_s + SOZLER, u"eskiSayfa"_s},
                 {u"anytype.cift."_s + SOZLER, u"[]"_s}, {u"anytype.sayfadakiler."_s + SOZLER, u"[]"_s},
                 {u"anytype.oturum.nesne"_s, u"eskiNesne"_s}, {u"anytype.defter."_s + SOZLER, u"defter"_s},
                 {u"anytype.onceki."_s + SOZLER, u"onceki"_s}, {u"anytype.kelime.k"_s, u"eskiKelime"_s},
                 {u"anytype.lugat"_s, u"eskiLugat"_s}, {u"anytype.lugat.gorunum.tdv"_s, u"g"_s}, {u"anytype.tur.kelime"_s, u"okur_kelime"_s},
                 {u"anytype.esitlenen-kelime.k"_s, u"0123456789abcdef"_s}, {u"anytype.sema.surum"_s, u"2"_s},
                 {u"anytype.kubbealti.x"_s, u"{}"_s}})
            o.depo->durumYaz(k, d);
        SahteAlanlar a;
        a.al([](SahteAlanlar& x) { x.alanlar = {{u"kisisel"_s, u"Alanım"_s}, {u"yeni"_s, u"Kitaplar"_s}}; });
        a.semaIndi(false);   // yeni alanın kelime şeması henüz inmemiş: eskisinin kayıtları kalmamalı
        a.esitlendi();
        Calisan c(o.ikinciCihazAyari());
        auto s = Sayac::kur(c);
        c.isEkle(NOT_YAZ_ISI, u"n1"_s, QJsonObject{{u"kitap"_s, SOZLER}});   // gönderilmemiş yazı
        c.hesapAc(a.sunucu.adres());
        QCOMPARE(o.durum(u"anytype.alan"_s), u"yeni"_s);
        for (const QString& k : {u"anytype.esitlenen."_s + SOZLER, u"anytype.sayfa."_s + SOZLER, u"anytype.cift."_s + SOZLER,
                 u"anytype.sayfadakiler."_s + SOZLER, u"anytype.oturum.nesne"_s, u"anytype.aktarim.son"_s, u"anytype.kelime.k"_s,
                 u"anytype.lugat"_s, u"anytype.lugat.gorunum.tdv"_s, u"anytype.esitlenen-kelime.k"_s})
            QCOMPARE(o.durum(k), u"<yok>"_s);
        // Eski alanın kelime türü ve şema sürümü gitti; yeni alanda yalnız kitap şeması tam görüldü (C3: kelime şeması beklenir).
        QCOMPARE(o.durum(u"anytype.tur.kelime"_s), u"<yok>"_s);
        QCOMPARE(o.durum(u"anytype.sema.surum"_s), u"1"_s);
        QCOMPARE(o.durum(u"anytype.kubbealti.x"_s), u"{}"_s);   // yerel önbellek alana bağlı değil
        QCOMPARE(o.durum(u"anytype.defter."_s + SOZLER), u"defter"_s);
        QCOMPARE(o.durum(u"anytype.onceki."_s + SOZLER), u"onceki"_s);
        // Yeni alanın eşitlenmesi beklenir, sonra ilk aktarım bütün işaretli kitapları taşır.
        QTRY_COMPARE_WITH_TIMEOUT(o.durum(AnytypeEsitleyici::AKTARIM_DURUM), u"bitti"_s, 5000);
        SAKIN(c);
        QStringList kitaplar = s->anahtarlar(KITAP_SAYFASI_ISI);
        kitaplar.removeDuplicates();
        kitaplar.sort();
        QCOMPARE(kitaplar, (QStringList{MEKTUBAT, SOZLER}));
        QVERIFY(s->anahtarlar(NOT_YAZ_ISI).contains(u"n1"_s));
        QCOMPARE(o.durum(u"anytype.alan.esitlendi"_s), u"1"_s);
    }

    // Düzeltme turu 1, I1: alan değişince sayfadan okunmuş sürümler ("Önceki sürüm", "Okur'daki sürüm") kaybolmaz: Defter'in
    // saklanan önceki hâllerine çevrilir ve notun `not_yaz` işi kuyruğa girer (yeni sayfaya "Önceki sürüm" olarak gider).
    void test_alan_degisince_onceki_surumler_korunur()
    {
        Okur o(true);
        o.not_(u"n1"_s, SOZLER, u"bugünkü"_s);
        o.depo->durumYaz(u"anytype.alan"_s, u"eski"_s);
        o.depo->durumYaz(u"anytype.alan.esitlendi"_s, u"1"_s);
        anytype::defter_kaydi::surumlerYaz(*o.depo, u"n1"_s,
            {{u"Önceki sürüm · Telefon · 12 Ara 2026 14:05"_s, u"telefondaki hâl"_s},
             {u"Okur'daki sürüm · Ofis Mac · 12 Ara 14:06"_s, u"masadaki hâl"_s}});   // ikincisi tanınmayan biçim
        const qint64 once = simdi();
        SahteAlanlar a;
        a.al([](SahteAlanlar& x) { x.alanlar = {{u"yeni"_s, u"Kitaplar"_s}}; });
        a.semaIndi();
        a.esitlendi();
        Calisan c(o.ikinciCihazAyari());
        auto s = Sayac::kur(c);
        c.hesapAc(a.sunucu.adres());
        QCOMPARE(o.durum(u"anytype.alan"_s), u"yeni"_s);
        QCOMPARE(o.durum(u"anytype.surumler.n1"_s), u"<yok>"_s);
        const QList<anytype::OncekiNot> l = anytype::defter_kaydi::oncekiler(*o.depo, u"n1"_s);
        QCOMPARE(l.size(), 2);
        QCOMPARE(l.at(0).metin, u"telefondaki hâl"_s);
        QCOMPARE(l.at(0).ad, u"Telefon"_s);
        QCOMPARE(l.at(1).metin, u"masadaki hâl"_s);
        QCOMPARE(l.at(1).ad, u"Ofis Mac"_s);
        // Minor 2 (8d yeniden denetim): başlıktaki özgün zaman korunur; okunamazsa taşıma anı.
        const QDateTime ozgun = QLocale(QLocale::Turkish, QLocale::Turkey).toDateTime(u"12 Ara 2026 14:05"_s, u"dd MMM yyyy HH:mm"_s);
        QVERIFY(ozgun.isValid());
        QCOMPARE(l.at(0).zaman, ozgun.toMSecsSinceEpoch());
        QVERIFY(l.at(1).zaman >= once);
        QTRY_COMPARE_WITH_TIMEOUT(o.durum(AnytypeEsitleyici::AKTARIM_DURUM), u"bitti"_s, 5000);
        SAKIN(c);
        QVERIFY(s->anahtarlar(NOT_YAZ_ISI).contains(u"n1"_s));
    }

    // Minor 1: hiç alan görünmüyorsa liste inmemiştir: "Yeni alan aç" çıkmaz (sorun 2), basılsa da açılmaz.
    void test_bos_listede_yeni_alan_acilmaz()
    {
        Okur o(false);
        SahteAlanlar a;
        a.al([](SahteAlanlar& x) { x.alanlar.clear(); });
        Calisan c(o.ikinciCihazAyari());
        QSignalSpy alan(c.servis.get(), &AnytypeServisi::alanDurumu);
        QSignalSpy hata(c.servis.get(), &AnytypeServisi::hata);
        c.hesapAc(a.sunucu.adres());
        QTRY_COMPARE_WITH_TIMEOUT(sonSorun(alan), 2, 4000);
        QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::yeniAlanAc, Qt::QueuedConnection);
        QTRY_VERIFY_WITH_TIMEOUT(!hata.isEmpty(), 1500);
        QTest::qWait(300);
        QCOMPARE(a.acilanSayisi(), 0);
    }

    // Adı değiştirilmiş alan saklanan kimlikten tanınır: yenisi açılmaz, beklenmez.
    void test_adi_degisen_alan_kullanilir()
    {
        Okur o(true);
        o.depo->durumYaz(u"anytype.alan"_s, u"benim"_s);
        o.depo->durumYaz(u"anytype.alan.esitlendi"_s, u"1"_s);
        o.depo->durumYaz(u"anytype.esitlenen."_s + SOZLER, u"{}"_s);
        SahteAlanlar a;
        a.al([](SahteAlanlar& x) { x.alanlar = {{u"kisisel"_s, u"Alanım"_s}, {u"benim"_s, u"Okuduklarım"_s}}; });
        a.semaIndi();
        Calisan c(o.ikinciCihazAyari());
        QSignalSpy bekleme(c.servis.get(), &AnytypeServisi::aktarimBeklemesi);
        c.hesapAc(a.sunucu.adres());
        QCOMPARE(o.durum(u"anytype.alan"_s), u"benim"_s);
        QCOMPARE(c.durum(), AnytypeDurumu::Hazir);
        QTest::qWait(300);
        QCOMPARE(a.acilanSayisi(), 0);
        QVERIFY(bekleme.isEmpty() || bekleme.last().at(0).toInt() == 0);
        QCOMPARE(o.durum(u"anytype.esitlenen."_s + SOZLER), u"{}"_s);
    }

    // I2: öbür cihazın alanı listede göründü ama özellikleri ve türü henüz inmedi: üç kez "eşitlendi" okunmadan açılmaz
    // (yeni iç anahtarla ikinci bir `okur_kitap_kimligi` doğardı). İnince hiç açılmaz.
    void test_inen_alanda_sema_ikinci_kez_acilmaz()
    {
        Okur o(false);
        o.not_(u"n1"_s, SOZLER, u"bir"_s);
        SahteAlanlar a;
        a.al([](SahteAlanlar& x) { x.alanlar << std::pair{u"telefonun"_s, u"Kitaplar"_s}; });
        Calisan c(o.ikinciCihazAyari());
        auto s = Sayac::kur(c);
        c.hesapAc(a.sunucu.adres());
        QCOMPARE(c.durum(), AnytypeDurumu::Hazir);
        QTRY_VERIFY_WITH_TIMEOUT(a.yoklamaSayisi() >= 4, 3000);
        QCOMPARE(a.semaAcilan(), 0);
        QCOMPARE(o.durum(u"anytype.tur.kitap"_s), u"<yok>"_s);
        a.semaIndi();
        QTRY_COMPARE_WITH_TIMEOUT(o.durum(u"anytype.tur.kitap"_s), u"okur_kitap"_s, 3000);
        a.esitlendi();
        QTRY_COMPARE_WITH_TIMEOUT(o.durum(AnytypeEsitleyici::AKTARIM_DURUM), u"bitti"_s, 5000);
        QCOMPARE(a.semaAcilan(), 0);
        QCOMPARE(a.acilanSayisi(), 0);
    }

    // Eksik şema, alan üç kez eşitlenmiş okununca açılır (öbür cihaz hiç açmamış ya da eski sürüm).
    void test_eksik_sema_alan_esitlenince_acilir()
    {
        Okur o(false);
        SahteAlanlar a;
        a.al([](SahteAlanlar& x) { x.alanlar << std::pair{u"telefonun"_s, u"Kitaplar"_s}; });
        Calisan c(o.ikinciCihazAyari());
        c.hesapAc(a.sunucu.adres());
        QTest::qWait(400);
        QCOMPARE(a.semaAcilan(), 0);
        a.esitlendi();
        QTRY_COMPARE_WITH_TIMEOUT(o.durum(u"anytype.tur.kitap"_s), u"okur_kitap"_s, 3000);
        QVERIFY(a.semaAcilan() > 0);
        QCOMPARE(a.acilanSayisi(), 0);
    }

    // C3 (P30): Aşama 1 cihazının açtığı, bu cihazda eşitlenmiş bilinen alan (ALAN_ESITLENDI) kelime şemasını taşımıyor. Kısayol
    // kelime şemasına uygulanmaz: alan üç kez "synced + 0 bekleyen" okunmadan özellik/tür açılmaz (öbür cihazın kelime şeması
    // inerken ikinci kopya doğmasın). Beklerken kitap işleri koşar, kelime işi deneme sayılmadan bekler; açılınca hemen koşar.
    void test_kelime_semasi_alan_esitlenmeden_acilmaz()
    {
        Okur o(true);
        o.depo->durumYaz(u"anytype.alan"_s, u"telefonun"_s);
        o.depo->durumYaz(u"anytype.alan.esitlendi"_s, u"1"_s);
        SahteAlanlar a;
        a.al([](SahteAlanlar& x) { x.alanlar << std::pair{u"telefonun"_s, u"Kitaplar"_s}; });
        a.semaIndi(false);
        Calisan c(o.ikinciCihazAyari());
        auto s = Sayac::kur(c);
        auto kelime = std::make_shared<std::atomic<int>>(0);
        c.servis->isleyiciEkle(u"kelime_sayfasi"_s, [kelime](anytype::AnytypeIstemcisi&, const AnytypeIsi&, QString*) {
            ++*kelime;
            return true;
        });
        c.isEkle(u"kelime_sayfasi"_s, u"hakikat"_s);
        c.isEkle(KITAP_SAYFASI_ISI, SOZLER);
        c.hesapAc(a.sunucu.adres());
        QCOMPARE(c.durum(), AnytypeDurumu::Hazir);
        QCOMPARE(o.durum(u"anytype.tur.kitap"_s), u"okur_kitap"_s);
        QTRY_COMPARE_WITH_TIMEOUT(s->anahtarlar(KITAP_SAYFASI_ISI), QStringList{SOZLER}, 3000);
        QTRY_VERIFY_WITH_TIMEOUT(a.yoklamaSayisi() >= 5, 3000);   // kelime şeması yoklanıyor (alanYoklamaMs)
        QCOMPARE(a.semaAcilan(), 0);
        QCOMPARE(kelime->load(), 0);
        QCOMPARE(o.durum(u"anytype.tur.kelime"_s), u"<yok>"_s);
        QCOMPARE(o.durum(u"anytype.sema.surum"_s), u"1"_s);
        const int once = a.yoklamaSayisi();
        a.esitlendi();
        QTRY_COMPARE_WITH_TIMEOUT(o.durum(u"anytype.tur.kelime"_s), u"okur_kelime"_s, 3000);
        QVERIFY(a.yoklamaSayisi() - once >= 3);
        // Eksik yedi özellik (okur_favori ve okur_esleme kitapla ortak, zaten var) ve Kelime türü.
        QCOMPARE(a.semaAcilan(), 8);
        // Okuma şeması (okur_durum) da kendi üç okumasından sonra açılır: sürüm 2'den 3'e çıkar.
        QTRY_COMPARE_WITH_TIMEOUT(o.durum(u"anytype.sema.surum"_s), u"3"_s, 3000);
        QCOMPARE(a.durumAcilanSayisi(), 1);
        QTRY_COMPARE_WITH_TIMEOUT(kelime->load(), 1, 2000);
        QCOMPARE(a.acilanSayisi(), 0);
    }

    // I5: kelime şeması beklemesi görünür. Bekleme başı alana bağlı kalıcı anahtarda (yoklamalarda değişmez); alanTavanMs dolunca
    // kelimeBeklemesiDegisti(true) bir kez (düzeltme 2, I-1: hata değil, bilgi durumu; `hata` yayılmaz); bekleyen kelime işi
    // göstergenin "bekleyen"inde sayılmaz (sürekli "eşitleniyor" demesin). Şema açılınca anahtar silinir, durum false olur.
    void test_kelime_semasi_beklemesi_gorunur()
    {
        Okur o(true);
        o.depo->durumYaz(u"anytype.alan"_s, u"telefonun"_s);
        o.depo->durumYaz(u"anytype.alan.esitlendi"_s, u"1"_s);
        SahteAlanlar a;
        a.al([](SahteAlanlar& x) { x.alanlar << std::pair{u"telefonun"_s, u"Kitaplar"_s}; });
        a.semaIndi(false);
        Calisan c(o.ikinciCihazAyari());   // alanTavanMs = 1500
        auto s = Sayac::kur(c);
        QSignalSpy hatalar(c.servis.get(), &AnytypeServisi::hata);
        QSignalSpy bekleyen(c.servis.get(), &AnytypeServisi::bekleyenDegisti);
        QSignalSpy bekleme(c.servis.get(), &AnytypeServisi::kelimeBeklemesiDegisti);
        QSignalSpy kelimeler(c.servis.get(), &AnytypeServisi::bekleyenKelimeDegisti);
        c.servis->isleyiciEkle(u"kelime_sayfasi"_s, [](anytype::AnytypeIstemcisi&, const AnytypeIsi&, QString*) { return true; });
        c.isEkle(u"kelime_sayfasi"_s, u"hakikat"_s);
        c.hesapAc(a.sunucu.adres());
        QTRY_VERIFY_WITH_TIMEOUT(o.durum(u"anytype.sema.bekleme"_s) != u"<yok>"_s, 3000);
        const QString bas = o.durum(u"anytype.sema.bekleme"_s);
        const auto uyari = [&] {
            int n = 0;
            for (const QList<QVariant>& b : bekleme) n += b.at(0).toBool();
            return n;
        };
        QTest::qWait(800);
        QCOMPARE(uyari(), 0);   // tavandan önce söylenmez
        QTRY_COMPARE_WITH_TIMEOUT(uyari(), 1, 3000);
        QTest::qWait(800);
        QCOMPARE(uyari(), 1);   // bir kez
        QCOMPARE(o.durum(u"anytype.sema.bekleme"_s), bas);
        QVERIFY(!bekleyen.isEmpty());
        QCOMPARE(bekleyen.last().at(0).toInt(), 0);   // bekleyen kelime işi "gönderilmeyi bekleyen" sayılmaz (çıkış beklemesi)
        QVERIFY(!kelimeler.isEmpty());
        QCOMPARE(kelimeler.last().at(0).toInt(), 1);   // C-I2: ama gösterge bilir ("eşitli" demez)
        QCOMPARE(c.kuyruk(), 1);
        a.esitlendi();
        QTRY_COMPARE_WITH_TIMEOUT(o.durum(u"anytype.tur.kelime"_s), u"okur_kelime"_s, 3000);
        QTRY_COMPARE_WITH_TIMEOUT(c.kuyruk(), 0, 3000);
        QCOMPARE(o.durum(u"anytype.sema.bekleme"_s), u"<yok>"_s);
        QTRY_VERIFY_WITH_TIMEOUT(!bekleme.isEmpty() && !bekleme.last().at(0).toBool(), 2000);   // şema açıldı: durum kalkar
        QTRY_COMPARE_WITH_TIMEOUT(kelimeler.last().at(0).toInt(), 0, 2000);
        for (const QList<QVariant>& h : hatalar) QVERIFY2(!h.at(0).toString().contains(u"eşitlenmesini"_s), qPrintable(h.at(0).toString()));
    }

    // m1 (C3 a): bu oturumda bu cihazda açılan alan kelime şemasını beklemeden açar (yoklama yok).
    void test_bu_cihazda_acilan_alanda_kelime_semasi_beklemez()
    {
        Okur o(false);
        SahteAlanlar a;
        Calisan c(o.ikinciCihazAyari());
        c.hesapAc(a.sunucu.adres(), true);
        QCOMPARE(a.acilanSayisi(), 1);
        QCOMPARE(o.durum(u"anytype.tur.kelime"_s), u"okur_kelime"_s);
        QCOMPARE(o.durum(u"anytype.sema.surum"_s), u"3"_s);   // okuma şeması da beklemeden (test_durum_ozelligi_bir_kez)
        QCOMPARE(a.yoklamaSayisi(), 0);
    }

    // m1 (C3): kelime şeması bu alanda bir kez açılmışsa (sema.surum = 2) eksik şema (kullanıcı bir özelliği sildi) beklemeden açılır.
    void test_surum_ikiyken_eksik_kelime_semasi_beklemeden_acilir()
    {
        Okur o(true);
        o.depo->durumYaz(u"anytype.alan"_s, u"telefonun"_s);
        o.depo->durumYaz(u"anytype.alan.esitlendi"_s, u"1"_s);
        o.depo->durumYaz(u"anytype.sema.surum"_s, u"2"_s);
        SahteAlanlar a;
        a.al([](SahteAlanlar& x) { x.alanlar << std::pair{u"telefonun"_s, u"Kitaplar"_s}; });
        a.semaIndi(false);
        Calisan c(o.ikinciCihazAyari());
        c.hesapAc(a.sunucu.adres());
        QCOMPARE(c.durum(), AnytypeDurumu::Hazir);
        QCOMPARE(o.durum(u"anytype.tur.kelime"_s), u"okur_kelime"_s);
        QCOMPARE(a.semaAcilan(), 8);
    }

    // m1 (C3): cihazlar arası asıl koruma: yazım kapalıyken (öbür cihaz kaydediyor: Kaydetmiyor) yoklama kelime şemasını açmaz,
    // alan eşitli olsa da; oturum serbest kalınca açar.
    void test_yazim_kapaliyken_kelime_semasi_acilmaz()
    {
        Okur o(true);
        o.depo->durumYaz(u"anytype.alan"_s, u"telefonun"_s);
        o.depo->durumYaz(u"anytype.alan.esitlendi"_s, u"1"_s);
        SahteAlanlar a;
        a.al([](SahteAlanlar& x) { x.alanlar << std::pair{u"telefonun"_s, u"Kitaplar"_s}; });
        a.semaIndi(false);
        SahteOturum oturum;
        AnytypeServisi::Ayar y = o.ikinciCihazAyari();
        y.oturumAcik = true;
        y.cihaz = u"A"_s;
        y.cihazAdi = u"Ev"_s;
        y.oturumAraligiMs = 100;
        const qint64 t = simdi();
        oturum.kayit.cihaz = u"B"_s;
        oturum.kayit.ad = u"Cep"_s;
        oturum.kayit.acilis = t - 60000;
        oturum.kayit.nabiz = t;
        Calisan c(std::move(y));
        c.servis->isleyiciEkle(u"kelime_sayfasi"_s, [](anytype::AnytypeIstemcisi&, const AnytypeIsi&, QString*) { return true; });
        c.isEkle(u"kelime_sayfasi"_s, u"hakikat"_s);
        c.hesapAc(a.sunucu.adres());
        c.yurut([&] { c.servis->sinamaOturumKur(oturum, u"A"_s, u"Ev"_s, t); });
        QTRY_COMPARE_WITH_TIMEOUT([&] {
            int d = -1;
            c.yurut([&] { d = int(c.servis->sinamaDenetci()->durum()); });
            return d;
        }(), int(anytype::OturumDenetcisi::Durum::Kaydetmiyor), 5000);
        const int once = a.semaAcilan();
        a.esitlendi();
        QTest::qWait(1200);   // yazım açık olsaydı üç yoklama (100 ms) ve açılış çoktan olurdu
        QCOMPARE(a.semaAcilan(), once);
        QCOMPARE(o.durum(u"anytype.tur.kelime"_s), u"<yok>"_s);
        {
            QMutexLocker l(&oturum.kilit);   // öbür cihaz oturumu bıraktı
            oturum.kayit = {};
        }
        QTRY_COMPARE_WITH_TIMEOUT(o.durum(u"anytype.tur.kelime"_s), u"okur_kelime"_s, 8000);
    }

    // A2-28/A2-31 R1: yazma kapısı kapalıyken (burada Okur sunucusunun ilk çekmesi bitmedi) alan eşitlense de kelime şeması
    // açılmaz (tür/özellik POST'u yok); kapı açılınca açılır, bekleyen kelime işi de gider.
    void test_yazma_kapisi_kapaliyken_kelime_semasi_acilmaz()
    {
        Okur o(true);
        o.depo->durumYaz(u"anytype.alan"_s, u"telefonun"_s);
        o.depo->durumYaz(u"anytype.alan.esitlendi"_s, u"1"_s);
        SahteAlanlar a;
        a.al([](SahteAlanlar& x) { x.alanlar << std::pair{u"telefonun"_s, u"Kitaplar"_s}; });
        a.semaIndi(false);
        Calisan c(o.ikinciCihazAyari());
        auto kelime = std::make_shared<std::atomic<int>>(0);
        c.servis->isleyiciEkle(u"kelime_sayfasi"_s, [kelime](anytype::AnytypeIstemcisi&, const AnytypeIsi&, QString*) {
            ++*kelime;
            return true;
        });
        c.isEkle(u"kelime_sayfasi"_s, u"hakikat"_s);
        c.hesapAc(a.sunucu.adres());
        c.yurut([&] { c.servis->sinamaYazmaKapisi(true, false); });
        const int once = a.semaAcilan();
        a.esitlendi();
        // Kapı açık olsaydı üç yoklama ve açılış çoktan olurdu (test_kelime_semasi_alan_esitlenmeden_acilmaz). Bakım yalnız
        // zamanlayıcıyla değil başka işlerle de uyanır: her 100 ms yeni iş eklenir (her ekleme bakımı çalıştırır).
        for (int i = 0; i < 12; ++i) {
            c.isEkle(u"kelime_sayfasi"_s, u"k"_s + QString::number(i));
            QTest::qWait(100);
        }
        QCOMPARE(a.semaAcilan(), once);
        QCOMPARE(o.durum(u"anytype.tur.kelime"_s), u"<yok>"_s);
        QCOMPARE(kelime->load(), 0);
        c.yurut([&] { c.servis->sinamaYazmaKapisi(true, true); });
        QTRY_COMPARE_WITH_TIMEOUT(o.durum(u"anytype.tur.kelime"_s), u"okur_kelime"_s, 5000);
        QTRY_COMPARE_WITH_TIMEOUT(kelime->load(), 13, 5000);
    }

    // ---- Okuma şeması (Aşama 3 Görev 5): okur_durum (Durum; select: Okunuyor, Bitti). C8, K3, K4, K5 ----

    // (a) Bu cihazda açılan alanda beklemeden, bir kez oluşturulur; Kitap türüne op kanalıyla eklenir (K4: gövdede yalnız `ops`,
    // `property_definitions` yok). İkinci hazırlık (yeniden giriş) yeniden oluşturmaz, seçenek ucuna hiç yazılmaz.
    void test_durum_ozelligi_bir_kez()
    {
        Okur o(false);
        SahteAlanlar a;
        {
            Calisan c(o.ikinciCihazAyari());
            c.hesapAc(a.sunucu.adres(), true);
            QCOMPARE(c.durum(), AnytypeDurumu::Hazir);
            QCOMPARE(a.durumAcilanSayisi(), 1);
            QCOMPARE(QJsonDocument::fromJson(a.al([](SahteAlanlar& x) { return x.durumGovdesi; })).object(),
                (QJsonObject{{u"key"_s, u"okur_durum"_s}, {u"name"_s, u"Durum"_s}, {u"format"_s, u"select"_s},
                    {u"options"_s, QJsonArray{QJsonObject{{u"name"_s, u"Okunuyor"_s}}, QJsonObject{{u"name"_s, u"Bitti"_s}}}}}));
            QVERIFY(okumaSemasiHazir(c));
            QCOMPARE(o.durum(u"anytype.ozellik.okur_durum"_s), u"okur_durum"_s);
            QCOMPARE(o.durum(u"anytype.sema.surum"_s), u"3"_s);
            QCOMPARE(a.yoklamaSayisi(), 0);
            QCOMPARE(a.turYamasiSayisi(), 1);
            QVERIFY(a.al([](SahteAlanlar& x) { return x.turYamasiYolu; }).endsWith("/types/okur_kitap"));
            const QJsonObject yama = QJsonDocument::fromJson(a.al([](SahteAlanlar& x) { return x.turYamasiGovdesi; })).object();
            QCOMPARE(yama.keys(), QStringList{u"ops"_s});
            QCOMPARE(yama.value(u"ops"_s).toArray(),
                (QJsonArray{QJsonObject{{u"op"_s, u"add_property"_s}, {u"property"_s, u"okur_durum"_s}, {u"section"_s, u"featured"_s}}}));
            QCOMPARE(o.durum(u"anytype.sema.durum-turde"_s), u"1"_s);
        }
        // Yeniden giriş (yeni oturum): özellik de türe ekleme de yinelenmez.
        Calisan c2(o.ikinciCihazAyari());
        c2.hesapAc(a.sunucu.adres());
        QCOMPARE(c2.durum(), AnytypeDurumu::Hazir);
        QVERIFY(okumaSemasiHazir(c2));
        QCOMPARE(a.durumAcilanSayisi(), 1);
        QCOMPARE(a.turYamasiSayisi(), 1);
        QCOMPARE(a.al([](SahteAlanlar& x) { return x.secenekYazimi; }), 0);
        QCOMPARE(o.durum(u"anytype.sema.surum"_s), u"3"_s);
    }

    // (b, d) Bu cihazın açmadığı alanda okur_durum yokken alan üç kez eşitlenmiş okunmadan oluşturulmaz (öbür cihazınki inerken
    // ikinci kopya doğmasın). Beklerken alan hazırdır, kitap işi koşar; okuma şeması hazır değildir (sayfa Durum'suz yazılır).
    void test_durum_ozelligi_alan_esitlenmeden_acilmaz()
    {
        Okur o(true);
        o.depo->durumYaz(u"anytype.alan"_s, u"telefonun"_s);
        o.depo->durumYaz(u"anytype.alan.esitlendi"_s, u"1"_s);
        SahteAlanlar a;
        a.al([](SahteAlanlar& x) { x.alanlar << std::pair{u"telefonun"_s, u"Kitaplar"_s}; });
        a.semaIndi();
        Calisan c(o.ikinciCihazAyari());
        auto s = Sayac::kur(c);
        c.isEkle(KITAP_SAYFASI_ISI, SOZLER);
        c.hesapAc(a.sunucu.adres());
        QCOMPARE(c.durum(), AnytypeDurumu::Hazir);
        QTRY_COMPARE_WITH_TIMEOUT(s->anahtarlar(KITAP_SAYFASI_ISI), QStringList{SOZLER}, 3000);   // kitap işi beklemedi
        QTRY_VERIFY_WITH_TIMEOUT(a.yoklamaSayisi() >= 5, 3000);
        QCOMPARE(a.durumAcilanSayisi(), 0);
        QVERIFY(!okumaSemasiHazir(c));
        QCOMPARE(o.durum(u"anytype.ozellik.okur_durum"_s), u"<yok>"_s);
        QCOMPARE(o.durum(u"anytype.sema.surum"_s), u"2"_s);
        // İki eşitli okuma yetmez: araya eşitlenmemiş okuma girince sayaç sıfırlanır.
        const int once = a.yoklamaSayisi();
        a.esitlendi();
        QTRY_COMPARE_WITH_TIMEOUT(a.durumAcilanSayisi(), 1, 3000);
        QVERIFY(a.yoklamaSayisi() - once >= 3);
        QTRY_VERIFY_WITH_TIMEOUT(okumaSemasiHazir(c), 2000);
        QCOMPARE(o.durum(u"anytype.sema.surum"_s), u"3"_s);
        QCOMPARE(a.semaAcilan(), 0);
        const int yoklama = a.yoklamaSayisi();
        QTest::qWait(400);
        QCOMPARE(a.yoklamaSayisi(), yoklama);   // hazır olunca yoklama biter
        QCOMPARE(a.durumAcilanSayisi(), 1);
    }

    // Öbür cihazın açtığı okur_durum inmiş: oluşturulmaz, beklenmez; hemen hazır.
    void test_inen_durum_ozelligi_yeniden_acilmaz()
    {
        Okur o(true);
        o.depo->durumYaz(u"anytype.alan"_s, u"telefonun"_s);
        o.depo->durumYaz(u"anytype.alan.esitlendi"_s, u"1"_s);
        SahteAlanlar a;
        a.al([](SahteAlanlar& x) { x.alanlar << std::pair{u"telefonun"_s, u"Kitaplar"_s}; });
        a.semaIndi();
        a.durumIndi();
        Calisan c(o.ikinciCihazAyari());
        c.hesapAc(a.sunucu.adres());
        QCOMPARE(c.durum(), AnytypeDurumu::Hazir);
        QVERIFY(okumaSemasiHazir(c));
        QCOMPARE(a.durumAcilanSayisi(), 0);
        QCOMPARE(a.yoklamaSayisi(), 0);
        QCOMPARE(o.durum(u"anytype.sema.surum"_s), u"3"_s);
        QCOMPARE(a.turYamasiSayisi(), 1);
    }

    // (c) K3: yazma kapısı kapalıyken (Okur sunucusunun ilk çekmesi bitmedi) okur_durum iki yoldan da oluşturulmaz: alan
    // hazırlığında (kitap ve kelime şeması orada kapıya bakmadan açılır; okuma şeması bu istisnanın dışında) ve bakım
    // yoklamasında. Türe ekleme de yapılmaz. Kapı açılınca oluşturulur.
    void test_yazma_kapisi_kapaliyken_durum_ozelligi_acilmaz()
    {
        Okur o(false);
        SahteAlanlar a;
        AnytypeServisi::Ayar y = o.ikinciCihazAyari();
        y.okurCekmesiBekle = true;
        Calisan c(std::move(y));
        c.hesapAc(a.sunucu.adres(), true);   // alan bu cihazda açıldı: eşitleme beklemesi yok, yalnız kapı
        QCOMPARE(c.durum(), AnytypeDurumu::Hazir);
        QCOMPARE(o.durum(u"anytype.tur.kelime"_s), u"okur_kelime"_s);   // şema istisnası: kitap ve kelime şeması açıldı
        QCOMPARE(a.durumAcilanSayisi(), 0);
        QVERIFY(!okumaSemasiHazir(c));
        for (int i = 0; i < 8; ++i) {   // bakım başka işlerle de uyanır
            c.isEkle(u"bos"_s, u"k"_s + QString::number(i));
            QTest::qWait(100);
        }
        QCOMPARE(a.durumAcilanSayisi(), 0);
        QCOMPARE(a.turYamasiSayisi(), 0);
        QCOMPARE(o.durum(u"anytype.sema.surum"_s), u"2"_s);
        c.yurut([&] { c.servis->sinamaYazmaKapisi(true, true); });
        QTRY_COMPARE_WITH_TIMEOUT(a.durumAcilanSayisi(), 1, 5000);
        QTRY_VERIFY_WITH_TIMEOUT(okumaSemasiHazir(c), 2000);
        QCOMPARE(o.durum(u"anytype.sema.surum"_s), u"3"_s);
        QCOMPARE(a.turYamasiSayisi(), 1);
    }

    // K3: inmiş okur_durum kapı kapalıyken de tanınır (okumak yazmak değildir); türe ekleme kapı açılınca yapılır.
    void test_yazma_kapisi_kapaliyken_inen_durum_ozelligi_taninir()
    {
        Okur o(true);
        o.depo->durumYaz(u"anytype.alan"_s, u"telefonun"_s);
        o.depo->durumYaz(u"anytype.alan.esitlendi"_s, u"1"_s);
        SahteAlanlar a;
        a.al([](SahteAlanlar& x) { x.alanlar << std::pair{u"telefonun"_s, u"Kitaplar"_s}; });
        a.semaIndi();
        a.durumIndi();
        AnytypeServisi::Ayar y = o.ikinciCihazAyari();
        y.okurCekmesiBekle = true;
        Calisan c(std::move(y));
        c.hesapAc(a.sunucu.adres());
        QVERIFY(okumaSemasiHazir(c));
        QCOMPARE(a.durumAcilanSayisi(), 0);
        QCOMPARE(a.turYamasiSayisi(), 0);
    }

    // K5: okur_durum var ama iki seçenekten biri yok (kullanıcı silmiş ya da adını değiştirmiş): okuma şeması hazır sayılmaz
    // (sayfalar Durum'suz yazılır), seçenek oluşturulmaz, özellik yeniden açılmaz; kitap işi koşar. Seçenekler yerine gelince
    // (sonraki hazırlık) hazır olur.
    void test_durum_secenegi_eksikse_durum_yazilmaz_data()
    {
        QTest::addColumn<QStringList>("secenekler");
        QTest::newRow("Bitti yok") << QStringList{u"Okunuyor"_s};
        QTest::newRow("Okunuyor yeniden adlandırılmış") << QStringList{u"Okuyorum"_s, u"Bitti"_s};
        QTest::newRow("seçeneksiz") << QStringList{};
    }
    void test_durum_secenegi_eksikse_durum_yazilmaz()
    {
        QFETCH(QStringList, secenekler);
        Okur o(true);
        o.depo->durumYaz(u"anytype.alan"_s, u"telefonun"_s);
        o.depo->durumYaz(u"anytype.alan.esitlendi"_s, u"1"_s);
        o.depo->durumYaz(u"anytype.sema.surum"_s, u"2"_s);
        SahteAlanlar a;
        a.al([](SahteAlanlar& x) { x.alanlar << std::pair{u"telefonun"_s, u"Kitaplar"_s}; });
        a.semaIndi();
        a.durumIndi(secenekler);
        {
            Calisan c(o.ikinciCihazAyari());
            auto s = Sayac::kur(c);
            c.isEkle(KITAP_SAYFASI_ISI, SOZLER);
            c.hesapAc(a.sunucu.adres());
            QCOMPARE(c.durum(), AnytypeDurumu::Hazir);
            QTRY_COMPARE_WITH_TIMEOUT(s->anahtarlar(KITAP_SAYFASI_ISI), QStringList{SOZLER}, 3000);
            QVERIFY(!okumaSemasiHazir(c));
            QCOMPARE(a.durumAcilanSayisi(), 0);
            QCOMPARE(a.al([](SahteAlanlar& x) { return x.secenekYazimi; }), 0);
            QCOMPARE(a.turYamasiSayisi(), 0);
            QCOMPARE(o.durum(u"anytype.sema.surum"_s), u"2"_s);
        }
        a.durumIndi();   // kullanıcı seçenekleri geri getirdi: sonraki girişte hazır
        Calisan c(o.ikinciCihazAyari());
        c.hesapAc(a.sunucu.adres());
        QVERIFY(okumaSemasiHazir(c));
        QCOMPARE(a.durumAcilanSayisi(), 0);
        QCOMPARE(a.al([](SahteAlanlar& x) { return x.secenekYazimi; }), 0);
        QCOMPARE(o.durum(u"anytype.sema.surum"_s), u"3"_s);
    }

    // K4: Kitap türüne ekleme ucu hata verirse okuma şeması yine hazırdır (Durum nesne özelliği olarak yazılır); ekleme sonraki
    // hazırlıkta yeniden denenir.
    void test_ture_ekleme_hatasi_okuma_semasini_durdurmaz()
    {
        Okur o(false);
        SahteAlanlar a;
        a.al([](SahteAlanlar& x) { x.turYamasiDuser = true; });
        {
            Calisan c(o.ikinciCihazAyari());
            c.hesapAc(a.sunucu.adres(), true);
            QCOMPARE(c.durum(), AnytypeDurumu::Hazir);
            QVERIFY(okumaSemasiHazir(c));
            QCOMPARE(a.durumAcilanSayisi(), 1);
            QCOMPARE(a.turYamasiSayisi(), 1);
            QCOMPARE(o.durum(u"anytype.sema.surum"_s), u"3"_s);
            QCOMPARE(o.durum(u"anytype.sema.durum-turde"_s), u"<yok>"_s);
        }
        a.al([](SahteAlanlar& x) { x.turYamasiDuser = false; });
        {
            Calisan c(o.ikinciCihazAyari());
            c.hesapAc(a.sunucu.adres());
            QVERIFY(okumaSemasiHazir(c));
            QCOMPARE(a.turYamasiSayisi(), 2);
            QCOMPARE(o.durum(u"anytype.sema.durum-turde"_s), u"1"_s);
        }
        Calisan c(o.ikinciCihazAyari());
        c.hesapAc(a.sunucu.adres());
        QVERIFY(okumaSemasiHazir(c));
        QCOMPARE(a.turYamasiSayisi(), 2);   // eklendi: bu alanda bir daha gönderilmez
        QCOMPARE(a.durumAcilanSayisi(), 1);
    }

    // Okuma şeması kelime şemasından önce hazır olursa (okur_durum inmiş, kelime şeması daha inmemiş) sürüm 3'e çıkmaz: çıksa
    // kelime şemasının "alan üç kez eşitlenmiş okunmadan açılmaz" beklemesi (sürüm < 2, C3) atlanır, öbür cihazınkinin ikinci
    // kopyası doğardı. Kelime şeması hazır olunca sürüm 3 olur.
    void test_once_hazir_olan_okuma_semasi_kelime_beklemesini_atlatmaz()
    {
        Okur o(true);
        o.depo->durumYaz(u"anytype.alan"_s, u"telefonun"_s);
        o.depo->durumYaz(u"anytype.alan.esitlendi"_s, u"1"_s);
        SahteAlanlar a;
        a.al([](SahteAlanlar& x) { x.alanlar << std::pair{u"telefonun"_s, u"Kitaplar"_s}; });
        a.semaIndi(false);
        a.durumIndi();
        Calisan c(o.ikinciCihazAyari());
        c.servis->isleyiciEkle(u"kelime_sayfasi"_s, [](anytype::AnytypeIstemcisi&, const AnytypeIsi&, QString*) { return true; });
        c.isEkle(u"kelime_sayfasi"_s, u"hakikat"_s);   // kelime şeması yalnız bekleyen kelime işi varken yoklanır
        c.hesapAc(a.sunucu.adres());
        QCOMPARE(c.durum(), AnytypeDurumu::Hazir);
        QVERIFY(okumaSemasiHazir(c));
        QTRY_VERIFY_WITH_TIMEOUT(a.yoklamaSayisi() >= 5, 3000);
        QCOMPARE(a.semaAcilan(), 0);
        QCOMPARE(o.durum(u"anytype.tur.kelime"_s), u"<yok>"_s);
        QCOMPARE(o.durum(u"anytype.sema.surum"_s), u"1"_s);
        a.esitlendi();
        QTRY_COMPARE_WITH_TIMEOUT(o.durum(u"anytype.tur.kelime"_s), u"okur_kelime"_s, 3000);
        QCOMPARE(a.semaAcilan(), 8);
        QTRY_COMPARE_WITH_TIMEOUT(o.durum(u"anytype.sema.surum"_s), u"3"_s, 2000);
        QCOMPARE(a.durumAcilanSayisi(), 0);
    }

    // (e) Sürüm 3 iken kelime şemasının hazırlığı onu 2'ye düşürmez (okuma şeması o sırada hazır değilken bile: K5 hâli).
    void test_kelime_semasi_surumu_ucten_ikiye_dusurmez()
    {
        Okur o(true);
        o.depo->durumYaz(u"anytype.alan"_s, u"telefonun"_s);
        o.depo->durumYaz(u"anytype.alan.esitlendi"_s, u"1"_s);
        o.depo->durumYaz(u"anytype.sema.surum"_s, u"3"_s);
        SahteAlanlar a;
        a.al([](SahteAlanlar& x) { x.alanlar << std::pair{u"telefonun"_s, u"Kitaplar"_s}; });
        a.semaIndi(false);                 // kelime şeması eksik (kullanıcı silmiş): sürüm ≥ 2 olduğu için beklemeden açılır
        a.durumIndi({u"Okunuyor"_s});      // okuma şeması hazır değil: 3'ü yeniden yazacak kimse yok
        Calisan c(o.ikinciCihazAyari());
        c.hesapAc(a.sunucu.adres());
        QCOMPARE(c.durum(), AnytypeDurumu::Hazir);
        QCOMPARE(o.durum(u"anytype.tur.kelime"_s), u"okur_kelime"_s);
        QCOMPARE(a.semaAcilan(), 8);
        QVERIFY(!okumaSemasiHazir(c));
        QCOMPARE(o.durum(u"anytype.sema.surum"_s), u"3"_s);
    }

    // Hesaptan çıkınca okuma şeması durumu sıfırlanır.
    void test_cikista_okuma_semasi_sifirlanir()
    {
        Okur o(false);
        SahteAlanlar a;
        Calisan c(o.ikinciCihazAyari());
        c.hesapAc(a.sunucu.adres(), true);
        QVERIFY(okumaSemasiHazir(c));
        QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::cikis, Qt::BlockingQueuedConnection);
        QTRY_VERIFY_WITH_TIMEOUT(!okumaSemasiHazir(c), 3000);   // süren bakım varsa çıkış onun bitmesini bekler
        QCOMPARE(o.durum(u"anytype.ozellik.okur_durum"_s), u"<yok>"_s);
        QCOMPARE(o.durum(u"anytype.sema.surum"_s), u"<yok>"_s);
        QCOMPARE(o.durum(u"anytype.sema.durum-turde"_s), u"<yok>"_s);
    }

    // K13: "Hesaptan çık" Kubbealtı önbelleğini bırakır (hesaba değil sözlüğe bağlı); kelime durumları gider.
    void test_cikista_kubbealti_kalir()
    {
        Okur o(true);
        for (const QString& k : {u"anytype.kubbealti.x"_s, u"anytype.lugat"_s, u"anytype.kelime.k"_s, u"anytype.tur.kelime"_s,
                 u"anytype.sema.surum"_s, u"anytype.esitlenen-kelime.k"_s})
            o.depo->durumYaz(k, u"1"_s);
        Calisan c(o.ayar());
        QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::cikis, Qt::BlockingQueuedConnection);
        c.durdur();
        QStringList kalan;
        for (const auto& [anahtar, deger] : o.depo->durumlar(u"anytype."_s)) kalan << anahtar;
        QCOMPARE(kalan, QStringList{u"anytype.kubbealti.x"_s});
    }

    // Motor art arda çöküp servis vazgeçince aktarım göstergesi kalkar (minor 1).
    void test_servis_vazgecince_aktarim_gostergesi_kalkar()
    {
        sinama::kulliyatGerek();
        Okur o(false);
        o.not_(u"n1"_s, LEMALAR, u"bir"_s);
        o.not_(u"n2"_s, SOZLER, u"iki"_s);
        Calisan c(o.ayar());
        auto s = Sayac::kur(c);
        s->dusur({LEMALAR});
        QSignalSpy aktarim(c.servis.get(), &AnytypeServisi::aktarimDegisti);
        c.hazirYap();
        QTRY_VERIFY_WITH_TIMEOUT(!aktarim.isEmpty() && aktarim.last().at(1).toInt() == 2, 3000);
        c.yurut([&] { c.servis->sinamaVazgec(); });   // yenidenBaslat'ın sınırı: oturum yok, durum Hata
        QTRY_COMPARE_WITH_TIMEOUT(aktarim.last().at(1).toInt(), 0, 2000);
    }

    // Düşen silme işi beklerken not yeniden yazılırsa iş bayat boş metni taşımaz (minor 2).
    void test_bekleyen_silme_isi_yeni_yazimla_guncellenir()
    {
        sinama::kulliyatGerek();
        Okur o;
        Calisan c(o.ayar());
        auto s = Sayac::kur(c);
        o.not_(u"n1"_s, SOZLER, u"bir"_s);
        c.hazirYap();
        QTRY_COMPARE_WITH_TIMEOUT(s->anahtarlar(NOT_YAZ_ISI), QStringList{u"n1"_s}, 3000);
        SAKIN(c);
        s->dusur({u"n1"_s});
        s->temizle();
        o.sil(isaret_ns::NOT, u"n1"_s);
        c.haberVer();
        QTRY_VERIFY_WITH_TIMEOUT(!s->al(NOT_YAZ_ISI).isEmpty(), 3000);
        QCOMPARE(s->al(NOT_YAZ_ISI)[0].veri, SILINDI_SOZLER);
        o.not_(u"n1"_s, SOZLER, u"geri geldi"_s);
        c.haberVer();
        QTest::qWait(600);
        s->temizle();
        s->dusur({});
        QTRY_VERIFY_WITH_TIMEOUT(!s->al(NOT_YAZ_ISI).isEmpty(), 8000);
        QCOMPARE(s->al(NOT_YAZ_ISI).last().veri, (QJsonObject{{u"kitap"_s, SOZLER}}));
    }

    // Damgası ileride olan başka cihaz notu beklemeden çekilir (minor 3).
    void test_ileri_damgali_not_hemen_cekilir()
    {
        sinama::kulliyatGerek();
        Okur o;
        Calisan c(o.ayar());
        auto s = Sayac::kur(c);
        c.hazirYap();
        QTest::qWait(300);
        SAKIN(c);
        s->temizle();
        o.not_(u"n1"_s, SOZLER, u"gelecekten"_s, TELEFON, simdi() + 3600'000);
        c.haberVer();
        QTRY_COMPARE_WITH_TIMEOUT(s->anahtarlar(KITAP_CEK_ISI), QStringList{SOZLER}, 3000);
    }

    // Kuyruk kaydı yazılamazsa görüntü ilerlemez; sonraki karşılaştırma işi yeniden çıkarır (minor 4).
    void test_kuyruk_yazilamazsa_goruntu_ilerlemez()
    {
        sinama::kulliyatGerek();
        Okur o;
        AnytypeServisi::Ayar a = o.ayar();
        a.cekmeAraligiMs = 1000;
        Calisan c(std::move(a));
        auto s = Sayac::kur(c);
        c.hazirYap();
        QTest::qWait(300);
        c.yurut([&] { c.servis->sinamaKuyrukYazimiBoz(true); });
        o.not_(u"n1"_s, SOZLER, u"bir"_s);
        c.haberVer();
        QTest::qWait(500);
        QCOMPARE(o.durum(AnytypeEsitleyici::GORUNTU_ONEKI + SOZLER), u"<yok>"_s);
        c.yurut([&] { c.servis->sinamaKuyrukYazimiBoz(false); });
        QTRY_VERIFY_WITH_TIMEOUT(o.durum(AnytypeEsitleyici::GORUNTU_ONEKI + SOZLER) != u"<yok>"_s, 4000);
        SAKIN(c);
        QCOMPARE(o.kayitliIs(), 0);
        QVERIFY(s->anahtarlar(KITAP_SAYFASI_ISI).contains(SOZLER));
    }

    // ---- Okuma tetikleri ve kısma (Aşama 3 Görev 6) ----

    void okuma_kaydi_is_uretir()
    {
        Okur o;
        SanalEsitleme s(o);
        s.ilerlet(10'000);
        QVERIFY(s.bitenler.isEmpty());
        o.okuma(SOZLER, 20 * DAKIKA);
        const qint64 t = s.saat;
        s.e->okumaDegisti();
        s.ilerlet(AnytypeEsitleyici::ERTELEME_MS - 1);
        QVERIFY(s.bitenler.isEmpty());
        s.ilerlet(1);
        QCOMPARE(s.anlar(SOZLER), QList<qint64>{t + AnytypeEsitleyici::ERTELEME_MS});
        QVERIFY(s.bitenler[0].is.veri.isEmpty());
        QVERIFY(!o.okumaGoruntusu(SOZLER).isEmpty());
        s.e->okumaDegisti();   // değişen bir şey yok
        s.ilerlet(60 * DAKIKA);
        QCOMPARE(s.bitenler.size(), 1);
        // Özetin öbür alanları da fark sayılır: ilerleme yüzdesi, favori, son okumanın günü.
        const auto degisti = [&](qsizetype beklenen) {
            s.e->okumaDegisti();
            s.ilerlet(AnytypeEsitleyici::ERTELEME_MS + AnytypeEsitleyici::OKUMA_KISMA_MS);
            QCOMPARE(s.anlar(SOZLER).size(), beklenen);
        };
        o.kitapKaydi(SOZLER, 0.10);
        degisti(2);
        o.kitapKaydi(SOZLER, 0.104);   // aynı tam yüzde
        degisti(2);
        o.kitapKaydi(SOZLER, 0.11);
        degisti(3);
        o.kitapKaydi(SOZLER, 0.11, true);
        degisti(4);
        o.kitapKaydi(SOZLER, 0.11, true, QDate(2026, 12, 15));
        degisti(5);
        o.okuma(SOZLER, 20 * DAKIKA + 10'000);   // yuvarlanmış dakika aynı
        degisti(5);
        o.okuma(SOZLER, 5 * DAKIKA, TELEFON);   // öbür cihazın katkısı
        degisti(6);
    }

    void okuma_isi_bes_dakikada_bir()
    {
        Okur o;
        SanalEsitleme s(o);
        o.okuma(SOZLER, 10 * DAKIKA);
        s.e->okumaDegisti();
        s.ilerlet(DAKIKA);
        QCOMPARE(s.anlar(SOZLER).size(), 1);
        const qint64 ilk = s.anlar(SOZLER)[0];
        for (int i = 1; i <= 2; ++i) {   // 1. ve 2. dakikada yazım
            o.okuma(SOZLER, (10 + i) * DAKIKA);
            s.e->okumaDegisti();
            s.ilerlet(DAKIKA);
        }
        s.ilerlet(ilk + AnytypeEsitleyici::OKUMA_KISMA_MS - 1 - s.saat);
        QCOMPARE(s.anlar(SOZLER).size(), 1);
        o.okuma(SOZLER, 15 * DAKIKA);
        s.e->okumaDegisti();
        s.ilerlet(DAKIKA);
        QCOMPARE(s.anlar(SOZLER), (QList<qint64>{ilk, ilk + AnytypeEsitleyici::OKUMA_KISMA_MS}));
        s.ilerlet(60 * DAKIKA);   // ikinci iş son hâli taşıdı
        QCOMPARE(s.anlar(SOZLER).size(), 2);
    }

    // K6: kısılan fark başka tetik olmadan, kısmanın bittiği anda gider.
    void kisilan_okuma_kendiliginden_gider()
    {
        Okur o;
        SanalEsitleme s(o);
        o.okuma(SOZLER, 10 * DAKIKA);
        s.e->okumaDegisti();
        s.ilerlet(DAKIKA);
        QCOMPARE(s.anlar(SOZLER).size(), 1);
        const qint64 ilk = s.anlar(SOZLER)[0];
        o.okuma(SOZLER, 11 * DAKIKA);
        s.e->okumaDegisti();
        s.ilerlet(20 * DAKIKA);
        QCOMPARE(s.anlar(SOZLER), (QList<qint64>{ilk, ilk + AnytypeEsitleyici::OKUMA_KISMA_MS}));
    }

    // K6: kısılan turda görüntü ilerlemez; kısma bellekte olduğundan uygulama kapanıp açılınca fark ilk turda gider.
    void kisilirken_goruntu_ilerlemez()
    {
        Okur o;
        SanalEsitleme s(o);
        o.okuma(SOZLER, 10 * DAKIKA);
        s.e->okumaDegisti();
        s.ilerlet(DAKIKA);
        const QString once = o.okumaGoruntusu(SOZLER);
        QVERIFY(!once.isEmpty());
        o.okuma(SOZLER, 11 * DAKIKA);
        s.e->okumaDegisti();
        s.ilerlet(DAKIKA);
        QCOMPARE(s.anlar(SOZLER).size(), 1);
        QCOMPARE(o.okumaGoruntusu(SOZLER), once);
        s.kur();
        s.ilerlet(0);
        QCOMPARE(s.anlar(SOZLER).size(), 2);
        QVERIFY(o.okumaGoruntusu(SOZLER) != once);
    }

    // Okuma tetiği daha erkene kurulmuş karşılaştırmayı ertelemez; art arda gelen okuma tetikleri birbirini de.
    void okuma_tetigi_bekleyen_plani_ertelemez()
    {
        Okur o;
        SanalEsitleme s(o);
        s.ilerlet(10'000);
        o.not_(u"n1"_s, SOZLER, u"bir"_s);
        const qint64 t = s.saat;
        s.e->kayitlarDegisti();
        for (int i = 0; i < 5; ++i) {
            s.ilerlet(500);
            s.e->okumaDegisti();
        }
        s.ilerlet(10'000);
        QCOMPARE(s.anlar(u"n1"_s, NOT_YAZ_ISI), QList<qint64>{t + AnytypeEsitleyici::ERTELEME_MS});
        QCOMPARE(s.anlar(SOZLER), QList<qint64>{t + AnytypeEsitleyici::ERTELEME_MS});
        const qint64 t2 = s.saat;
        o.okuma(LEMALAR, 10 * DAKIKA);
        for (int i = 0; i < 5; ++i) {
            s.e->okumaDegisti();
            s.ilerlet(1000);
        }
        QCOMPARE(s.anlar(LEMALAR), QList<qint64>{t2 + AnytypeEsitleyici::ERTELEME_MS});
    }

    // Not, yer imi ve okunan bölüm kısmayı beklemez; o iş okumayı da taşıdığından beş dakika ondan sayılır.
    void not_kismayi_beklemez()
    {
        Okur o;
        SanalEsitleme s(o);
        o.okuma(SOZLER, 10 * DAKIKA);
        s.e->okumaDegisti();
        s.ilerlet(DAKIKA);
        QCOMPARE(s.anlar(SOZLER).size(), 1);
        const QList<std::function<void()>> degisiklikler{[&] { o.not_(u"n1"_s, SOZLER, u"bir"_s); },
            [&] { o.yerImi(u"y1"_s, SOZLER, 2); }, [&] { o.okundu(SOZLER, 3); }};
        int sure = 10;
        for (const auto& f : degisiklikler) {
            const qsizetype once = s.anlar(SOZLER).size();
            f();
            o.okuma(SOZLER, ++sure * DAKIKA);
            const qint64 t = s.saat;
            s.e->kayitlarDegisti();
            s.ilerlet(DAKIKA);
            QCOMPARE(s.anlar(SOZLER).size(), once + 1);
            QCOMPARE(s.anlar(SOZLER).last(), t + AnytypeEsitleyici::ERTELEME_MS);
        }
        const qint64 son = s.anlar(SOZLER).last();
        o.okuma(SOZLER, 20 * DAKIKA);
        s.e->okumaDegisti();
        s.ilerlet(20 * DAKIKA);
        QCOMPARE(s.anlar(SOZLER).size(), 5);
        QCOMPARE(s.anlar(SOZLER).last(), son + AnytypeEsitleyici::OKUMA_KISMA_MS);
    }

    void kitap_kapaninca_hemen()
    {
        Okur o;
        SanalEsitleme s(o);
        o.okuma(SOZLER, 10 * DAKIKA);
        s.e->okumaDegisti();
        s.ilerlet(DAKIKA);
        o.okuma(SOZLER, 11 * DAKIKA);
        s.e->okumaDegisti();
        s.ilerlet(10'000);
        QCOMPARE(s.anlar(SOZLER).size(), 1);   // kısılıyor
        const qint64 t = s.saat;
        s.e->kitapKapandi(SOZLER);
        s.ilerlet(DAKIKA);
        QCOMPARE(s.anlar(SOZLER).size(), 2);
        QCOMPARE(s.anlar(SOZLER)[1], t + AnytypeEsitleyici::ERTELEME_MS);
    }

    void pasiflesince_yalniz_acik_kitabin_kismasi_kalkar()
    {
        Okur o;
        SanalEsitleme s(o);
        o.okuma(SOZLER, 10 * DAKIKA);
        o.okuma(LEMALAR, 10 * DAKIKA);
        s.e->okumaDegisti();
        s.ilerlet(DAKIKA);
        const qint64 ilk = s.anlar(LEMALAR).value(0);
        QVERIFY(ilk > 0);
        o.okuma(SOZLER, 11 * DAKIKA);
        o.okuma(LEMALAR, 11 * DAKIKA);
        s.e->kitapKapandi(SOZLER);
        s.ilerlet(DAKIKA);
        QCOMPARE(s.anlar(SOZLER).size(), 2);
        QCOMPARE(s.anlar(LEMALAR).size(), 1);
        s.ilerlet(20 * DAKIKA);
        QCOMPARE(s.anlar(SOZLER).size(), 2);
        QCOMPARE(s.anlar(LEMALAR), (QList<qint64>{ilk, ilk + AnytypeEsitleyici::OKUMA_KISMA_MS}));
    }

    void okuma_degisti_dizini_yeniden_kurmaz()
    {
        Okur o;
        o.kelimeAktarilmis();
        o.sozcuk(u"hakikat"_s, {}, u"hakikat"_s, 1000);
        SanalEsitleme s(o);
        s.ilerlet(10'000);
        QCOMPARE(s.anlar(u"hakikat"_s, KELIME_SAYFASI_ISI).size(), 1);
        QCOMPARE(s.e->dizinKurmaSayisi(), 1);
        o.okuma(SOZLER, 10 * DAKIKA);
        s.e->okumaDegisti();
        s.ilerlet(10'000);
        s.e->kitapKapandi(SOZLER);
        s.ilerlet(10'000);
        QCOMPARE(s.anlar(SOZLER).size(), 1);
        QCOMPARE(s.anlar(u"hakikat"_s, KELIME_SAYFASI_ISI).size(), 1);
        QCOMPARE(s.e->dizinKurmaSayisi(), 1);
        s.e->kayitlarDegisti();   // karşılaştırma: bu tetik kurdurur
        s.ilerlet(10'000);
        QCOMPARE(s.e->dizinKurmaSayisi(), 2);
    }

    // Günün eşiği günlük satırınınkiyle aynı: bütün cihazların toplamı 60 sn'nin altındaysa gün yok sayılır.
    void esik_alti_gun_is_uretmez()
    {
        Okur o;
        SanalEsitleme s(o);
        o.okuma(SOZLER, 30'000);
        o.okuma(SOZLER, 29'999, TELEFON);
        o.okuma(SOZLER, 59'999, BU_CIHAZ, QDate(2026, 12, 15));   // başka gün: toplanmaz
        o.kitapKaydi(SOZLER, 0.3);
        s.e->okumaDegisti();
        s.ilerlet(10 * DAKIKA);
        QVERIFY(s.bitenler.isEmpty());
        QCOMPARE(o.durum(AnytypeEsitleyici::GORUNTU_ONEKI + SOZLER), u"<yok>"_s);
        o.okuma(SOZLER, 30'000, TELEFON);
        s.e->okumaDegisti();
        s.ilerlet(DAKIKA);
        QCOMPARE(s.anlar(SOZLER).size(), 1);
        // Notu olan kitapta da eşik altı gün tek başına iş üretmez.
        o.not_(u"n1"_s, LEMALAR, u"bir"_s);
        s.e->kayitlarDegisti();
        s.ilerlet(DAKIKA);
        QCOMPARE(s.anlar(LEMALAR).size(), 1);
        o.okuma(LEMALAR, 50'000);
        s.e->okumaDegisti();
        s.ilerlet(10 * DAKIKA);
        QCOMPARE(s.anlar(LEMALAR).size(), 1);
    }

    // K7: yalnız okunmuş kitap (ve yalnız okunmuş bölümü olan) ilk aktarım bitip alan hazır olmadan sayfa almaz; bitince,
    // başka tetik olmadan, tam bir iş alır.
    void yalniz_okunan_kitap_aktarimdan_sonra()
    {
        Okur o(false);
        o.not_(u"n1"_s, SOZLER, u"bir"_s);
        o.okuma(LEMALAR, 10 * DAKIKA);
        o.okuma(MEKTUBAT, 10 * DAKIKA);
        o.okundu(MEKTUBAT, 1);
        SanalEsitleme s(o);
        s.alan = SanalEsitleme::Alan::Bekliyor;
        s.calisir = false;
        s.ilerlet(DAKIKA);
        QVERIFY(s.kuyruk.isEmpty());
        s.alan = SanalEsitleme::Alan::Hazir;
        s.ilerlet(DAKIKA);
        QCOMPARE(o.durum(AnytypeEsitleyici::AKTARIM_DURUM), u"suruyor"_s);
        QCOMPARE(s.kuyruk.size(), 1);
        QCOMPARE(s.kuyruk[0].anahtar, SOZLER);
        const QString asar = u"herkul:risale:asa-yi-musa"_s;
        for (int i = 1; i <= 3; ++i) {   // aktarım sürerken okunur
            o.okuma(LEMALAR, (10 + i) * DAKIKA);
            o.okuma(asar, i * DAKIKA);
            s.e->okumaDegisti();
            s.ilerlet(10 * DAKIKA);
            QCOMPARE(s.kuyruk.size(), 1);
        }
        QVERIFY(o.okumaGoruntusu(LEMALAR).isEmpty());
        s.calisir = true;
        s.kuyruk.clear();
        s.e->isBitti({KITAP_SAYFASI_ISI, SOZLER, {}}, true, false, 0);
        QCOMPARE(o.durum(AnytypeEsitleyici::AKTARIM_DURUM), u"bitti"_s);
        s.ilerlet(DAKIKA);
        for (const QString& k : {LEMALAR, MEKTUBAT, asar}) QCOMPARE(s.anlar(k).size(), 1);
        QCOMPARE(s.anlar(SOZLER).size(), 0);
        s.e->okumaDegisti();
        s.ilerlet(60 * DAKIKA);
        QCOMPARE(s.bitenler.size(), 3);

        // Aktarım bitmiş ama alan hazır değil: yalnız sayfası olmayan kitap bekler, hazır olunca kendiliğinden gider.
        Okur o2;
        o2.depo->durumYaz(u"anytype.sayfa."_s + SOZLER, u"sayfa-s"_s);
        o2.okuma(SOZLER, 10 * DAKIKA);
        o2.okuma(LEMALAR, 10 * DAKIKA);
        SanalEsitleme s2(o2);
        o2.depo->durumYaz(AnytypeEsitleyici::PLAN_SURUMU, QString::number(anytype::PLAN_SURUMU));
        s2.alan = SanalEsitleme::Alan::Bekliyor;
        s2.ilerlet(DAKIKA);
        QCOMPARE(s2.anlar(SOZLER).size(), 1);
        QCOMPARE(s2.anlar(LEMALAR).size(), 0);
        s2.alan = SanalEsitleme::Alan::Hazir;
        s2.ilerlet(DAKIKA);
        QCOMPARE(s2.anlar(LEMALAR).size(), 1);
    }

    // Yükseltme (K14): `o`suz görüntü ve eski plan sürümü aynı kitaba tek iş üretir; sonra yok.
    void eski_goruntu_bir_kez_is()
    {
        Okur o;
        o.okundu(SOZLER, 1);
        o.okundu(LEMALAR, 1);
        o.okuma(SOZLER, 10 * DAKIKA);
        o.okuma(LEMALAR, 10 * DAKIKA);
        for (const QString& k : {SOZLER, LEMALAR}) o.depo->durumYaz(AnytypeEsitleyici::GORUNTU_ONEKI + k, uR"({"b":[1],"n":{},"y":{}})"_s);
        o.depo->durumYaz(u"anytype.sayfa."_s + SOZLER, u"sayfa-s"_s);   // LEMALAR'ın sayfası yok
        o.depo->durumYaz(AnytypeEsitleyici::PLAN_SURUMU, u"2"_s);
        SanalEsitleme s(o);
        s.calisir = false;
        s.ilerlet(DAKIKA);
        QCOMPARE(s.kuyruk.size(), 2);
        QVERIFY(s.bul(KITAP_SAYFASI_ISI, SOZLER) >= 0 && s.bul(KITAP_SAYFASI_ISI, LEMALAR) >= 0);
        QCOMPARE(o.durum(AnytypeEsitleyici::PLAN_SURUMU), QString::number(anytype::PLAN_SURUMU));
        s.calisir = true;
        s.kuyruk.clear();
        s.e->okumaDegisti();
        s.ilerlet(60 * DAKIKA);
        s.kur();
        s.ilerlet(60 * DAKIKA);
        QCOMPARE(s.bitenler.size(), 0);
    }

    // Okur hesabı değişince (yerel veri silindi) okuma kısma sürerken de hemen görüntüden düşer, sayfaya dokunulmaz; yeni
    // hesabın okuması eski hesabın kısmasını beklemez.
    void hesap_silinince_okuma_kisilmaz()
    {
        Okur o;
        SanalEsitleme s(o);
        o.okuma(SOZLER, 10 * DAKIKA);
        s.e->okumaDegisti();
        s.ilerlet(10'000);
        QCOMPARE(s.anlar(SOZLER).size(), 1);
        QVERIFY(!o.okumaGoruntusu(SOZLER).isEmpty());
        o.depo->hesapVerisiniSil();
        s.e->kayitlarDegisti();
        s.ilerlet(10'000);
        QVERIFY(o.okumaGoruntusu(SOZLER).isEmpty());
        QCOMPARE(s.anlar(SOZLER).size(), 1);
        o.okuma(SOZLER, 3 * DAKIKA);
        const qint64 t = s.saat;
        s.e->okumaDegisti();
        s.ilerlet(10'000);
        QCOMPARE(s.anlar(SOZLER).size(), 2);
        QCOMPARE(s.anlar(SOZLER)[1], t + AnytypeEsitleyici::ERTELEME_MS);
    }

    // Düşen sayfa işi (ör. seçeneği silinmiş Durum) kuyrukta beklerken okuma tetiği ne ikinci iş açar ne beklemesini
    // sıfırlar; bekleyen iş sonunda bir kez yazar.
    void okuma_tetigi_dusen_isi_siklastirmaz()
    {
        sinama::kulliyatGerek();
        Okur o;
        AnytypeServisi::Ayar a = o.ayar();
        a.okumaKismaMs = 1;
        Calisan c(std::move(a));
        auto s = Sayac::kur(c);
        s->dusur({SOZLER});
        c.hazirYap();
        o.okuma(SOZLER, 10 * DAKIKA);
        c.yurut([&] { c.servis->okumaDegisti(); });
        QTRY_COMPARE_WITH_TIMEOUT(s->anahtarlar(KITAP_SAYFASI_ISI).size(), 2, 5000);   // ilk deneme ve 1 sn sonraki
        for (int i = 1; i <= 6; ++i) {   // sıradaki deneme 5 sn sonra
            o.okuma(SOZLER, (10 + i) * DAKIKA);
            c.yurut([&] { c.servis->okumaDegisti(); });
            QTest::qWait(300);
        }
        QCOMPARE(s->anahtarlar(KITAP_SAYFASI_ISI).size(), 2);
        QCOMPARE(c.kuyruk(), 1);
        s->dusur({});
        SAKIN(c);
        QTest::qWait(500);
        QCOMPARE(s->anahtarlar(KITAP_SAYFASI_ISI).size(), 3);
        QCOMPARE(o.kayitliIs(), 0);
    }

    // Kuyruk kaydı yazılamadığında iş yalnız bellektedir. Sonraki karşılaştırma onu bulup görüntüyü ilerletirken diske de
    // yazmalı: yoksa kapanan uygulamayla iş kaybolur, fark da görünmez.
    void okuma_isi_diske_girmeden_goruntu_ilerlemez()
    {
        sinama::kulliyatGerek();
        Okur o;
        AnytypeServisi::Ayar a = o.ayar();
        a.cekmeAraligiMs = 1000;
        Calisan c(std::move(a));
        auto s = Sayac::kur(c);
        s->dusur({SOZLER});
        c.hazirYap();
        QTest::qWait(300);
        c.yurut([&] { c.servis->sinamaKuyrukYazimiBoz(true); });
        o.okuma(SOZLER, 10 * DAKIKA);
        c.yurut([&] { c.servis->okumaDegisti(); });
        QTRY_COMPARE_WITH_TIMEOUT(c.kuyruk(), 1, 3000);
        QVERIFY(o.okumaGoruntusu(SOZLER).isEmpty());
        QCOMPARE(o.kayitliIs(), 0);
        c.yurut([&] { c.servis->sinamaKuyrukYazimiBoz(false); });
        QTRY_VERIFY_WITH_TIMEOUT(!o.okumaGoruntusu(SOZLER).isEmpty(), 4000);
        QCOMPARE(o.kayitliIs(), 1);
        QCOMPARE(c.kuyruk(), 1);
    }

    // Okuma şeması (okur_durum) hazır değilken yazılan sayfa Durum'suzdur: şema hazır olunca (burada: öbür cihazın özelliği
    // indi, uygulama yeniden açıldı) o sayfalar bir kez yeniden kuyruğa girer.
    void durumsuz_yazilan_sayfa_sema_hazir_olunca_bir_kez()
    {
        sinama::kulliyatGerek();
        Okur o(true);
        o.depo->durumYaz(u"anytype.alan"_s, u"telefonun"_s);
        o.depo->durumYaz(u"anytype.alan.esitlendi"_s, u"1"_s);
        SahteAlanlar a;
        a.al([](SahteAlanlar& x) { x.alanlar << std::pair{u"telefonun"_s, u"Kitaplar"_s}; });
        a.semaIndi();
        const QString onek = u"anytype.sema.durumsuz."_s;
        {
            Calisan c(o.ikinciCihazAyari());   // alan eşitlenmedi: okur_durum açılmaz; sayfa işi gerçek işleyicide
            c.hesapAc(a.sunucu.adres());
            QVERIFY(!okumaSemasiHazir(c));
            QCOMPARE(o.depo->durumlar(onek).size(), 0);
            c.isEkle(KITAP_SAYFASI_ISI, SOZLER);
            QTRY_COMPARE_WITH_TIMEOUT(o.depo->durumlar(onek).size(), 1, 5000);
            QCOMPARE(o.depo->durumlar(onek)[0].first, onek + SOZLER);
        }
        o.depo->durumOnekiSil(u"anytype.kuyruk."_s);   // sahte alanda düşen iş: yalnız yeniden kuyruğa alma görülsün
        a.durumIndi();
        {
            Calisan c(o.ikinciCihazAyari());
            auto s = Sayac::kur(c);
            c.hesapAc(a.sunucu.adres());
            QVERIFY(okumaSemasiHazir(c));
            QTRY_COMPARE_WITH_TIMEOUT(s->anahtarlar(KITAP_SAYFASI_ISI), QStringList{SOZLER}, 3000);
            QCOMPARE(o.depo->durumlar(onek).size(), 0);
            QTest::qWait(500);
            QCOMPARE(s->anahtarlar(KITAP_SAYFASI_ISI).size(), 1);
        }
        Calisan c(o.ikinciCihazAyari());
        auto s = Sayac::kur(c);
        c.hesapAc(a.sunucu.adres());
        QVERIFY(okumaSemasiHazir(c));
        QTest::qWait(1000);
        QCOMPARE(s->anahtarlar(KITAP_SAYFASI_ISI).size(), 0);
    }

    // Gerçek zincir (main.cpp'nin bağlantısıyla): VeriServisi → VeriVekili → AnytypeVekili → eşitleyici.
    void uctan_uca_veri_servisi_zinciri()
    {
        sinama::kulliyatGerek();
        Okur o;
        VeriVekili* veri = VeriVekili::ornek();
        veri->baslat(o.dizin.path());
        auto dur = qScopeGuard([veri] { veri->durdur(); });
        QTRY_VERIFY_WITH_TIMEOUT(veri->hazir(), 5000);
        QMutex kilit;
        QStringList isler;
        AnytypeVekili v(nullptr);
        v.okumaDegisti();   // servis yokken sessizce geçilir
        v.kitapKapandi(SOZLER);
        v.ayarlariDegistir([a = o.ayar()](AnytypeServisi::Ayar& x) {
            x = a;
            x.okumaKismaMs = 1;
        });
        connect(veri, &VeriVekili::okumaKayitlariDegisti, &v, &AnytypeVekili::okumaDegisti);
        connect(veri, &VeriVekili::anytypeKayitlariDegisti, &v, &AnytypeVekili::kayitlarDegisti);
        v.baslat(o.dizin.path());
        v.isleyiciEkle(KITAP_SAYFASI_ISI, [&](anytype::AnytypeIstemcisi&, const AnytypeIsi& is, QString*) {
            QMutexLocker l(&kilit);
            isler << is.anahtar;
            return true;
        });
        const auto sayi = [&] {
            QMutexLocker l(&kilit);
            return isler.size();
        };
        AnytypeServisi* servis = v.servis();
        QMetaObject::invokeMethod(servis, [servis] { servis->sinamaHazirYap(); }, Qt::BlockingQueuedConnection);
        QTest::qWait(500);
        QCOMPARE(sayi(), 0);
        const qint64 son = QDateTime(QDate(2026, 12, 14), QTime(12, 0)).toMSecsSinceEpoch();
        veri->oturumYaz(SOZLER, son - 20 * DAKIKA, son, 0, 1);
        QTRY_COMPARE_WITH_TIMEOUT(sayi(), 1, 5000);
        QTest::qWait(600);
        QCOMPARE(sayi(), 1);
        QCOMPARE(isler, QStringList{SOZLER});

        // sayfa_cevirmek_tek_basina_is_uretmez: tam yüzde değişmeden konum yazımı sinyal de iş de vermez.
        QSignalSpy okuma(veri, &VeriVekili::okumaKayitlariDegisti);
        veri->konumYaz(SOZLER, u"{}"_s, 0.101);   // 0 → 10
        QTRY_COMPARE_WITH_TIMEOUT(sayi(), 2, 5000);
        QCOMPARE(okuma.size(), 1);
        veri->konumYaz(SOZLER, u"{}"_s, 0.102);
        veri->konumYaz(SOZLER, u"{}"_s, 0.104);
        veri->sonOkumaYaz(SOZLER, u"{}"_s, 0.9);   // kayıtlı konum var: yedek ilerleme yazılmaz
        QTest::qWait(800);
        QCOMPARE(okuma.size(), 1);
        QCOMPARE(sayi(), 2);
        v.durdur();
    }

    // ---- Motorlu (LocalOnly) ----

    // Aşama 3 Görev 6: yalnız okunmuş kitap (not, yer imi, okunan bölüm yok) ilk aktarımdan sonra günlüğü ve özellikleriyle
    // sayfa alır; değişiklik yokken yeni tur işlem göndermez; artan okuma aynı ayın satırını günceller.
    void test_motorlu_okuma_gunlugu_acilista()
    {
        if (motorEnv().isEmpty()) QSKIP("KELAM_ANYTYPE_MOTORU tanımsız; motorlu bölüm atlandı");
        sinama::kulliyatGerek();
        Okur o(false);
        o.okuma(SOZLER, 25 * DAKIKA);
        o.kitapKaydi(SOZLER, 0.12, true);
        AnytypeServisi::Ayar a = o.motorluAyar();
        a.okumaKismaMs = 1;
        Calisan c(std::move(a));
        QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::hesapOlustur, Qt::QueuedConnection);
        QTRY_COMPARE_WITH_TIMEOUT(o.durum(AnytypeEsitleyici::AKTARIM_DURUM), u"bitti"_s, 240000);
        QTRY_VERIFY_WITH_TIMEOUT(!o.okumaGoruntusu(SOZLER).isEmpty(), 30000);
        QVERIFY(o.sakinles(c));
        MotorSayfasi m;
        QJsonObject oz;
        const auto bak = [&] {
            return motorda(c, [&](anytype::AnytypeIstemcisi& i, const QString& alan) {
                m = sayfaOku(i, alan, SOZLER);
                QString h;
                if (const auto n = i.nesneOku(alan, m.kimlik, &h)) oz = anytype::nesneGovdesi(*n).value(u"properties"_s).toObject();
            });
        };
        const auto satir = [&] { return m.metinler.filter(u"14 Ara 2026"_s); };
        QVERIFY(bak());
        QCOMPARE(m.adet, 1);
        QCOMPARE(m.metinler.count(u"📖 Okuma günlüğü"_s), 1);
        QCOMPARE(satir().size(), 1);
        QVERIFY2(satir()[0].contains(u"25 dk"_s), qPrintable(satir()[0]));
        QCOMPARE(oz.value(u"okur_ilerleme"_s).toInt(), 12);
        QVERIFY(oz.value(u"okur_favori"_s).toBool());
        QCOMPARE(oz.value(u"okur_durum"_s).toArray(), QJsonArray{u"Okunuyor"_s});
        QVERIFY(o.depo->durumlar(u"anytype.sema.durumsuz."_s).isEmpty());

        const auto sayfaIsi = [&] {
            int n = 0;
            c.yurut([&] { n = c.servis->sinamaSayfaIsiSayisi(); });
            return n;
        };
        QTest::qWait(1000);
        QVERIFY(o.sakinles(c) && bak());
        const int isler = sayfaIsi();
        const QString etag = m.etag;
        c.yurut([&] { c.servis->okumaDegisti(); });
        c.haberVer();
        QTest::qWait(1500);
        QVERIFY(o.sakinles(c));
        QCOMPARE(sayfaIsi(), isler);
        c.isEkle(KITAP_SAYFASI_ISI, SOZLER);   // iş koşsa da sayfaya hiçbir şey yazılmaz
        QVERIFY(o.sakinles(c) && bak());
        QCOMPARE(sayfaIsi(), isler + 1);
        QCOMPARE(m.etag, etag);

        o.okuma(SOZLER, 40 * DAKIKA);
        c.yurut([&] { c.servis->okumaDegisti(); });
        QTRY_COMPARE_WITH_TIMEOUT(sayfaIsi(), isler + 2, 30000);
        QVERIFY(o.sakinles(c) && bak());
        QCOMPARE(m.metinler.count(u"📖 Okuma günlüğü"_s), 1);
        QCOMPARE(satir().size(), 1);
        QVERIFY2(satir()[0].contains(u"40 dk"_s), qPrintable(satir()[0]));
        QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::kapat, Qt::BlockingQueuedConnection);
    }

    // Eşitleme görüntüsü kaybolmuş cihazda (Anytype hesabından çıkılıp girildi, Okur hesabı değişip geri geldi, not başka
    // cihazda yazılmıştı) Okur'da silinen not Anytype'tan da gider; Anytype'ta o arada değişmiş metin kalır (P24, P20).
    void test_motorlu_goruntusuz_mezar()
    {
        sinama::kulliyatGerek();
        if (motorEnv().isEmpty()) QSKIP("KELAM_ANYTYPE_MOTORU tanımsız; motorlu bölüm atlandı");
        Okur o(false);
        o.not_(N1, SOZLER, u"Birinci not"_s);
        o.not_(N2, SOZLER, u"İkinci not"_s, BU_CIHAZ, 0, 0, 200);
        o.not_(N3, SOZLER, u"Üçüncü not"_s, BU_CIHAZ, 0, 0, 400);
        MotorSayfasi sozler;
        {
            Calisan c(o.motorluAyar());
            QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::hesapOlustur, Qt::QueuedConnection);
            QTRY_COMPARE_WITH_TIMEOUT(o.durum(AnytypeEsitleyici::AKTARIM_DURUM), u"bitti"_s, 240000);
            QVERIFY(o.sakinles(c));
            QVERIFY(motorda(c, [&](anytype::AnytypeIstemcisi& i, const QString& alan) {
                sozler = sayfaOku(i, alan, SOZLER);
                QString h;
                QVERIFY2(i.yamala(alan, sozler.kimlik,
                              QJsonArray{QJsonObject{{u"op"_s, u"update_block"_s}, {u"id"_s, sozler.kayit.notlar[N2].bloklar.value(0)},
                                  {u"set"_s, QJsonObject{{u"text"_s, u"Anytype'ta değişti"_s}}}}},
                              &h),
                    qPrintable(h));
            }));
            QCOMPARE(sozler.notu(N1), QStringList{u"Birinci not"_s});
        }
        o.depo->durumOnekiSil(AnytypeEsitleyici::GORUNTU_ONEKI);
        o.sil(isaret_ns::NOT, N1, TELEFON);
        o.sil(isaret_ns::NOT, N2, TELEFON);
        AnytypeServisi::Ayar a = o.motorluAyar();
        a.otomatikBaslat = true;
        Calisan c(std::move(a));
        QElapsedTimer t;
        t.start();
        auto silindi = [&] {
            return motorda(c, [&](anytype::AnytypeIstemcisi& i, const QString& alan) { sozler = sayfaOku(i, alan, SOZLER); })
                && sozler.adet == 1 && !sozler.kayit.notlar.contains(N1) && !sozler.kayit.notlar.contains(N2);
        };
        bool tamam = false;
        while (!(tamam = silindi()) && t.elapsed() < 60000) QTest::qWait(2000);
        QVERIFY2(tamam, qPrintable(u"sayfa %1, notlar %2"_s.arg(sozler.adet).arg(QStringList(sozler.kayit.notlar.keys()).join(u' '))));
        QVERIFY(o.sakinles(c));
        QVERIFY(motorda(c, [&](anytype::AnytypeIstemcisi& i, const QString& alan) { sozler = sayfaOku(i, alan, SOZLER); }));
        QVERIFY(!sozler.metinler.contains(u"Birinci not"_s));
        QVERIFY(sozler.metinler.contains(u"Anytype'ta değişti"_s));
        QCOMPARE(sozler.notu(N3), QStringList{u"Üçüncü not"_s});
        QVERIFY(o.depo->kayit(isaret_ns::NOT, N2)->silindi);
        QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::kapat, Qt::BlockingQueuedConnection);
    }

    void test_motorlu_ilk_aktarim_silme_ve_cekme()
    {
        sinama::kulliyatGerek();
        if (motorEnv().isEmpty()) QSKIP("KELAM_ANYTYPE_MOTORU tanımsız; motorlu bölüm atlandı");
        Okur o(false);
        o.not_(N1, SOZLER, u"Birinci not"_s);
        o.not_(N2, SOZLER, u"İkinci not"_s, BU_CIHAZ, 0, 0, 200);
        o.not_(N3, SOZLER, u"Üçüncü not"_s, BU_CIHAZ, 0, 0, 400);
        o.yerImi(u"44444444-4444-4444-8444-444444444444"_s, LEMALAR, 2);
        AnytypeServisi::Ayar a = o.motorluAyar();
        a.cekmeAraligiMs = 1000;
        Calisan c(std::move(a));
        QSignalSpy degisen(c.servis.get(), &AnytypeServisi::notlarDegisti);
        QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::hesapOlustur, Qt::QueuedConnection);
        QTRY_COMPARE_WITH_TIMEOUT(o.durum(AnytypeEsitleyici::AKTARIM_DURUM), u"bitti"_s, 240000);
        QVERIFY(o.sakinles(c));

        MotorSayfasi sozler, lemalar;
        auto bak = [&] {
            return motorda(c, [&](anytype::AnytypeIstemcisi& i, const QString& alan) {
                sozler = sayfaOku(i, alan, SOZLER);
                lemalar = sayfaOku(i, alan, LEMALAR);
            });
        };
        QVERIFY(bak());
        QCOMPARE(sozler.adet, 1);
        QCOMPARE(lemalar.adet, 1);
        QCOMPARE(sozler.notu(N1), QStringList{u"Birinci not"_s});
        QCOMPARE(sozler.notu(N2), QStringList{u"İkinci not"_s});
        // Yalnız yer imi olan bölüm ilk yazımda okunmuş sayıldı; kaydı `okunan_bolum`'a girmedi.
        QCOMPARE(anytype::SayfaYazici::yazilmisBolumler(lemalar.kayit), QSet<int>{2});
        QVERIFY(o.depo->kayitlar(okunan_bolum::NS).isEmpty());

        // Hiçbir şey değişmemişken çekme turları ne sayfaya ne Okur'a yazar.
        QTest::qWait(2500);   // kendi yazımımızın tarihi yüzünden gelen son çekmeler
        QVERIFY(o.sakinles(c) && bak());
        auto sayfaIsi = [&] {
            int n = 0;
            c.yurut([&] { n = c.servis->sinamaSayfaIsiSayisi(); });
            return n;
        };
        const QString e1 = sozler.etag, e2 = lemalar.etag;
        const int isler = sayfaIsi(), giden = o.depo->gidenSayisi();
        QTest::qWait(6000);
        c.haberVer();   // kayıtlar aynı: karşılaştırma iş çıkarmaz
        QTest::qWait(600);
        QVERIFY(o.sakinles(c) && bak());
        QCOMPARE(sozler.etag, e1);
        QCOMPARE(lemalar.etag, e2);
        QCOMPARE(sayfaIsi(), isler);
        QCOMPARE(o.depo->gidenSayisi(), giden);
        QCOMPARE(degisen.size(), 0);

        // Okur sunucusundan iki mezar gelir; ikinci notun Anytype'taki metni o arada değişmiş (§7.9).
        QVERIFY(motorda(c, [&](anytype::AnytypeIstemcisi& i, const QString& alan) {
            QString h;
            QVERIFY2(i.yamala(alan, sozler.kimlik,
                          QJsonArray{QJsonObject{{u"op"_s, u"update_block"_s}, {u"id"_s, sozler.kayit.notlar[N2].bloklar.value(0)},
                              {u"set"_s, QJsonObject{{u"text"_s, u"Anytype'ta değişti"_s}}}}},
                          &h),
                qPrintable(h));
            Depo d(o.dizin.filePath(u"kelam.sqlite"_s));
            QVERIFY(d.ac());
            d.yerelSil(isaret_ns::NOT, N1, o.damga(TELEFON));
            d.yerelSil(isaret_ns::NOT, N2, o.damga(TELEFON));
        }));
        c.haberVer();
        QTest::qWait(500);
        QTRY_VERIFY_WITH_TIMEOUT(o.sakinles(c) && bak() && !sozler.kayit.notlar.contains(N1) && !sozler.kayit.notlar.contains(N2), 30000);
        QVERIFY(!sozler.metinler.contains(u"Birinci not"_s));
        QVERIFY(sozler.metinler.contains(u"Anytype'ta değişti"_s));
        QCOMPARE(sozler.notu(N3), QStringList{u"Üçüncü not"_s});
        QVERIFY(o.depo->kayit(isaret_ns::NOT, N2)->silindi);   // Okur'daki silme geri alınmaz

        // Okur'da (düzenleme metni bilinmeden) değişen not beklemeden gider.
        o.not_(N3, SOZLER, u"Üçüncü not değişti"_s, BU_CIHAZ, 0, 0, 400);
        c.haberVer();
        QTRY_VERIFY_WITH_TIMEOUT(bak() && sozler.notu(N3) == QStringList{u"Üçüncü not değişti"_s}, 30000);

        // Anytype'ta değişen not kendiliğinden gelir, yankılanmaz.
        QVERIFY(o.sakinles(c));
        QTest::qWait(2500);
        QVERIFY(o.sakinles(c) && bak());
        QVERIFY(motorda(c, [&](anytype::AnytypeIstemcisi& i, const QString& alan) {
            QString h;
            QVERIFY2(i.yamala(alan, sozler.kimlik,
                          QJsonArray{QJsonObject{{u"op"_s, u"update_block"_s}, {u"id"_s, sozler.kayit.notlar[N3].bloklar.value(0)},
                              {u"set"_s, QJsonObject{{u"text"_s, u"Anytype'ta **yeni**"_s}}}}},
                          &h),
                qPrintable(h));
        }));
        auto okurdaki = [&] { return o.depo->kayit(isaret_ns::NOT, N3)->doc->value(u"note"_s).toString(); };
        QTRY_COMPARE_WITH_TIMEOUT(okurdaki(), u"Anytype'ta yeni"_s, 15000);
        QTRY_COMPARE(degisen.size(), 1);
        QTest::qWait(3000);
        QVERIFY(o.sakinles(c) && bak());
        const QString e3 = sozler.etag;
        const int isler3 = sayfaIsi();
        c.haberVer();
        QTest::qWait(3000);
        QVERIFY(o.sakinles(c) && bak());
        QCOMPARE(sozler.etag, e3);
        QCOMPARE(sayfaIsi(), isler3);
        QCOMPARE(sozler.notu(N3), QStringList{u"Anytype'ta **yeni**"_s});
        QCOMPARE(degisen.size(), 1);
        QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::kapat, Qt::BlockingQueuedConnection);
    }

    // Görev 8 uçtan uca (gerçek motor, LocalOnly): kitapların aktarımından sonra kelimeler teker teker aktarılır; Kelime
    // sayfaları Lügat'ta, kitap sayfasında 🔤 ve kitap metninden Kelime sayfasına bağlantı; aktarım bitince yeni bakış görüntü
    // uzlaştırmasıyla Kelime sayfasına gider.
    void test_motorlu_kelime_aktarimi()
    {
        sinama::kulliyatGerek();
        if (motorEnv().isEmpty()) QSKIP("KELAM_ANYTYPE_MOTORU tanımsız; motorlu bölüm atlandı");
        // Sözler'in ilk bölümünde Herkul anlamı olan bir kelime (bağlantı onun yazılışından).
        const Kulliyat kulliyat(Kaynaklar::herkulKoku());
        const auto bilgi = kulliyat.kitap(SOZLER);
        QVERIFY(bilgi);
        const Bolum b0 = kulliyat.bolum(*bilgi, 0);
        QString kelime;
        for (const Sayfa& sf : b0.sayfalar)
            for (const Blok& bl : sf.bloklar)
                for (const Parca& p : bl.parcalar)
                    if (kelime.isEmpty() && !p.anlam.isEmpty() && p.metin.trimmed() == p.metin && !p.metin.contains(u' '))
                        kelime = p.metin;
        QVERIFY2(!kelime.isEmpty(), "Sözler 0. bölümde anlamlı parça yok");
        const QString katli = katliAnahtar(kelime);
        const QList<KitapBolumu> yalniz{{SOZLER, 0}};
        const auto herkul = HerkulAnlamlari::kur(kulliyat, &yalniz);
        QVERIFY(herkul);
        const auto herkulPay = std::make_shared<const HerkulAnlamlari>(*herkul);

        Okur o(false);
        o.not_(N1, SOZLER, u"Birinci not"_s);
        o.okundu(SOZLER, 0);
        o.sozcuk(u"t1"_s, {}, katli, 1000);
        o.bakis(sozcukAnahtari(u"t1"_s, {}), SOZLER, katli, 1000);
        o.sozcuk(u"t2"_s, {}, u"sabir"_s, 2000);
        AnytypeServisi::Ayar a = o.motorluAyar();
        a.cekmeAraligiMs = 1000;
        Calisan c(std::move(a));
        c.yurut([&] { c.servis->sinamaHerkul([herkulPay] { return herkulPay; }, 600'000); });
        QSignalSpy ilerleme(c.servis.get(), &AnytypeServisi::kelimeAktarimDegisti);
        QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::hesapOlustur, Qt::QueuedConnection);
        QTRY_COMPARE_WITH_TIMEOUT(o.durum(anytype::kelime_durum::AKTARIM_DURUM), u"bitti"_s, 240000);
        QVERIFY(o.sakinles(c));
        QCOMPARE(o.durum(anytype::kelime_durum::AKTARIM_SON), u"sabir"_s);
        QVERIFY(ilerleme.contains(QVariantList{0, 2}));
        QCOMPARE(ilerleme.last(), (QVariantList{0, 0}));

        QString kelimeSayfasi, sabirSayfasi;
        QStringList lugatUyeleri;
        MotorSayfasi sozler;
        const QString lugat = o.durum(anytype::LugatKoleksiyonu::DURUM);   // Depo bu iş parçacığında
        QVERIFY(motorda(c, [&](anytype::AnytypeIstemcisi& i, const QString& alan) {
            QString h;
            const QJsonArray k = i.ara(alan, u"okur_kelime"_s, anytype::KelimeYazici::suzgec(katli), &h);
            QCOMPARE(k.size(), 1);
            kelimeSayfasi = k[0].toObject().value(u"id"_s).toString();
            const QJsonArray s = i.ara(alan, u"okur_kelime"_s, anytype::KelimeYazici::suzgec(u"sabir"_s), &h);
            QCOMPARE(s.size(), 1);
            sabirSayfasi = s[0].toObject().value(u"id"_s).toString();
            const auto l = i.nesneOku(alan, lugat, &h);
            QVERIFY2(l, qPrintable(h));
            lugatUyeleri = anytype::LugatKoleksiyonu::uyeler(anytype::nesneGovdesi(*l));
            sozler = sayfaOku(i, alan, SOZLER);
        }));
        QVERIFY(lugatUyeleri.contains(kelimeSayfasi));
        QVERIFY(lugatUyeleri.contains(sabirSayfasi));
        QCOMPARE(o.durum(anytype::KelimeYazici::durumAnahtari(katli)), kelimeSayfasi);
        // Kitap sayfası: 🔤 listesi ve kitap metnindeki bağlantı (kayıtta kelimenin nesnesi), aktarım sonunda dizin tam.
        QCOMPARE(sozler.adet, 1);
        QVERIFY2(sozler.metinler.join(u'\n').contains(anytype::SayfaYazici::KELIME_BASLIGI), qPrintable(sozler.metinler.join(u'\n')));
        QCOMPARE(sozler.kayit.kelimeler.nesneler.value(katli), kelimeSayfasi);
        QVERIFY(!sozler.kayit.kelimeler.liste.isEmpty());
        QVERIFY(sozler.metinler.join(u'\n').contains(kelimeSayfasi));

        // Aktarımdan sonra olağan eşitleme: "sabır"a Sözler'de bakılınca Kelime sayfası ve kitabın 🔤'sü güncellenir.
        const QString e = sozler.etag;
        o.bakis(sozcukAnahtari(u"t2"_s, {}), SOZLER, u"sabir"_s, 5000);
        c.haberVer();
        QTRY_VERIFY_WITH_TIMEOUT(motorda(c, [&](anytype::AnytypeIstemcisi& i, const QString& alan) { sozler = sayfaOku(i, alan, SOZLER); })
                                     && sozler.kayit.kelimeler.liste.size() >= 1 && sozler.etag != e
                                     && sozler.metinler.join(u'\n').contains(sabirSayfasi),
            60000);
        QVERIFY(o.sakinles(c));
        QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::kapat, Qt::BlockingQueuedConnection);
    }

    // Motor aktarımın ortasında öldürülür, sonra uygulama da kapanır: aktarım sürer, hiçbir kitabın iki sayfası olmaz.
    void test_motorlu_kesintide_tek_sayfa()
    {
        sinama::kulliyatGerek();
        if (motorEnv().isEmpty()) QSKIP("KELAM_ANYTYPE_MOTORU tanımsız; motorlu bölüm atlandı");
        Okur o(false);
        QStringList kitaplar;
        for (const KitapBilgisi& k : Kulliyat(Kaynaklar::herkulKoku()).kitaplar()) {
            if (kitaplar.size() == 8) break;
            kitaplar << k.kimlik;
        }
        kitaplar.sort();
        for (int i = 0; i < kitaplar.size(); ++i) o.not_(u"n%1"_s.arg(i), kitaplar[i], u"Not %1"_s.arg(i));
        {
            Calisan c(o.motorluAyar());
            QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::hesapOlustur, Qt::QueuedConnection);
            QTRY_VERIFY_WITH_TIMEOUT(o.durum(AnytypeEsitleyici::AKTARIM_SON) >= kitaplar[1] && o.durum(AnytypeEsitleyici::AKTARIM_SON) != u"<yok>"_s, 240000);
            // İş sürerken (servis iş parçacığı motorda): süreci dışarıdan öldür.
            const qint64 pid = motorPid(o.dizin.path());
            QVERIFY(pid > 0);
            ::kill(pid_t(pid), SIGKILL);
            QTRY_VERIFY_WITH_TIMEOUT(o.durum(AnytypeEsitleyici::AKTARIM_SON) >= kitaplar[4], 240000);   // kendi kendine sürdü
            ::kill(pid_t(motorPid(o.dizin.path())), SIGKILL);
        }   // uygulama da kapandı
        QVERIFY(o.durum(AnytypeEsitleyici::AKTARIM_DURUM) != u"bitti"_s);
        AnytypeServisi::Ayar a = o.motorluAyar();
        a.otomatikBaslat = true;
        Calisan c(std::move(a));
        QTRY_COMPARE_WITH_TIMEOUT(o.durum(AnytypeEsitleyici::AKTARIM_DURUM), u"bitti"_s, 240000);
        QVERIFY(o.sakinles(c));
        QTest::qWait(3000);   // arama dizini otursun: geç görünen çift sayfa kaçmasın
        QVERIFY(motorda(c, [&](anytype::AnytypeIstemcisi& i, const QString& alan) {
            for (int k = 0; k < kitaplar.size(); ++k) {
                const MotorSayfasi s = sayfaOku(i, alan, kitaplar[k]);
                QVERIFY2(s.adet == 1, qPrintable(u"%1: %2 sayfa"_s.arg(kitaplar[k]).arg(s.adet)));
                QCOMPARE(s.metinler.count(u"Not %1"_s.arg(k)), 1);
            }
        }));
        QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::kapat, Qt::BlockingQueuedConnection);
    }

    // En dar aralık: motor sayfayı oluşturdu, yanıtı Okur'a ulaşmadan öldü (önbellekte kimlik yok, Idempotency-Key motorun
    // belleğindeydi). Yeniden başlayınca arama sayfayı bulmalı.
    void test_motorlu_olusturma_yaniti_kaybolunca_tek_sayfa()
    {
        sinama::kulliyatGerek();
        if (motorEnv().isEmpty()) QSKIP("KELAM_ANYTYPE_MOTORU tanımsız; motorlu bölüm atlandı");
        Okur o;
        o.depo->durumYaz(u"cihaz.kurulum"_s, BU_CIHAZ);
        AnytypeServisi::Ayar a = o.motorluAyar();
        a.kendiliginden = false;
        Calisan c(std::move(a));
        QSignalSpy durumlar(c.servis.get(), &AnytypeServisi::durumDegisti);
        QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::hesapOlustur, Qt::QueuedConnection);
        auto hazir = [&] { return !durumlar.isEmpty() && durumlar.last().at(0).value<AnytypeDurumu>() == AnytypeDurumu::Hazir; };
        QTRY_VERIFY_WITH_TIMEOUT(hazir(), 240000);
        for (const QString& kitap : {SOZLER, LEMALAR}) {
            o.not_(u"n-"_s + kitap, kitap, u"Not"_s);
            const QString yol = o.dizin.path();
            // Motor ölünce servis kendisi yeniden başlatır; aynı turda kitabın sayfa işi yazılır.
            c.isEkle(u"oldur"_s, kitap);
            c.servis->isleyiciEkle(u"oldur"_s, [yol](anytype::AnytypeIstemcisi& i, const AnytypeIsi& is, QString* h) {
                Depo d(QDir(yol).filePath(u"kelam.sqlite"_s));
                if (!d.ac()) return false;
                const QString id = i.nesneOlustur(d.durum(u"anytype.alan"_s).value_or(QString()),
                    QJsonObject{{u"type"_s, u"okur_kitap"_s},
                        {u"properties"_s, QJsonObject{{u"name"_s, u"Kitap"_s}, {anytype::SayfaYazici::OZELLIK_KITAP, is.anahtar}}}},
                    u"okur-kitap:"_s + is.anahtar, h);
                ::kill(pid_t(i.surec()->pid()), SIGKILL);
                return !id.isEmpty();
            });
            QTRY_COMPARE_WITH_TIMEOUT(c.kuyruk(), 0, 60000);
            c.isEkle(KITAP_SAYFASI_ISI, kitap);
            QTRY_COMPARE_WITH_TIMEOUT(c.kuyruk(), 0, 120000);
            QTest::qWait(2000);
            int adet = -1;
            QVERIFY(motorda(c, [&](anytype::AnytypeIstemcisi& i, const QString& alan) { adet = sayfaOku(i, alan, kitap).adet; }));
            QCOMPARE(adet, 1);
        }
        QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::kapat, Qt::BlockingQueuedConnection);
    }

    // Ölçüm (rapor için): 50 kitapta ilk aktarım, açılış çekmesi ve dakikalık turun maliyeti. KELAM_ANYTYPE_OLCUM=1.
    void test_motorlu_elli_kitap_olcumu()
    {
        sinama::kulliyatGerek();
        if (motorEnv().isEmpty() || qEnvironmentVariableIsEmpty("KELAM_ANYTYPE_OLCUM")) QSKIP("KELAM_ANYTYPE_OLCUM tanımsız");
        Okur o(false);
        QStringList kitaplar;
        for (const KitapBilgisi& k : Kulliyat(Kaynaklar::herkulKoku()).kitaplar())
            if (kitaplar.size() < 50) kitaplar << k.kimlik;
        QCOMPARE(kitaplar.size(), 50);
        for (int i = 0; i < kitaplar.size(); ++i) {
            o.not_(u"n%1"_s.arg(i), kitaplar[i], u"Not %1"_s.arg(i));
            for (int b : {0, 1, 2}) o.okundu(kitaplar[i], b);
        }
        Calisan c(o.motorluAyar());
        QElapsedTimer t;
        QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::hesapOlustur, Qt::QueuedConnection);
        QTRY_VERIFY_WITH_TIMEOUT(o.durum(AnytypeEsitleyici::AKTARIM_DURUM) != u"<yok>"_s, 240000);
        t.start();
        QTRY_COMPARE_WITH_TIMEOUT(o.durum(AnytypeEsitleyici::AKTARIM_DURUM), u"bitti"_s, 280000);
        qInfo() << "50 kitap ilk aktarım:" << t.elapsed() << "ms";
        QVERIFY(o.sakinles(c));
        QVERIFY(motorda(c, [&](anytype::AnytypeIstemcisi& i, const QString& alan) {
            const qint64 pid = i.surec()->pid();
            QString h;
            auto olc = [&](const char* ad, int tur, const std::function<void()>& f) {
                const qint64 cpu = motorCpuMs(pid);
                QElapsedTimer s;
                s.start();
                for (int k = 0; k < tur; ++k) f();
                qInfo() << ad << "tur başına" << double(s.elapsed()) / tur << "ms, motor işlemcisi" << double(motorCpuMs(pid) - cpu) / tur << "ms";
            };
            const QStringList oz{anytype::SayfaYazici::OZELLIK_KITAP, u"last_modified_date"_s};
            QCOMPARE(i.ara(alan, u"okur_kitap"_s, {}, &h, oz).size(), 50);
            olc("hafif sorgu (tek arama, 50 satır):", 20, [&] { i.ara(alan, u"okur_kitap"_s, {}, &h, oz); });
            qint64 bayt = 0;
            int blok = 0;
            olc("bütün sayfaları okuma (50 GET):", 3, [&] {
                bayt = blok = 0;
                for (const QJsonValue& v : i.ara(alan, u"okur_kitap"_s, {}, &h)) {
                    const auto n = i.nesneOku(alan, v.toObject().value(u"id"_s).toString(), &h);
                    if (!n) continue;
                    bayt += QJsonDocument(*n).toJson(QJsonDocument::Compact).size();
                    blok += int(anytype::nesneGovdesi(*n).value(u"blocks"_s).toArray().size());
                }
            });
            qInfo() << "toplam" << blok << "blok," << bayt / 1024 << "KiB";
        }));
        QMetaObject::invokeMethod(c.servis.get(), &AnytypeServisi::kapat, Qt::BlockingQueuedConnection);
    }
};

QTEST_MAIN(TstAnytypeEsitleyici)
#include "tst_anytype_esitleyici.moc"
