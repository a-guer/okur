// kelam-anytype-iki-istemci: iki istemcili sırayla yazım denetiminin masaüstü yanı (Android planı Görev 14, Review Focus 1).
// Sınama ikilisi değildir, CMake'e girmez (masaustu/CMakeLists.txt'e dokunulmasın diye): yalnız
// masaustu/araclar/anytype-iki-istemci.sh derler (masaüstü yapısının kitaplıklarıyla, kelam-anytype-deneme'nin derleme
// komutundan) ve koşar.
//
//   kelam-anytype-iki-istemci <adım: 1 | 3> <ortak dizin>        (KELAM_ANYTYPE_MOTORU zorunlu; yalnız LocalOnly)
//
// Ortak dizin (betik 0700 açar): motor/ (iki istemcinin sırayla açtığı aynı motor verisi), ifade (0600; hesabın kurtarma
// ifadesi — hiçbir yere yazdırılmaz), sunucu.json (Okur eşitleme sunucusunun yerine: "not" ve "yer_imi"
// {anahtar: {hlc, silindi, belge}}, "okunan" [bölüm]), paylasim.json (alan, kitap, elle eklenen blok ve komşuları),
// masaustu/kelam.sqlite (masaüstünün Depo'su ve durumu), dokum-<adım>-masaustu.txt (sayfa dökümü).
//
// Adım 1: LocalOnly hesap + "Kitaplar" alanı + Kitap türü (AnytypeServisi'nin kurduğu kısım); Okur verisi Sözler: 1.–2. Söz
// okundu, 1. Söz'de bir not (sonra Defter'de biçimli düzenlenir), 2. Söz'de bir yer imi; sayfa yazılır; sonra Anytype'ta
// elle (Okur'dan değil) 2. Söz'ün toggle'ının ardına bir satır eklenir; masaüstü bir daha eşitler (satır notun kaydına
// komşuluk olarak "kk" girer — Kotlin'in yazdığı sanılmasın diye önce masaüstü alır) ve kendi sayfasında yankı olmadığı
// denetlenir (ikinci eşitleme ne Anytype'a ne Okur'a yazar). Adım 3'te yeni nottan sonra da.
// Adım 3 (Kotlin adım 2'den sonra): sunucu.json'daki kayıtlar Depo'ya uzak kayıt olarak uygulanır; (b) not eşitleyici ve
// sayfa yazıcı hiçbir işlem üretmez, Kotlin'in notunun not.note'u Anytype'taki bloklarının düz metni; (d) elle eklenen satır
// yerinde; (e) kayıt Kotlin'in yazdığı baytlarla aynı yeniden yazılır. Sonra masaüstü yeni bir not ekler ve Defter'de
// biçimli düzenler (Kotlin adım 4 "tersi"ni denetler).
// Çıkış: 0 tuttu · 1 fark ya da hata (stderr'de "FARK" satırları) · 2 kullanım/ortam.

#include "cekirdek/Kaynaklar.h"
#include "cekirdek/anytype/AnytypeIstemcisi.h"
#include "cekirdek/anytype/EslemeKaydi.h"
#include "cekirdek/anytype/NotBloklari.h"
#include "cekirdek/anytype/NotEsitleyici.h"
#include "cekirdek/anytype/SayfaAgaci.h"
#include "cekirdek/anytype/SayfaYazici.h"
#include "cekirdek/depo/Depo.h"
#include "cekirdek/depo/Hlc.h"
#include "cekirdek/isaret/IsaretBelgeleri.h"
#include "cekirdek/kulliyat/Kulliyat.h"
#include "cekirdek/okuma/OkunanBolumler.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

#include <cstdio>
#include <memory>
#include <optional>

using namespace kelam;
using namespace kelam::anytype;
using namespace Qt::StringLiterals;

namespace {

const QString KITAP = u"herkul:risale:sozler"_s;
const QString CIHAZ = u"masaustu"_s;
const QString N1 = u"11111111-1111-4111-8111-111111111111"_s;   // masaüstünün ilk notu (adım 1)
const QString NK = u"33333333-3333-4333-8333-333333333333"_s;   // Kotlin'in yeni notu (adım 2; IkiIstemciTest.NK)
const QString NM = u"44444444-4444-4444-8444-444444444444"_s;   // masaüstünün yeni notu (adım 3; IkiIstemciTest.NM)
const QString Y1 = u"22222222-2222-4222-8222-222222222222"_s;   // yer imi
const QString ELLE_METNI = u"Anytype'ta elle eklenen satır"_s;

void yaz(const QString& s) { std::fputs((s + u'\n').toUtf8().constData(), stdout); std::fflush(stdout); }
void hataYaz(const QString& s) { std::fputs((s + u'\n').toUtf8().constData(), stderr); std::fflush(stderr); }

qint64 simdi() { return QDateTime::currentMSecsSinceEpoch(); }

std::optional<QJsonObject> jsonOku(const QString& yol)
{
    QFile f(yol);
    if (!f.open(QIODevice::ReadOnly)) return std::nullopt;
    const QJsonDocument d = QJsonDocument::fromJson(f.readAll());
    if (!d.isObject()) return std::nullopt;
    return d.object();
}

bool dosyaYaz(const QString& yol, const QByteArray& icerik, bool gizli = false)
{
    QSaveFile f(yol);
    if (!f.open(QIODevice::WriteOnly)) return false;
    if (gizli) f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    f.write(icerik);
    return f.commit();
}

class Adim {
public:
    Adim(QString dizin, int adim) : dizin_(std::move(dizin)), adim_(adim) {}

    int calistir()
    {
        const QString motor = qEnvironmentVariable("KELAM_ANYTYPE_MOTORU");
        if (motor.isEmpty()) {
            hataYaz(u"KELAM_ANYTYPE_MOTORU tanımsız"_s);
            return 2;
        }
        kulliyat_ = std::make_unique<Kulliyat>(Kaynaklar::herkulKoku());
        QDir().mkpath(yol(u"masaustu"_s));
        depo_ = std::make_unique<Depo>(yol(u"masaustu/kelam.sqlite"_s));
        if (!depo_->ac()) {
            hataYaz(u"Depo açılamadı"_s);
            return 2;
        }
        hlc_ = std::make_unique<Hlc>(CIHAZ, [] { return simdi(); });
        istemci_ = std::make_unique<AnytypeIstemcisi>();
        QString hata;
        bool tamam = istemci_->baslat({motor, yol(u"motor"_s), std::chrono::seconds(30)}, &hata);
        if (tamam) tamam = adim_ == 1 ? birinci(&hata) : ucuncu(&hata);
        istemci_->kapat();   // motor durur (grpc-server açık kalmaz)
        if (!tamam && !hata.isEmpty()) hataYaz(u"FARK/HATA (adım %1, masaüstü): %2"_s.arg(adim_).arg(hata));
        if (!farklar_.isEmpty()) {
            for (const QString& f : farklar_) hataYaz(u"FARK (adım %1, masaüstü): %2"_s.arg(adim_).arg(f));
            return 1;
        }
        return tamam ? 0 : 1;
    }

private:
    QString dizin_;
    int adim_;
    std::unique_ptr<Kulliyat> kulliyat_;
    std::unique_ptr<Depo> depo_;
    std::unique_ptr<Hlc> hlc_;
    std::unique_ptr<AnytypeIstemcisi> istemci_;
    QString alan_;
    int yazimBasi_ = 0;
    QStringList farklar_;

    QString yol(const QString& ad) const { return QDir(dizin_).filePath(ad); }
    void fark(const QString& f) { farklar_ << f; }
    // "0 işlem" ölçüsü: Anytype'a giden yazım istekleri (yazma kapısına yazacak bir şey yokken de bakılır, A2-37).
    void yazimSay() { yazimBasi_ = istemci_->yazimIstegiSayisi(); }
    int yazim() const { return istemci_->yazimIstegiSayisi() - yazimBasi_; }

    SayfaYazici::Baglam baglam()
    {
        SayfaYazici::Baglam b;
        b.veri = [this](const QString& k, QString* h) { return SayfaYazici::kitapVerisi(*depo_, *kulliyat_, k, h); };
        b.durumOku = [this](const QString& a) { return depo_->durum(a); };
        b.durumYaz = [this](const QString& a, const QString& d) { depo_->durumYaz(a, d); };
        b.yazimIzni = [] { return true; };
        return b;
    }

    // Sayfa yazıcı, devamı kalmayana dek (kuyruk işleri).
    bool sayfaYaz(QString* hata)
    {
        for (int i = 0; i < 60; ++i) {
            SayfaYazici y(baglam());
            if (!y.yaz(*istemci_, alan_, KITAP, hata)) return false;
            if (!y.devamVar()) return true;
        }
        *hata = u"sayfa yazımı 60 işte bitmedi"_s;
        return false;
    }

    QString sayfa(QString* hata)
    {
        SayfaYazici y(baglam());
        return y.sayfaBul(*istemci_, alan_, KITAP, hata);
    }

    bool notEsitle(const QString& sayfaId, const std::optional<NotEsitleyici::Duzenleme>& d, QString* hata)
    {
        SayfaYazici y(baglam());
        const SayfaYazici::YerelDefter defter = y.yerelDefter(KITAP);
        NotEsitleyici::Baglam b = NotEsitleyici::depoBaglami(*depo_, *hlc_);
        b.cihazAdi = u"Masaüstü"_s;
        b.defter = defter;
        b.yazimIzni = [] { return true; };
        NotEsitleyici::Sonuc sonuc;
        const auto hedef = SayfaYazici::hedefYap(*istemci_, alan_, sayfaId);
        return NotEsitleyici(b).esitle(*hedef, d, &sonuc, hata);
    }

    std::optional<QJsonObject> oku(const QString& sayfaId, QString* hata)
    {
        const auto o = istemci_->nesneOku(alan_, sayfaId, hata);
        if (!o) return std::nullopt;
        return nesneGovdesi(*o);
    }

    // Kotlin IkiIstemciTest.dokum ile aynı biçim: blok başına "kimlik|girinti|tür|metin" (metindeki satır sonu ⏎), sonra
    // kitap kimliği, yazar ve kaydın parçaları.
    static QString dokum(const QJsonObject& nesne)
    {
        QString s;
        for (const QJsonValue& v : nesne.value(u"blocks"_s).toArray()) {
            const QJsonObject b = v.toObject();
            s += u"%1|%2|%3|%4\n"_s.arg(b.value(u"id"_s).toString())
                     .arg(b.value(u"indent"_s).toInt())
                     .arg(b.value(u"type"_s).toString(), b.value(u"text"_s).toString().replace(u'\n', u"⏎"_s));
        }
        const QJsonObject oz = nesne.value(u"properties"_s).toObject();
        QStringList anahtarlar{SayfaYazici::OZELLIK_KITAP, SayfaYazici::OZELLIK_YAZAR};
        for (int i = 0; i < EslemeKaydi::PARCA_SAYISI; ++i) anahtarlar << EslemeKaydi::parcaAnahtari(i);
        for (const QString& a : anahtarlar) s += u"%1=%2\n"_s.arg(a, oz.value(a).toString());
        return s;
    }

    bool dok(const QJsonObject& nesne)
    {
        return dosyaYaz(yol(u"dokum-%1-masaustu.txt"_s.arg(adim_)), dokum(nesne).toUtf8());
    }

    // (e) Kayıt: sayfadaki parçaların baytları bu istemcinin yeniden yazacağıyla aynı.
    void kayitAyni(const QJsonObject& nesne)
    {
        const QJsonObject oz = nesne.value(u"properties"_s).toObject();
        const EslemeKaydi k = EslemeKaydi::parcalardan(oz);
        if (k.bozuk || k.eksikParca || k.yeniSurum) {
            fark(u"(e) kayıt çözülemedi (bozuk %1, eksik %2, yeni sürüm %3)"_s.arg(k.bozuk).arg(k.eksikParca).arg(k.yeniSurum));
            return;
        }
        const QMap<QString, QString> p = k.parcalar();
        for (auto it = p.cbegin(); it != p.cend(); ++it)
            if (oz.value(it.key()).toString() != it.value())
                fark(u"(e) kayıt parçası %1 aynı baytlarla yazılmıyor (%2 → %3 bayt)"_s.arg(it.key())
                         .arg(oz.value(it.key()).toString().toUtf8().size())
                         .arg(it.value().toUtf8().size()));
        if (!k.degisenParcalar(oz).isEmpty()) fark(u"(e) degisenParcalar boş değil"_s);
    }

    // (d) Elle eklenen satır: üst düzeyde (girinti 0) önceki ve sonraki blok eklendiği andaki gibi.
    struct Komsular {
        QString onceki, sonraki;
        bool bulundu = false;
    };
    static Komsular komsular(const QJsonObject& nesne, const QString& id)
    {
        Komsular k;
        const QJsonArray bloklar = nesne.value(u"blocks"_s).toArray();
        int i = -1;
        for (int j = 0; j < bloklar.size(); ++j)
            if (bloklar[j].toObject().value(u"id"_s).toString() == id) i = j;
        if (i < 0) return k;
        k.bulundu = true;
        for (int j = i - 1; j >= 0 && k.onceki.isEmpty(); --j)
            if (bloklar[j].toObject().value(u"indent"_s).toInt() == 0) k.onceki = bloklar[j].toObject().value(u"id"_s).toString();
        for (int j = i + 1; j < bloklar.size() && k.sonraki.isEmpty(); ++j)
            if (bloklar[j].toObject().value(u"indent"_s).toInt() == 0) k.sonraki = bloklar[j].toObject().value(u"id"_s).toString();
        return k;
    }
    void elleYerinde(const QJsonObject& nesne, const QJsonObject& elle)
    {
        const Komsular k = komsular(nesne, elle.value(u"id"_s).toString());
        if (!k.bulundu) {
            fark(u"(d) elle eklenen satır sayfada yok"_s);
            return;
        }
        if (k.onceki != elle.value(u"onceki"_s).toString() || k.sonraki != elle.value(u"sonraki"_s).toString())
            fark(u"(d) elle eklenen satırın yeri değişti"_s);
    }

    // (b) Not metni: kayıttaki her notun Okur'daki düz metni (not.note) Anytype'taki bloklarının düz metni.
    void notlarAyni(const QJsonObject& nesne)
    {
        const EslemeKaydi k = EslemeKaydi::parcalardan(nesne.value(u"properties"_s).toObject());
        for (auto it = k.notlar.cbegin(); it != k.notlar.cend(); ++it) {
            QJsonArray bloklar;
            for (const QJsonValue& v : nesne.value(u"blocks"_s).toArray())
                if (it.value().bloklar.contains(v.toObject().value(u"id"_s).toString())) bloklar << v;
            const auto kayit = depo_->kayit(isaret_ns::NOT, it.key());
            const QString okur = kayit && kayit->doc ? kayit->doc->value(u"note"_s).toString() : u"<yok>"_s;
            if (okur != NotBloklari::duzMetin(bloklar)) fark(u"(b) not %1: not.note Anytype'taki düz metinden farklı"_s.arg(it.key()));
        }
    }

    // Okur notu yaz (Not al) ya da düz metnini değiştir (Defter düzenlemesi not.note'a düz metin yazar).
    void notYaz(const QString& anahtar, const QJsonObject& belge) { depo_->yerelYaz(isaret_ns::NOT, anahtar, belge, hlc_->damga()); }
    bool defterdeDuzenle(const QString& sayfaId, const QString& anahtar, const QString& metin, QString* hata)
    {
        const auto k = depo_->kayit(isaret_ns::NOT, anahtar);
        if (!k || !k->doc) {
            *hata = u"düzenlenecek not yok"_s;
            return false;
        }
        QJsonObject d = *k->doc;
        d.insert(u"note"_s, NotBloklari::duzMetin(NotBloklari::bloklar(metin)));
        notYaz(anahtar, d);
        return notEsitle(sayfaId, NotEsitleyici::Duzenleme{anahtar, metin}, hata);
    }

    // Yankı yok: bu istemci kendi yazdığı sayfayı yeniden eşitleyince ne Anytype'a ne Okur'a yazar (öbür istemcinin
    // denetiminden önce kendi tutarlılığı).
    void yankiYok(const QString& sayfaId, QString* hata)
    {
        yazimSay();
        QHash<QString, QString> damgalar;
        for (const Kayit& k : depo_->kayitlar(isaret_ns::NOT)) damgalar.insert(k.key, k.hlc);
        if (!notEsitle(sayfaId, std::nullopt, hata) || !sayfaYaz(hata)) {
            fark(u"yankı denetimi düştü"_s);
            return;
        }
        if (yazim() != 0) fark(u"yankı: masaüstü kendi sayfasını yeniden eşitleyince yazdı (%1 yazım isteği)"_s.arg(yazim()));
        for (const Kayit& k : depo_->kayitlar(isaret_ns::NOT))
            if (damgalar.value(k.key) != k.hlc) fark(u"yankı: Okur'daki not %1 yeniden yazıldı"_s.arg(k.key));
    }

    // Okur eşitleme sunucusunun yerine: bu cihazın kayıtları sunucu.json'a (HLC'si büyük olan kalır).
    bool sunucuyaYaz()
    {
        QJsonObject sunucu = jsonOku(yol(u"sunucu.json"_s)).value_or(QJsonObject());
        for (const QString& ns : {isaret_ns::NOT, isaret_ns::YER_IMI}) {
            QJsonObject kayitlar = sunucu.value(ns).toObject();
            for (const Kayit& k : depo_->kayitlar(ns)) {
                if (kayitlar.value(k.key).toObject().value(u"hlc"_s).toString() >= k.hlc) continue;
                kayitlar.insert(k.key, QJsonObject{{u"hlc"_s, k.hlc}, {u"silindi"_s, k.silindi},
                                           {u"belge"_s, k.doc ? QJsonValue(*k.doc) : QJsonValue(QJsonValue::Null)}});
            }
            sunucu.insert(ns, kayitlar);
        }
        QJsonArray okunan;
        for (const Kayit& k : depo_->kayitlar(okunan_bolum::NS))
            if (k.doc && !k.silindi && k.doc->value(u"bookId"_s).toString() == KITAP) okunan << k.doc->value(u"bolum"_s).toInt();
        sunucu.insert(u"okunan"_s, okunan);
        return dosyaYaz(yol(u"sunucu.json"_s), QJsonDocument(sunucu).toJson(QJsonDocument::Compact));
    }

    // Sunucudaki kayıtlar bu cihaza (uzak kayıt; yereldeki daha yeniyse dokunulmaz).
    void sunucudanAl()
    {
        const QJsonObject sunucu = jsonOku(yol(u"sunucu.json"_s)).value_or(QJsonObject());
        for (const QString& ns : {isaret_ns::NOT, isaret_ns::YER_IMI}) {
            const QJsonObject kayitlar = sunucu.value(ns).toObject();
            for (auto it = kayitlar.begin(); it != kayitlar.end(); ++it) {
                const QJsonObject o = it.value().toObject();
                const auto yerel = depo_->kayit(ns, it.key());
                if (yerel && yerel->hlc >= o.value(u"hlc"_s).toString()) continue;
                Kayit k;
                k.ns = ns;
                k.key = it.key();
                k.hlc = o.value(u"hlc"_s).toString();
                k.silindi = o.value(u"silindi"_s).toBool();
                if (o.value(u"belge"_s).isObject()) k.doc = o.value(u"belge"_s).toObject();
                depo_->uzaktanUygula(k);
            }
        }
    }

    bool birinci(QString* hata)
    {
        QString ifade;
        if (!istemci_->hesapOlustur(u"Okur İki İstemci"_s, AgKipi::YalnizYerel, &ifade, hata)) return false;
        if (!dosyaYaz(yol(u"ifade"_s), ifade.toUtf8(), true)) {
            *hata = u"ifade dosyası yazılamadı"_s;
            return false;
        }
        ifade.fill(u' ');
        alan_ = istemci_->alanOlustur(u"Kitaplar"_s, hata);
        if (alan_.isEmpty()) return false;
        // AnytypeServisi'nin kurduğu özellik ve türün sayfa yazıcının kullandığı kısmı (tst_anytype_sayfa_motor).
        QJsonArray tanimlar;
        QList<std::pair<QString, QString>> ozellikler{{SayfaYazici::OZELLIK_KITAP, u"Okur kitap kimliği"_s},
            {SayfaYazici::OZELLIK_YAZAR, u"Yazar"_s}};
        for (int p = 0; p < EslemeKaydi::PARCA_SAYISI; ++p)
            ozellikler << std::pair{EslemeKaydi::parcaAnahtari(p), u"Okur eşleme kaydı %1"_s.arg(p)};
        for (const auto& [anahtar, ad] : ozellikler) {
            if (istemci_->ozellikOlustur(alan_, QJsonObject{{u"key"_s, anahtar}, {u"name"_s, ad}, {u"format"_s, u"text"_s}}, hata).isEmpty())
                return false;
            tanimlar << QJsonObject{{u"property"_s, anahtar}, {u"section"_s, u"hidden"_s}};
        }
        // Okuma özellikleri (Aşama 3) ve Durum; Durum gerçekte türe sonradan eklenir, burada yalnız tanımlı olması yeter.
        for (const auto& [anahtar, bicim] : QList<std::pair<QString, QString>>{{u"okur_ilerleme"_s, u"number"_s},
                 {u"okur_baslama"_s, u"date"_s}, {u"okur_son_okuma"_s, u"date"_s}, {u"okur_bitirme"_s, u"date"_s},
                 {u"okur_okuma_sayisi"_s, u"number"_s}, {u"okur_favori"_s, u"checkbox"_s}, {u"okur_not_sayisi"_s, u"number"_s},
                 {u"okur_vurgu_sayisi"_s, u"number"_s}, {u"okur_yer_imi_sayisi"_s, u"number"_s},
                 {u"okur_kelime_sayisi"_s, u"number"_s}}) {
            if (istemci_->ozellikOlustur(alan_, QJsonObject{{u"key"_s, anahtar}, {u"name"_s, anahtar}, {u"format"_s, bicim}}, hata).isEmpty())
                return false;
            tanimlar << QJsonObject{{u"property"_s, anahtar}};
        }
        if (istemci_->ozellikOlustur(alan_,
                        QJsonObject{{u"key"_s, u"okur_durum"_s}, {u"name"_s, u"Durum"_s}, {u"format"_s, u"select"_s},
                            {u"options"_s, QJsonArray{QJsonObject{{u"name"_s, u"Okunuyor"_s}}, QJsonObject{{u"name"_s, u"Bitti"_s}}}}},
                        hata)
                .isEmpty())
            return false;
        if (istemci_->turOlustur(alan_,
                        QJsonObject{{u"name"_s, u"Kitap"_s}, {u"plural_name"_s, u"Kitaplar"_s}, {u"api_key"_s, u"okur_kitap"_s},
                            {u"layout"_s, u"basic"_s}, {u"property_definitions"_s, tanimlar}},
                        hata)
                .isEmpty())
            return false;

        // Okur verisi: Sözler 1.–2. Söz okundu; 1. Söz'ün ortasında bir not, 2. Söz'de bir yer imi.
        const auto kitap = kulliyat_->kitap(KITAP);
        if (!kitap) {
            *hata = u"külliyatta Sözler yok"_s;
            return false;
        }
        const Bolum b0 = kulliyat_->bolum(*kitap, 0);
        const int nokta = int(b0.metin.indexOf(u". "_s, b0.metin.size() / 2));
        Isaret i;
        i.anahtar = N1;
        i.kitap = KITAP;
        i.bolum = 0;
        i.bas = nokta - 25;
        i.son = nokta - 3;
        i.secili = b0.metin.mid(i.bas, i.son - i.bas);
        i.notMetni = u"Bu cümle üzerine **notum**\nikinci satır"_s;
        i.renk = u"#FFEB3B"_s;
        i.olusturma = 1765000000000;
        notYaz(N1, i.belge());
        YerImi y;
        y.anahtar = Y1;
        y.kitap = KITAP;
        y.bolum = 1;
        y.konum = YerImi::karakterKonumu(40);
        y.olusturma = 1765000000000;
        depo_->yerelYaz(isaret_ns::YER_IMI, Y1, y.belge(), hlc_->damga());
        for (int b : {0, 1})
            depo_->yerelYaz(okunan_bolum::NS, okunan_bolum::anahtar(KITAP, b),
                QJsonObject{{u"bookId"_s, KITAP}, {u"bolum"_s, b}, {u"ilk"_s, 1.0}, {u"son"_s, 2.0}}, hlc_->damga());

        if (!sayfaYaz(hata)) return false;
        const QString s = sayfa(hata);
        if (s.isEmpty()) return false;
        if (!defterdeDuzenle(s, N1, u"Bu cümle üzerine **notum**\n- ikinci satır"_s, hata)) return false;

        // Anytype'ta elle: 2. Söz'ün toggle'ının ardına (bölümün not alanı; notu yok, nota bitişik değil).
        auto nesne = oku(s, hata);
        if (!nesne) return false;
        QString toggle;
        int toggleSayisi = 0;
        for (const QJsonValue& v : nesne->value(u"blocks"_s).toArray()) {
            const QJsonObject b = v.toObject();
            if (b.value(u"indent"_s).toInt() == 0 && b.value(u"type"_s).toString() == u"toggle"_s && ++toggleSayisi == 2)
                toggle = b.value(u"id"_s).toString();
        }
        if (toggle.isEmpty()) {
            *hata = u"2. Söz'ün toggle'ı bulunamadı"_s;
            return false;
        }
        QStringList id;
        if (!istemci_->bloklariKonumaEkle(alan_, s, QJsonObject{{u"after"_s, toggle}},
                QJsonArray{QJsonObject{{u"type"_s, u"paragraph"_s}, {u"text"_s, ELLE_METNI}}}, &id, hata))
            return false;
        // Masaüstü sayfayı bir daha eşitler (sonraki kitap_cek): kullanıcının satırı notun kaydına komşuluk olarak girebilir
        // ("kk"). Ondan sonra masaüstü kendi sayfasında bir daha yazmaz (yankı); Kotlin de yazmamalı (a).
        if (!notEsitle(s, std::nullopt, hata) || !sayfaYaz(hata)) return false;
        yankiYok(s, hata);
        nesne = oku(s, hata);
        if (!nesne || id.size() != 1) return false;
        const Komsular k = komsular(*nesne, id[0]);
        if (!k.bulundu || k.onceki != toggle) {
            *hata = u"elle eklenen satır toggle'ın ardında değil"_s;
            return false;
        }
        const QJsonObject paylasim{{u"alan"_s, alan_}, {u"kitap"_s, KITAP},
            {u"elle"_s, QJsonObject{{u"id"_s, id[0]}, {u"onceki"_s, k.onceki}, {u"sonraki"_s, k.sonraki}}}};
        if (!dosyaYaz(yol(u"paylasim.json"_s), QJsonDocument(paylasim).toJson(QJsonDocument::Compact)) || !sunucuyaYaz()) {
            *hata = u"ortak dosyalar yazılamadı"_s;
            return false;
        }
        kayitAyni(*nesne);
        yaz(u"adım 1 (masaüstü): sayfa yazıldı, %1 blok; N1 Defter'de biçimli; elle satır eklendi"_s
                .arg(nesne->value(u"blocks"_s).toArray().size()));
        return dok(*nesne);
    }

    bool ucuncu(QString* hata)
    {
        const auto ifadeDosyasi = [&]() -> QString {
            QFile f(yol(u"ifade"_s));
            return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).trimmed() : QString();
        };
        const auto paylasim = jsonOku(yol(u"paylasim.json"_s));
        if (!paylasim) {
            *hata = u"paylasim.json okunamadı"_s;
            return false;
        }
        alan_ = paylasim->value(u"alan"_s).toString();
        {
            QString ifade = ifadeDosyasi();
            const bool girdi = istemci_->hesabaGir(ifade, AgKipi::YalnizYerel, hata).has_value();
            ifade.fill(u' ');
            if (!girdi) return false;
        }
        sunucudanAl();
        if (!depo_->kayit(isaret_ns::NOT, NK))
            fark(u"(b) Kotlin'in notu sunucudan gelmedi"_s);

        const QString s = sayfa(hata);
        if (s.isEmpty()) return false;
        auto once = oku(s, hata);
        if (!once) return false;
        kayitAyni(*once);
        yazimSay();
        if (!notEsitle(s, std::nullopt, hata)) return false;
        if (yazim() != 0) fark(u"(b) not eşitleyici Kotlin'in sayfasına yazdı (%1 yazım isteği)"_s.arg(yazim()));
        if (!sayfaYaz(hata)) return false;
        if (yazim() != 0) fark(u"(b) sayfa yazıcı Kotlin'in sayfasında işlem üretti (%1 yazım isteği)"_s.arg(yazim()));
        auto sonra = oku(s, hata);
        if (!sonra) return false;
        if (sonra->value(u"etag"_s).toString() != once->value(u"etag"_s).toString()) fark(u"(b) sayfanın etag'i değişti"_s);
        if (dokum(*sonra) != dokum(*once)) fark(u"(b) sayfa değişti"_s);
        notlarAyni(*sonra);
        elleYerinde(*sonra, paylasim->value(u"elle"_s).toObject());
        dosyaYaz(yol(u"dokum-3a-masaustu.txt"_s), dokum(*sonra).toUtf8());

        // Tersi: masaüstü yeni not ekler (1. Söz'ün başında), sayfaya yazar, Defter'de biçimli düzenler.
        const auto kitap = kulliyat_->kitap(KITAP);
        if (!kitap) {
            *hata = u"külliyatta Sözler yok"_s;
            return false;
        }
        const Bolum b0 = kulliyat_->bolum(*kitap, 0);
        const int nokta = int(b0.metin.indexOf(u". "_s, 200));
        Isaret i;
        i.anahtar = NM;
        i.kitap = KITAP;
        i.bolum = 0;
        i.bas = nokta - 30;
        i.son = nokta;
        i.secili = b0.metin.mid(i.bas, i.son - i.bas);
        i.notMetni = u"Masaüstünden not"_s;
        i.renk = u"#FFEB3B"_s;
        i.olusturma = 1765000200000;
        notYaz(NM, i.belge());
        yazimSay();
        if (!sayfaYaz(hata)) return false;
        if (yazim() == 0) fark(u"yeni not sayfaya yazılmadı"_s);
        if (!defterdeDuzenle(s, NM, u"Masaüstünden *eğik* not\n1. birinci sıra"_s, hata)) return false;
        yankiYok(s, hata);
        sonra = oku(s, hata);
        if (!sonra) return false;
        elleYerinde(*sonra, paylasim->value(u"elle"_s).toObject());
        if (!sunucuyaYaz()) {
            *hata = u"sunucu.json yazılamadı"_s;
            return false;
        }
        yaz(u"adım 3 (masaüstü): Kotlin'in sayfasında 0 işlem; yeni not yazıldı, %1 blok"_s
                .arg(sonra->value(u"blocks"_s).toArray().size()));
        return dok(*sonra);
    }
};

}  // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    const QStringList a = app.arguments();
    if (a.size() != 3 || (a[1] != u"1"_s && a[1] != u"3"_s)) {
        hataYaz(u"Kullanım: kelam-anytype-iki-istemci <1|3> <ortak dizin>"_s);
        return 2;
    }
    if (!QDir(a[2]).exists()) {
        hataYaz(u"Ortak dizin yok: "_s + a[2]);
        return 2;
    }
    return Adim(a[2], a[1].toInt()).calistir();
}
