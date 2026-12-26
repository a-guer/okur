// kelam-anytype-iki-istemci-gunluk: iki istemcili sırayla yazım denetiminin okuma günlüğü bölümü (Aşama 3 Android planı Görev
// 5), masaüstü yanı. iki_istemci.cpp gibi yalnız masaustu/araclar/anytype-iki-istemci.sh derler ve koşar; Kotlin yanı
// IkiIstemciTest.iki_istemci_gunluk.
//
//   kelam-anytype-iki-istemci-gunluk <adım: 1 | 3> <ortak dizin>        (KELAM_ANYTYPE_MOTORU zorunlu; yalnız LocalOnly)
//
// Bütün dosyalar <ortak dizin>/gunluk altında: masaustu/ (AnytypeServisi'nin veri dizini: kelam.sqlite ve motor verisi
// masaustu/anytype — telefon aynı motor verisini açar), ifade (0600), paylasim.json (alan), sunucu.json (Okur eşitleme
// sunucusunun yerine: ad alanı → anahtar → belge), ters/ (telefonun açtığı ikinci hesap: anytype/, ifade).
// Dökümler: <ortak dizin>/dokum-gunluk-<adım>-masaustu.txt.
//
// Kitaplar: SOZLER (Okunuyor) ve UHUD (kısa kitap, gece yarısına yakın bitmiş). İki taraf da Europe/Istanbul dilimindedir.
// Adım 1: hesabı, alanı ve okuma şemasını masaüstünün AnytypeServisi'si açar; masaüstü Sözler'in iki gününü ve biten kitabı
// yazar. (f) bitirme 17 Ara 21:30Z = 18 Ara 00:30 (İstanbul), hiçbir okuma kaydının aralığında değil: günü dilim belirler.
// Adım 3 (telefon adım 2'den sonra): (c) telefonun okuma kaydı bu cihaza henüz gelmemişken de, geldikten sonra da 0 işlem;
// (d) kayıt s:3 ve aynı baytlar; (e) Anytype'ta elle "Bitti" yapılan Durum, yeni bir gün yazılınca yerinde (telefon adım
// 4'te bir gün daha yazar); (g) telefonun açtığı hesapta masaüstünün servisi ikinci `okur_durum` açmaz.

#include "arayuz/AnytypeServisi.h"
#include "cekirdek/Kaynaklar.h"
#include "cekirdek/anytype/AnytypeIstemcisi.h"
#include "cekirdek/anytype/EslemeKaydi.h"
#include "cekirdek/anytype/SayfaAgaci.h"
#include "cekirdek/anytype/SayfaYazici.h"
#include "cekirdek/depo/Depo.h"
#include "cekirdek/depo/Hlc.h"
#include "cekirdek/hesap/SirDeposu.h"
#include "cekirdek/kulliyat/Kulliyat.h"
#include "cekirdek/okuma/OkunanBolumler.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QThread>
#include <QTimeZone>
#include <QTimer>
#include <QUrl>

#include <cstdio>
#include <ctime>
#include <memory>
#include <optional>

using namespace kelam;
using namespace kelam::anytype;
using namespace Qt::StringLiterals;

namespace {

const QString SOZLER = u"herkul:risale:sozler"_s;
const QString UHUD = u"herkul:dua:suhedaiuhud"_s;
const QString CIHAZ = u"masaustu"_s;
const QString OKUMA_KAYDI = u"okuma_kaydi"_s;
const QString KITAP_NS = u"kitap"_s;
constexpr qint64 DK = 60'000;

void yaz(const QString& s) { std::fputs((s + u'\n').toUtf8().constData(), stdout); std::fflush(stdout); }
void hataYaz(const QString& s) { std::fputs((s + u'\n').toUtf8().constData(), stderr); std::fflush(stderr); }
qint64 utc(int gun, int saat, int dakika) { return QDateTime(QDate(2026, 12, gun), QTime(saat, dakika), QTimeZone::UTC).toMSecsSinceEpoch(); }

QJsonObject jsonOku(const QString& yol)
{
    QFile f(yol);
    return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
}

struct Hata {
    QString metin;
};

class GunlukAdimi {
public:
    GunlukAdimi(const QString& ortak, int adim) : ortak_(ortak), dizin_(QDir(ortak).filePath(u"gunluk"_s)), adim_(adim) {}

    int calistir()
    {
        motor_ = qEnvironmentVariable("KELAM_ANYTYPE_MOTORU");
        if (motor_.isEmpty()) {
            hataYaz(u"KELAM_ANYTYPE_MOTORU tanımsız"_s);
            return 2;
        }
        bool tamam = true;
        try {
            QDir().mkpath(yol(u"masaustu"_s));
            kulliyat_ = std::make_unique<Kulliyat>(Kaynaklar::herkulKoku());
            adim_ == 1 ? birinci() : ucuncu();
        } catch (const Hata& e) {
            tamam = false;
            hataYaz(u"FARK/HATA (günlük adımı %1, masaüstü): %2"_s.arg(adim_).arg(e.metin));
        } catch (const std::exception& e) {
            tamam = false;
            hataYaz(u"FARK/HATA (günlük adımı %1, masaüstü): %2"_s.arg(adim_).arg(QString::fromUtf8(e.what())));
        }
        if (istemci_) istemci_->kapat();   // motor durur (grpc-server açık kalmaz)
        for (const QString& f : std::as_const(farklar_)) hataYaz(u"FARK (günlük adımı %1, masaüstü): %2"_s.arg(adim_).arg(f));
        return tamam && farklar_.isEmpty() ? 0 : 1;
    }

private:
    QString ortak_, dizin_, motor_;
    int adim_;
    std::unique_ptr<Kulliyat> kulliyat_;
    std::unique_ptr<Depo> depo_;
    std::unique_ptr<Hlc> hlc_;
    std::unique_ptr<AnytypeIstemcisi> istemci_;
    QString alan_;
    bool durumYazilir_ = false;   // AnytypeServisi::okumaSemasiHazir
    QStringList farklar_;

    QString yol(const QString& ad) const { return QDir(dizin_).filePath(ad); }
    static void gerek(bool kosul, const QString& hata)
    {
        if (!kosul) throw Hata{hata.isEmpty() ? u"bilinmeyen hata"_s : hata};
    }
    void denetle(bool kosul, const QString& f)
    {
        if (!kosul) farklar_ << f;
    }
    static void dosyaYaz(const QString& yol, const QByteArray& icerik, bool gizli = false)
    {
        QSaveFile f(yol);
        gerek(f.open(QIODevice::WriteOnly), u"dosya yazılamadı"_s);
        if (gizli) f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        f.write(icerik);
        gerek(f.commit(), u"dosya yazılamadı"_s);
    }
    QString ifade(const QString& ad) const
    {
        QFile f(yol(ad));
        gerek(f.open(QIODevice::ReadOnly), u"ifade dosyası okunamadı"_s);
        return QString::fromUtf8(f.readAll()).trimmed();
    }

    // ---- üretimin servisi: hesap, "Kitaplar" alanı, Kitap türü, okuma şeması

    struct Servis {
        QString ifade, alan;
        bool okumaSemasi = false;
    };
    // `girilecek` boşsa hesap oluşturur. Servis kapanır (motor durur).
    Servis servis(const QString& veriDizini, const QString& girilecek)
    {
        AnytypeServisi::Ayar a;
        a.veriDizini = veriDizini;
        a.motorYolu = motor_;
        a.motorHazirSn = 60;
        a.ag = AgKipi::YalnizYerel;
        a.otomatikBaslat = false;
        a.kendiliginden = false;
        a.oturumAcik = false;
        a.cihaz = CIHAZ;
        a.herkulOnbellegi = yol(u"herkul-anlam.json"_s);
        a.sirFabrikasi = [](const QString& vd) -> std::unique_ptr<SirDeposu> {
            return std::make_unique<DosyaSirDeposu>(QDir(vd).filePath(u"sirlar.json"_s));
        };
        Servis r;
        std::optional<AnytypeDurumu> son;
        QThread is;
        auto* s = new AnytypeServisi(std::move(a));
        s->moveToThread(&is);
        is.start();
        QEventLoop dongu;
        QObject::connect(s, &AnytypeServisi::yeniIfade, &dongu, [&r](const QString& i) { r.ifade = i; });
        QObject::connect(s, &AnytypeServisi::durumDegisti, &dongu, [&](AnytypeDurumu d) {
            son = d;
            if (d == AnytypeDurumu::Hazir || d == AnytypeDurumu::Hata) dongu.quit();
        });
        QTimer::singleShot(240'000, &dongu, &QEventLoop::quit);
        QMetaObject::invokeMethod(s, &AnytypeServisi::baslat, Qt::BlockingQueuedConnection);
        QMetaObject::invokeMethod(s, [s, girilecek] { girilecek.isEmpty() ? s->hesapOlustur() : s->girisYap(girilecek); },
            Qt::QueuedConnection);
        dongu.exec();
        QMetaObject::invokeMethod(s, [&] {
            r.alan = s->alanKimligi();
            r.okumaSemasi = s->okumaSemasiHazir();
            s->kapat();
        }, Qt::BlockingQueuedConnection);
        QMetaObject::invokeMethod(s, [s] { s->deleteLater(); }, Qt::QueuedConnection);
        is.quit();
        is.wait();
        gerek(son == AnytypeDurumu::Hazir, u"AnytypeServisi hazır olmadı"_s);
        return r;
    }

    void baglan(const QString& motorDizini, const QString& girilecek)
    {
        QString h;
        istemci_ = std::make_unique<AnytypeIstemcisi>();
        gerek(istemci_->baslat({motor_, motorDizini, std::chrono::seconds(30)}, &h), h);
        gerek(istemci_->hesabaGir(girilecek, AgKipi::YalnizYerel, &h).has_value(), h);
    }
    void depoyuAc()
    {
        depo_ = std::make_unique<Depo>(yol(u"masaustu/kelam.sqlite"_s));
        gerek(depo_->ac(), u"Depo açılamadı"_s);
        hlc_ = std::make_unique<Hlc>(CIHAZ, [] { return QDateTime::currentMSecsSinceEpoch(); });
    }

    // (g) Alanda tek "Kitaplar", tek Kitap türü, tek `okur_durum` ve iki seçeneği.
    void semaTek(const QString& etiket, const QString& alan)
    {
        const auto veri = [&](const QString& y) {
            QString h;
            const auto o = istemci_->istek("GET", y, std::nullopt, &h, {{u"limit"_s, u"1000"_s}});
            gerek(o.has_value(), h);
            return o->value(u"data"_s).toArray();
        };
        const auto say = [](const QJsonArray& l, const QString& ad, const QString& deger) {
            int n = 0;
            for (const QJsonValue& v : l) n += v.toObject().value(ad).toString() == deger;
            return n;
        };
        const QString y = u"/v2/spaces/"_s + QString::fromLatin1(QUrl::toPercentEncoding(alan));
        const int durum = say(veri(y + u"/properties"_s), u"key"_s, u"okur_durum"_s);
        const int tur = say(veri(y + u"/types"_s), u"key"_s, u"okur_kitap"_s);
        QStringList secenekler;
        for (const QJsonValue& v : veri(y + u"/properties/okur_durum/options"_s)) secenekler << v.toObject().value(u"name"_s).toString();
        secenekler.sort();
        denetle(durum == 1, u"(g) %1: %2 okur_durum var"_s.arg(etiket).arg(durum));
        denetle(tur == 1, u"(g) %1: %2 Kitap türü var"_s.arg(etiket).arg(tur));
        denetle(secenekler == QStringList{u"Bitti"_s, u"Okunuyor"_s}, u"(g) %1: seçenekler %2"_s.arg(etiket, secenekler.join(u',')));
    }

    // ---- Okur verisi

    void belgeYaz(const QString& ns, const QString& anahtar, const QJsonObject& belge) { depo_->yerelYaz(ns, anahtar, belge, hlc_->damga()); }
    void okumaYaz(const QString& kitap, int gun, qint64 bas, int dakika, int basBolum, int sonBolum)
    {
        belgeYaz(OKUMA_KAYDI, u"%1:2026-12-%2:%3"_s.arg(kitap).arg(gun, 2, 10, u'0').arg(CIHAZ),
            {{u"duration"_s, dakika * DK}, {u"startTime"_s, bas}, {u"endTime"_s, bas + dakika * DK}, {u"startChapter"_s, basBolum},
                {u"endChapter"_s, sonBolum}});
    }
    void kitapYaz(const QString& kitap, double ilerleme, qint64 son)
    {
        belgeYaz(KITAP_NS, kitap, {{u"readingProgress"_s, ilerleme}, {u"locatorJson"_s, QJsonValue::Null}, {u"lastReadTime"_s, son},
            {u"isFavorite"_s, true}, {u"rafta"_s, true}});
    }
    void okunanYaz(const QString& kitap, int bolum, qint64 ilk, qint64 son)
    {
        belgeYaz(okunan_bolum::NS, okunan_bolum::anahtar(kitap, bolum),
            {{u"bookId"_s, kitap}, {u"bolum"_s, bolum}, {u"ilk"_s, ilk}, {u"son"_s, son}});
    }
    void sunucuyaYaz()
    {
        QJsonObject sunucu;
        for (const QString& ns : {OKUMA_KAYDI, KITAP_NS, okunan_bolum::NS}) {
            QJsonObject o;
            for (const Kayit& k : depo_->kayitlar(ns))
                if (k.doc && !k.silindi) o.insert(k.key, *k.doc);
            sunucu.insert(ns, o);
        }
        dosyaYaz(yol(u"sunucu.json"_s), QJsonDocument(sunucu).toJson(QJsonDocument::Compact));
    }
    void sunucudanAl(const QStringList& adAlanlari)
    {
        const QJsonObject sunucu = jsonOku(yol(u"sunucu.json"_s));
        for (const QString& ns : adAlanlari) {
            const QJsonObject o = sunucu.value(ns).toObject();
            gerek(!o.isEmpty(), u"sunucu.json'da yok: "_s + ns);
            for (auto it = o.begin(); it != o.end(); ++it) belgeYaz(ns, it.key(), it.value().toObject());
        }
    }

    // ---- sayfa

    std::optional<SayfaYazici::KitapVerisi> veri(const QString& kitap, QString* h)
    {
        auto v = SayfaYazici::kitapVerisi(*depo_, *kulliyat_, kitap, h);
        if (v) v->durumYazilir = durumYazilir_;   // servis gibi (C8)
        return v;
    }
    SayfaYazici::Baglam baglam()
    {
        SayfaYazici::Baglam b;
        b.veri = [this](const QString& k, QString* h) { return veri(k, h); };
        b.durumOku = [this](const QString& a) { return depo_->durum(a); };
        b.durumYaz = [this](const QString& a, const QString& d) { depo_->durumYaz(a, d); };
        b.yazimIzni = [] { return true; };
        return b;
    }
    void sayfaYaz(const QString& kitap)
    {
        QString h;
        for (int i = 0; i < 60; ++i) {
            SayfaYazici y(baglam());
            gerek(y.yaz(*istemci_, alan_, kitap, &h), kitap + u": "_s + h);
            if (!y.devamVar()) return;
        }
        gerek(false, u"sayfa yazımı 60 işte bitmedi"_s);
    }
    QString sayfa(const QString& kitap)
    {
        QString h;
        const QString s = SayfaYazici(baglam()).sayfaBul(*istemci_, alan_, kitap, &h);
        gerek(!s.isEmpty(), u"sayfa bulunamadı: "_s + kitap + u' ' + h);
        return s;
    }
    QJsonObject oku(const QString& kitap)
    {
        QString h;
        const auto o = istemci_->nesneOku(alan_, sayfa(kitap), &h);
        gerek(o.has_value(), h);
        return nesneGovdesi(*o);
    }
    static EslemeKaydi kayit(const QJsonObject& nesne) { return EslemeKaydi::parcalardan(nesne.value(u"properties"_s).toObject()); }

    // Sayfadaki 📖 satırları (ay bloklarının metni, kayıttaki kimliklerle).
    static QStringList satirlar(const QJsonObject& nesne)
    {
        QStringList l;
        const EslemeKaydi k = kayit(nesne);
        for (const auto& a : k.gunluk.aylar)
            for (const QJsonValue& v : nesne.value(u"blocks"_s).toArray())
                if (v.toObject().value(u"id"_s).toString() == a.blok) l << v.toObject().value(u"text"_s).toString().split(u'\n');
        return l;
    }
    void satirlarTutar(const QString& etiket, const QString& kitap, const QStringList& beklenen)
    {
        const QStringList l = satirlar(oku(kitap));
        denetle(l == beklenen, u"%1: günlük satırları\n  bulunan: %2\n  beklenen: %3"_s.arg(etiket, l.join(u" | "_s), beklenen.join(u" | "_s)));
    }
    // (d) Kayıt s:3; sayfadaki baytlar bu istemcinin yeniden yazacağıyla aynı.
    void kayitAyni(const QString& kitap)
    {
        const QJsonObject oz = oku(kitap).value(u"properties"_s).toObject();
        const EslemeKaydi k = EslemeKaydi::parcalardan(oz);
        denetle(!k.bozuk && !k.eksikParca && !k.yeniSurum && !k.gunlukEksik(), u"(d) %1: kayıt çözülemedi"_s.arg(kitap));
        denetle(k.gerekliSurum() == 3, u"(d) %1: kayıt sürümü %2"_s.arg(kitap).arg(k.gerekliSurum()));
        const QMap<QString, QString> p = k.parcalar();
        for (auto it = p.cbegin(); it != p.cend(); ++it)
            denetle(oz.value(it.key()).toString() == it.value(), u"(d) %1: kayıt parçası %2 aynı baytlarla yazılmıyor"_s.arg(kitap, it.key()));
    }
    // Bu istemci sayfayı yeniden yazınca hiçbir istek gitmez, sayfa değişmez.
    void sifirIslem(const QString& etiket, const QString& kitap)
    {
        const QJsonObject once = oku(kitap);
        const int basi = istemci_->yazimIstegiSayisi();
        sayfaYaz(kitap);
        const int n = istemci_->yazimIstegiSayisi() - basi;
        const QJsonObject sonra = oku(kitap);
        denetle(n == 0, u"%1: %2 sayfasında işlem üretti (%3 yazım isteği)"_s.arg(etiket, kitap).arg(n));
        denetle(once.value(u"etag"_s) == sonra.value(u"etag"_s) && dokum(kitap, once) == dokum(kitap, sonra),
            u"%1: %2 sayfası değişti"_s.arg(etiket, kitap));
        kayitAyni(kitap);
    }

    // Kotlin IkiIstemciTest.GunlukAdimi.dokum ile aynı biçim: bloklar, okunan özellikler, kaydın parçaları ve bu istemcinin
    // yazmak istediği özellik değerleri (Durum elle değişmiş olsa da hesaplanan).
    QString dokum(const QString& kitap, const QJsonObject& nesne)
    {
        QString s = u"# %1\n"_s.arg(kitap);
        for (const QJsonValue& v : nesne.value(u"blocks"_s).toArray()) {
            const QJsonObject b = v.toObject();
            s += u"%1|%2|%3|%4\n"_s.arg(b.value(u"id"_s).toString())
                     .arg(b.value(u"indent"_s).toInt())
                     .arg(b.value(u"type"_s).toString(), b.value(u"text"_s).toString().replace(u'\n', u"⏎"_s));
        }
        const QJsonObject oz = nesne.value(u"properties"_s).toObject();
        for (auto it = oz.begin(); it != oz.end(); ++it)
            if (it.key().startsWith(u"okur_"_s))
                s += it.key() + u'=' + QString::fromUtf8(QJsonDocument(QJsonArray{it.value()}).toJson(QJsonDocument::Compact)) + u'\n';
        QString h;
        const auto v = veri(kitap, &h);
        gerek(v.has_value(), h);
        const KitapOkumasi o = SayfaYazici::kitapOkumasi(*v, kayit(nesne), QTimeZone::systemTimeZone());
        s += u"hesap="_s + QString::fromUtf8(QJsonDocument(o.ozellikler).toJson(QJsonDocument::Compact)) + u'\n';
        return s;
    }
    void dok(const QString& ad)
    {
        QString s;
        for (const QString& kitap : {SOZLER, UHUD}) s += dokum(kitap, oku(kitap));
        dosyaYaz(QDir(ortak_).filePath(u"dokum-gunluk-%1-masaustu.txt"_s.arg(ad)), s.toUtf8());
    }

    void birinci()
    {
        Servis s = servis(yol(u"masaustu"_s), {});
        gerek(!s.ifade.isEmpty() && !s.alan.isEmpty(), u"hesap açılmadı"_s);
        denetle(s.okumaSemasi, u"(g) masaüstünün okuma şeması hazır değil"_s);
        dosyaYaz(yol(u"ifade"_s), s.ifade.toUtf8(), true);
        s.ifade.fill(u' ');
        durumYazilir_ = s.okumaSemasi;
        alan_ = s.alan;
        dosyaYaz(yol(u"paylasim.json"_s), QJsonDocument(QJsonObject{{u"alan"_s, alan_}}).toJson(QJsonDocument::Compact));
        depoyuAc();
        baglan(yol(u"masaustu/anytype"_s), ifade(u"ifade"_s));
        semaTek(u"masaüstü açtı"_s, alan_);

        okumaYaz(SOZLER, 14, utc(14, 6, 30), 25, 0, 0);
        okumaYaz(SOZLER, 16, utc(16, 18, 30), 40, 0, 1);
        okunanYaz(SOZLER, 0, utc(14, 6, 30), utc(16, 18, 40));
        okunanYaz(SOZLER, 1, utc(16, 18, 40), utc(16, 19, 10));
        kitapYaz(SOZLER, 0.05, utc(16, 19, 10));

        const auto uhud = kulliyat_->kitap(UHUD);
        gerek(uhud.has_value(), u"külliyatta yok: "_s + UHUD);
        const int n = int(kulliyat_->bolumler(*uhud).size());
        okumaYaz(UHUD, 17, utc(17, 20, 0), 50, 0, 0);   // İstanbul'da 23:00–23:50
        for (int b = 0; b < n; ++b) okunanYaz(UHUD, b, utc(17, 20, 0), b == n - 1 ? utc(17, 21, 30) : utc(17, 20, 40));
        kitapYaz(UHUD, 1.0, utc(17, 21, 30));

        for (const QString& kitap : {SOZLER, UHUD}) {
            sayfaYaz(kitap);
            sifirIslem(u"yankı"_s, kitap);
        }
        satirlarTutar(u"masaüstünün iki günü"_s, SOZLER,
            {u"14 Ara 2026 · 25 dk · 1. Söz"_s, u"16 Ara 2026 · 40 dk · 1. Söz → 2. Söz"_s});
        const QStringList l = satirlar(oku(UHUD));
        denetle(l.size() == 2 && l[0].startsWith(u"17 Ara 2026 · 50 dk · "_s) && l[1] == u"18 Ara 2026 · Kitabı bitirdin"_s,
            u"(f) gece yarısından sonraki bitirme: "_s + l.join(u" | "_s));
        sunucuyaYaz();
        dok(u"1"_s);
        yaz(u"günlük adımı 1 (masaüstü): iki günlük Sözler ve biten kitap yazıldı"_s);
    }

    void ucuncu()
    {
        // (g) Telefonun açtığı hesap: masaüstünün servisi girer, ikinci okur_durum açmaz.
        QDir().mkpath(yol(u"ters"_s));
        const Servis t = servis(yol(u"ters"_s), ifade(u"ters-ifade"_s));
        denetle(t.okumaSemasi, u"(g) telefonun hesabında masaüstünün okuma şeması hazır değil"_s);
        denetle(t.alan == jsonOku(yol(u"paylasim.json"_s)).value(u"tersAlan"_s).toString(), u"(g) masaüstü telefonun alanını bulmadı"_s);
        baglan(yol(u"ters/anytype"_s), ifade(u"ters-ifade"_s));
        semaTek(u"telefon açtı, masaüstü girdi"_s, t.alan);
        istemci_->kapat();

        const Servis s = servis(yol(u"masaustu"_s), ifade(u"ifade"_s));
        denetle(s.okumaSemasi, u"(g) masaüstünün okuma şeması ikinci açılışta hazır değil"_s);
        durumYazilir_ = s.okumaSemasi;
        alan_ = s.alan;
        depoyuAc();
        baglan(yol(u"masaustu/anytype"_s), ifade(u"ifade"_s));
        semaTek(u"telefondan sonra"_s, alan_);

        // (c) Telefonun okuma kayıtları henüz gelmemiş (kitap durumu gelmiş), sonra gelmiş.
        sunucudanAl({KITAP_NS, okunan_bolum::NS});
        for (const QString& kitap : {SOZLER, UHUD}) sifirIslem(u"(c) telefonun okuma kaydı gelmeden"_s, kitap);
        dok(u"3a"_s);
        sunucudanAl({OKUMA_KAYDI});
        for (const QString& kitap : {SOZLER, UHUD}) sifirIslem(u"(c) telefondan sonra"_s, kitap);

        // (e) Kullanıcı Anytype'ta Durum'u değiştirir; masaüstü yeni bir gün yazar.
        QString h;
        gerek(istemci_->yamala(alan_, sayfa(SOZLER),
                  QJsonArray{QJsonObject{{u"op"_s, u"set_properties"_s}, {u"set"_s, QJsonObject{{u"okur_durum"_s, u"Bitti"_s}}}}}, &h)
                  .has_value(),
            h);
        okumaYaz(SOZLER, 21, utc(21, 7, 0), 30, 1, 1);
        kitapYaz(SOZLER, 0.09, utc(21, 7, 30));
        sayfaYaz(SOZLER);
        const QJsonObject oz = oku(SOZLER).value(u"properties"_s).toObject();
        denetle(oz.value(u"okur_durum"_s) == QJsonValue(QJsonArray{u"Bitti"_s}), u"(e) elle verilen Durum ezildi"_s);
        denetle(oz.value(u"okur_ilerleme"_s).toInt() == 9, u"(e) öbür özellik yazılmadı"_s);
        satirlarTutar(u"masaüstünün yeni günü"_s, SOZLER,
            {u"14 Ara 2026 · 25 dk · 1. Söz"_s, u"16 Ara 2026 · 50 dk · 1. Söz → 2. Söz"_s, u"20 Ara 2026 · 15 dk · 2. Söz → 3. Söz"_s,
                u"21 Ara 2026 · 30 dk · 2. Söz"_s});
        sifirIslem(u"yankı"_s, SOZLER);
        sunucuyaYaz();
        dok(u"3"_s);
        yaz(u"günlük adımı 3 (masaüstü): telefonun günlerinden sonra 0 işlem; elle verilen Durum yerinde"_s);
    }
};

}  // namespace

int main(int argc, char** argv)
{
    qputenv("TZ", "Europe/Istanbul");   // (f): iki istemci aynı dilimde (Kotlin yanı da)
    tzset();
    QCoreApplication app(argc, argv);
    const QStringList a = app.arguments();
    if (a.size() != 3 || (a[1] != u"1"_s && a[1] != u"3"_s)) {
        hataYaz(u"Kullanım: kelam-anytype-iki-istemci-gunluk <1|3> <ortak dizin>"_s);
        return 2;
    }
    if (!QDir(a[2]).exists()) {
        hataYaz(u"Ortak dizin yok: "_s + a[2]);
        return 2;
    }
    return GunlukAdimi(a[2], a[1].toInt()).calistir();
}
