// kelam-anytype-iki-istemci-kelime: iki istemcili denetimin kelime adımlarının masaüstü yanı (Android Aşama 2 planı Görev 12).
// iki_istemci.cpp gibi CMake'e girmez; yalnız masaustu/araclar/anytype-iki-istemci.sh derler ve koşar.
//
//   kelam-anytype-iki-istemci-kelime <adım: 1 | 3> <ortak dizin>        (KELAM_ANYTYPE_MOTORU zorunlu; yalnız LocalOnly)
//
// Kendi hesabı ve verisi: <ortak dizin>/kelime/ — motor/, ifade (0600; hiçbir yere yazdırılmaz), sunucu.json (Okur eşitleme
// sunucusunun yerine: sözlüğün beş ad alanı {anahtar: {hlc, silindi, belge}}), paylasim.json (alan, Lügat, seçilen kelimeler,
// kimlikler), masaustu/kelam.sqlite, nesne-<ad>-<adım>.json (adımın sonundaki sayfa). Dökümler <ortak dizin>/dokum-kelime-*.
//
// Kelimeler (Sözler 1.–2. Söz'de en sık geçen anlamlı yazılışlardan; Herkul anlamları gerçek dizinden, bütün Sözler):
//   k1 iki sözcük (TDV + Kubbealtı, Kubbealtı önbelleği yalnız masaüstünde), favori, üç bakış → (b)
//   k2 iki not → (c); telefonda ikinci yazılışıyla da bakılır → (e)
//   k3 iki cihazda ayrı ayrı açılır, masaüstü birleştirir → (d)      k4 aynısı, telefon birleştirir → (d)
//   k5 biçim karakterli ad ve tanım, okunamayan kitapta bakış
// Adım 1: hesap, şema, Lügat, k1 k2 k4 k5 sayfaları (k3 "çevrimdışı": sözlükte var, sayfası yok), kitap sayfası.
// Adım 3 (Kotlin adım 2'den sonra): (b) k1'in sayfasında yalnız `yer:` blokları ve özellikler değişmiş; (c) telefonun aldığı not
// değişikliği burada da aynı metin, Anytype'ta duran yeni değişiklik buraya iner; bütün sayfalarda 0 işlem ve kayıtlar aynı
// baytlar (f); k4 birleşmiş (d); kitap sayfasında 0 işlem (e). Sonra k3'ün ikinci sayfasını açar ve birleştirir (d), yeni bakış
// ve Anytype'ta not değişikliği (tersini Kotlin adım 4 denetler).
// Çıkış: 0 tuttu · 1 fark ya da hata (stderr'de "FARK" satırları) · 2 kullanım/ortam.

#include "cekirdek/Kaynaklar.h"
#include "cekirdek/anytype/AnytypeIstemcisi.h"
#include "cekirdek/anytype/CiftBirlestirici.h"
#include "cekirdek/anytype/EslemeKaydi.h"
#include "cekirdek/anytype/HerkulAnlamlari.h"
#include "cekirdek/anytype/KelimeDizini.h"
#include "cekirdek/anytype/KelimeDurumlari.h"
#include "cekirdek/anytype/KelimeEslemesi.h"
#include "cekirdek/anytype/KelimeSayfasiPlani.h"
#include "cekirdek/anytype/KelimeYazici.h"
#include "cekirdek/anytype/LugatKoleksiyonu.h"
#include "cekirdek/anytype/SayfaAgaci.h"
#include "cekirdek/anytype/SayfaYazici.h"
#include "cekirdek/arama/Katlama.h"
#include "cekirdek/depo/Depo.h"
#include "cekirdek/depo/Hlc.h"
#include "cekirdek/konum/Konum.h"
#include "cekirdek/kulliyat/Kulliyat.h"
#include "cekirdek/okuma/OkunanBolumler.h"
#include "cekirdek/sozluk/SozlukBelgeleri.h"
#include "cekirdek/sozluk/SozlukOzeti.h"
#include "cekirdek/sozluk/SozlukYazici.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QThread>
#include <QTimeZone>

#include <algorithm>
#include <cstdio>
#include <memory>
#include <optional>

using namespace kelam;
using namespace kelam::anytype;
using namespace Qt::StringLiterals;

namespace {

const QString KITAP = u"herkul:risale:sozler"_s;
const QString BASKA_KITAP = u"herkul:risale:lemalar"_s;
const QString CIHAZ = u"masaustu"_s;
const QString KUBBEALTI = u"700001"_s;
const QString OZEL = u"[özel] *ad* & <b>"_s;
// Notlar (IkiIstemciTest ile aynı kimlikler).
const QString N1 = u"a1111111-1111-4111-8111-111111111111"_s;   // k2, iki satır: Anytype'ta değişir, ilk alan telefon
const QString N2 = u"a2222222-2222-4222-8222-222222222222"_s;   // k2: Anytype'ta değişir, ilk alan masaüstü
const QString N4 = u"a4444444-4444-4444-8444-444444444444"_s;   // k4: adım 3'ün sonunda Anytype'ta değişir
const QString SERBEST_M = u"Masaüstünün çevrimdışı sayfasında yazılan satır"_s;
const QStringList SOZLUK{sozluk_ns::SOZCUK, sozluk_ns::BAKIS, sozluk_ns::NOT, sozluk_ns::ACILIS, sozluk_ns::GIZLI};

void yaz(const QString& s) { std::fputs((s + u'\n').toUtf8().constData(), stdout); std::fflush(stdout); }
void hataYaz(const QString& s) { std::fputs((s + u'\n').toUtf8().constData(), stderr); std::fflush(stderr); }
qint64 simdi() { return QDateTime::currentMSecsSinceEpoch(); }
qint64 gun(int ay, int g, int saat) { return QDateTime(QDate(2026, ay, g), QTime(saat, 0)).toMSecsSinceEpoch(); }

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

// Özelliğin döküm metni (Kotlin IkiIstemciTest.ozellikMetni ile aynı).
QString ozellikMetni(const QJsonValue& v)
{
    if (v.isString()) return v.toString();
    if (v.isBool()) return v.toBool() ? u"true"_s : u"false"_s;
    if (v.isDouble()) return QString::number(qint64(v.toDouble()));
    return {};
}

struct Hata {
    QString metin;
};

class KelimeAdimi {
public:
    KelimeAdimi(const QString& ortak, int adim) : ortak_(ortak), dizin_(QDir(ortak).filePath(u"kelime"_s)), adim_(adim) {}

    int calistir()
    {
        const QString motor = qEnvironmentVariable("KELAM_ANYTYPE_MOTORU");
        if (motor.isEmpty()) {
            hataYaz(u"KELAM_ANYTYPE_MOTORU tanımsız"_s);
            return 2;
        }
        QDir().mkpath(yol(u"masaustu"_s));
        kulliyat_ = std::make_unique<Kulliyat>(Kaynaklar::herkulKoku());
        depo_ = std::make_unique<Depo>(yol(u"masaustu/kelam.sqlite"_s));
        if (!depo_->ac()) {
            hataYaz(u"Depo açılamadı"_s);
            return 2;
        }
        hlc_ = std::make_unique<Hlc>(CIHAZ, [] { return simdi(); }, depo_->durum(u"hlc.son"_s).value_or(QString()));
        istemci_ = std::make_unique<AnytypeIstemcisi>();
        bool tamam = true;
        try {
            QString h;
            gerek(istemci_->baslat({motor, yol(u"motor"_s), std::chrono::seconds(30)}, &h), h);
            herkuluKur();
            adim_ == 1 ? birinci() : ucuncu();
            depo_->durumYaz(u"hlc.son"_s, hlc_->son());
        } catch (const Hata& e) {
            tamam = false;
            hataYaz(u"FARK/HATA (kelime adımı %1, masaüstü): %2"_s.arg(adim_).arg(e.metin));
        } catch (const std::exception& e) {
            tamam = false;
            hataYaz(u"FARK/HATA (kelime adımı %1, masaüstü): %2"_s.arg(adim_).arg(QString::fromUtf8(e.what())));
        }
        istemci_->kapat();   // motor durur (grpc-server açık kalmaz)
        for (const QString& f : std::as_const(farklar_)) hataYaz(u"FARK (kelime adımı %1, masaüstü): %2"_s.arg(adim_).arg(f));
        return tamam && farklar_.isEmpty() ? 0 : 1;
    }

private:
    QString ortak_, dizin_;
    int adim_;
    std::unique_ptr<Kulliyat> kulliyat_;
    std::unique_ptr<Depo> depo_;
    std::unique_ptr<Hlc> hlc_;
    std::unique_ptr<AnytypeIstemcisi> istemci_;
    HerkulAnlamlari herkul_;
    QString alan_, lugat_;
    QJsonObject paylasim_;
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
    QString kelime(const QString& ad) const { return paylasim_.value(ad).toString(); }
    static std::function<bool()> izin()
    {
        return [] { return true; };
    }
    std::function<void(const QString&, const QString&)> durumYaz()
    {
        return [this](const QString& a, const QString& d) { d.isEmpty() ? depo_->durumSil(a) : depo_->durumYaz(a, d); };
    }

    void herkuluKur()
    {
        QList<KitapBolumu> yalniz;
        const auto kitap = kulliyat_->kitap(KITAP);
        gerek(kitap.has_value(), u"külliyatta Sözler yok"_s);
        const int n = int(kulliyat_->bolumler(*kitap).size());
        for (int b = 0; b < n; ++b) yalniz << KitapBolumu{KITAP, b};
        const auto h = HerkulAnlamlari::kur(*kulliyat_, &yalniz);
        gerek(h.has_value(), u"Herkul anlam dizini kurulamadı"_s);
        herkul_ = *h;
    }

    // ---- servisin kelime işleri (AnytypeKelimeIsleri.cpp): plan, bağlam, yazım, çekme

    struct Kelime {
        KelimeGirdisi girdi;
        KelimeSayfasiPlani plan;
    };
    Kelime kelimeVer(const QString& anahtar)
    {
        const SozlukOzeti ozet = SozlukOzeti::kur(*depo_);
        const auto g = KelimeDizini::tekGirdi(ozet, anahtar, [this](const QString& n) {
            const auto r = depo_->kayit(sozluk_ns::NOT, n);
            return r ? r->hlc : QString();
        });
        gerek(g.has_value(), u"sözlükte yok: "_s + anahtar);
        QHash<QString, KubbealtiKaydi> kubbealti;
        for (const Sozcuk& s : g->sozcukler)
            if (const auto d = depo_->durum(u"anytype.kubbealti."_s + s.kubbealtiId); d && !s.kubbealtiId.isEmpty())
                if (const auto k = kubbealtiJsondan(QJsonDocument::fromJson(d->toUtf8()).object())) kubbealti.insert(s.kubbealtiId, *k);
        QSet<QString> okunamayan;
        KelimeSayfasiPlani p = kelimePlani(*g, herkul_, kubbealti, [&](const Bakis& b) { return yerMetni(b, &okunamayan); });
        for (const QString& b : std::as_const(okunamayan)) {
            const QString k = u"yer:"_s + b;
            p.okurBloklari.removeIf([&k](const PlanBlogu& x) { return x.k == k; });
            p.korunacakOnekler.insert(k);
        }
        return {*g, p};
    }
    QString yerMetni(const Bakis& b, QSet<QString>* okunamayan)
    {
        const auto kitap = kulliyat_->kitap(b.kitapId);
        if (!kitap) {
            okunamayan->insert(b.anahtar);
            return yerEtiketi(b.kitapId, {}, {}, b.cevreMetin, b.tarih, QTimeZone::systemTimeZone());
        }
        const Bolum bolum = kulliyat_->bolum(*kitap, b.bolum);
        std::optional<int> sayfa;
        if (!bolum.sayfalar.isEmpty()) {
            const int ofset = b.locatorJson ? konum::coz(bolum.metin, *b.locatorJson).value_or(b.konum) : b.konum;
            sayfa = bolum.sayfalar.at(std::clamp(konum::sayfaSirasi(bolum, ofset), 0, int(bolum.sayfalar.size()) - 1)).no;
        }
        return yerEtiketi(kitap->baslik, bolum.baslik, sayfa, b.cevreMetin, b.tarih, QTimeZone::systemTimeZone());
    }

    KelimeNotBaglami notBaglami(const QString& anahtar)
    {
        KelimeNotBaglami b;
        b.oku = [this](const QString& n) -> std::optional<KelimeNotuHali> {
            const auto k = depo_->kayit(sozluk_ns::NOT, n);
            if (!k) return std::nullopt;
            KelimeNotuHali h;
            h.hlc = k->hlc;
            h.silindi = k->silindi || !k->doc;
            if (k->doc) h.metin = k->doc->value(u"metin"_s).toString();
            return h;
        };
        const auto y = std::make_shared<SozlukYazici>(*depo_, *hlc_, [] { return simdi(); });
        b.yaz = [y](const QString& n, const QString& h, const QString& m) { return y->notMetniYaz(n, h, m); };
        b.sil = [y](const QString& n, const QString& h) { return y->notSilKosullu(n, h); };
        b.durumOku = [this](const QString& a) { return depo_->durum(a); };
        b.durumYaz = durumYaz();
        b.yazimIzni = izin();
        b.saat = [] { return simdi(); };
        b.cihaz = CIHAZ;
        b.cihazAdi = u"Masaüstü"_s;
        const QString onek = KelimeYazici::durumAnahtari(anahtar) + u'.';
        b.defter.oku = [this, onek](const QString& a) { return depo_->durum(onek + a).value_or(QString()); };
        b.defter.yaz = [yazici = durumYaz(), onek](const QString& a, const QString& d) { yazici(onek + a, d); };
        return b;
    }
    KelimeYazici::Baglam baglam(const QString& anahtar)
    {
        KelimeYazici::Baglam b;
        b.durumOku = [this](const QString& a) { return depo_->durum(a); };
        b.durumYaz = durumYaz();
        b.yazimIzni = izin();
        b.saat = [] { return simdi(); };
        b.lugat = lugat_;
        b.notlar = notBaglami(anahtar);
        return b;
    }
    KelimeYazici::Sonuc kelimeYaz(const QString& anahtar)
    {
        const Kelime k = kelimeVer(anahtar);
        KelimeYazici::Sonuc s;
        QString h;
        gerek(KelimeYazici(baglam(anahtar)).yaz(*istemci_, alan_, k.girdi, k.plan, &s, &h), anahtar + u": "_s + h);
        // Uzlaştırıcının görüntüsü: kelime artık "biliniyor" (A2-41).
        depo_->durumYaz(kelime_durum::GORUNTU_ONEKI + anahtar, KelimeDizini::girdiOzeti(kelimeVer(anahtar).girdi, "iz"));
        return s;
    }
    KelimeNotSonucu kelimeCek(const QString& anahtar)
    {
        QStringList sira;
        for (const KelimeNotu& n : kelimeVer(anahtar).girdi.notlar) sira << n.not_.anahtar;
        const auto hedef = SayfaYazici::hedefYap(*istemci_, alan_, sayfaKimligi(anahtar));
        KelimeNotSonucu s;
        QString h;
        gerek(KelimeYazici::notlariEsitle(*hedef, sira, notBaglami(anahtar), &s, &h), anahtar + u" notları: "_s + h);
        return s;
    }
    QString sayfaKimligi(const QString& anahtar) const { return depo_->durum(KelimeYazici::durumAnahtari(anahtar)).value_or(QString()); }

    void lugatiHazirla()
    {
        QStringList fazlalar;
        QString h;
        lugat_ = LugatKoleksiyonu::hazirla(*istemci_, alan_, *depo_, &fazlalar, &h, izin());
        gerek(!lugat_.isEmpty(), u"Lügat: "_s + h);
        denetle(fazlalar.isEmpty(), u"birden çok Lügat koleksiyonu"_s);
    }

    // ---- kitap sayfası

    SayfaYazici::Baglam kitapBaglami()
    {
        SayfaYazici::Baglam b;
        b.veri = [this](const QString& k, QString* h) {
            auto v = SayfaYazici::kitapVerisi(*depo_, *kulliyat_, k, h);
            if (v) SayfaYazici::kelimeVerisiniDoldur(*depo_, k, &*v, h);
            return v;
        };
        b.durumOku = [this](const QString& a) { return depo_->durum(a); };
        b.durumYaz = [this](const QString& a, const QString& d) { depo_->durumYaz(a, d); };
        b.yazimIzni = izin();
        return b;
    }
    void kitapYaz()
    {
        QString h;
        for (int i = 0; i < 60; ++i) {
            SayfaYazici y(kitapBaglami());
            gerek(y.yaz(*istemci_, alan_, KITAP, &h), u"kitap sayfası: "_s + h);
            if (!y.devamVar()) return;
        }
        throw Hata{u"kitap sayfası 60 işte bitmedi"_s};
    }
    QString kitapSayfasi()
    {
        QString h;
        SayfaYazici y(kitapBaglami());
        const QString s = y.sayfaBul(*istemci_, alan_, KITAP, &h);
        gerek(!s.isEmpty(), u"kitap sayfası bulunamadı: "_s + h);
        return s;
    }

    // ---- okuma ve denetim

    QJsonObject okuTam(const QString& id)
    {
        QString h;
        const auto o = istemci_->nesneOku(alan_, id, &h);
        gerek(o.has_value(), u"nesne okunamadı: "_s + h);
        return *o;
    }
    QJsonObject oku(const QString& id) { return nesneGovdesi(okuTam(id)); }
    QString etag(const QString& id)
    {
        const QJsonObject o = okuTam(id);
        const QString e = o.value(u"etag"_s).toString();
        return e.isEmpty() ? nesneGovdesi(o).value(u"etag"_s).toString() : e;
    }
    QStringList ara(const QString& anahtar)
    {
        QString h;
        QStringList l;
        for (const QJsonValue& v : istemci_->ara(alan_, u"okur_kelime"_s, KelimeYazici::suzgec(anahtar), &h))
            l << v.toObject().value(u"id"_s).toString();
        return l;
    }
    bool aramaBekle(const QString& anahtar, int n)   // arama dizini gecikmeli güncellenir
    {
        const qint64 son = simdi() + 15000;
        while (ara(anahtar).size() != n && simdi() < son) QThread::msleep(250);
        return ara(anahtar).size() == n;
    }

    // (f) Kelime eşlemesi: sayfadaki baytlar bu istemcinin yeniden yazacağıyla aynı.
    void kayitAyni(const QString& ad, const QString& id)
    {
        const QString ham = oku(id).value(u"properties"_s).toObject().value(KelimeEslemesi::OZELLIK).toString();
        const KelimeEslemesi k = KelimeEslemesi::coz(ham);
        denetle(!ham.isEmpty() && !k.bozuk && !k.yeniSurum, u"(f) %1: kelime kaydı çözülemedi"_s.arg(ad));
        denetle(k.yaz() == ham, u"(f) %1: kelime kaydı aynı baytlarla yazılmıyor:\n  %2\n  %3"_s.arg(ad, ham, k.yaz()));
    }
    void kitapKaydiAyni(const QString& id)
    {
        const QJsonObject oz = oku(id).value(u"properties"_s).toObject();
        const EslemeKaydi k = EslemeKaydi::parcalardan(oz);
        denetle(!k.bozuk && !k.eksikParca && !k.yeniSurum, u"(e) kitap kaydı çözülemedi"_s);
        const QMap<QString, QString> p = k.parcalar();
        for (auto it = p.cbegin(); it != p.cend(); ++it)
            denetle(oz.value(it.key()).toString() == it.value(), u"(e) kitap kaydı parçası %1 aynı baytlarla yazılmıyor"_s.arg(it.key()));
    }

    // Bu istemci kelimeleri (yazım ve not çekme) ve kitap sayfasını yeniden yazınca ne Anytype'a ne Okur'a yazar.
    void sifirIslem(const QString& etiket, const QStringList& adlar, bool kitap = true)
    {
        QMap<QString, QString> once;
        QMap<QString, QString> damga;
        for (const Kayit& k : depo_->kayitlar(sozluk_ns::NOT)) damga.insert(k.key, k.hlc);
        once.insert(u"Lügat"_s, etag(lugat_));
        const QString ks = kitap ? kitapSayfasi() : QString();
        if (kitap) once.insert(u"kitap"_s, etag(ks));
        QMap<QString, QString> kimlik;
        for (const QString& ad : adlar) {
            const QStringList l = ara(kelime(ad));
            denetle(l.size() == 1, u"%1: %2 için aramada %3 sayfa"_s.arg(etiket, ad).arg(l.size()));
            if (l.isEmpty()) continue;
            kimlik.insert(ad, l.first());
            once.insert(ad, etag(l.first()));
        }
        const auto bak = [&](const QString& is, const std::function<void()>& f) {
            const int bas = istemci_->yazimIstegiSayisi();
            f();
            const int n = istemci_->yazimIstegiSayisi() - bas;
            denetle(n == 0, u"%1: %2 işlem üretti (%3 yazım isteği)"_s.arg(etiket, is).arg(n));
        };
        bak(u"Lügat"_s, [&] { lugatiHazirla(); });
        for (auto it = kimlik.cbegin(); it != kimlik.cend(); ++it) {
            const QString ad = it.key(), k = kelime(ad);
            bak(ad + u" yazımı"_s, [&] {
                const auto s = kelimeYaz(k);
                denetle(s.nesne == it.value(), u"%1: %2 başka bir sayfaya yazıldı"_s.arg(etiket, ad));
            });
            bak(ad + u" notları"_s, [&] { denetle(kelimeCek(k).degisen.isEmpty(), u"%1: %2 notu Okur'a yazıldı"_s.arg(etiket, ad)); });
            kayitAyni(ad, it.value());
        }
        if (kitap) {
            bak(u"kitap sayfası"_s, [&] { kitapYaz(); });
            kitapKaydiAyni(ks);
        }
        for (auto it = once.cbegin(); it != once.cend(); ++it) {
            const QString id = it.key() == u"Lügat"_s ? lugat_ : it.key() == u"kitap"_s ? ks : kimlik.value(it.key());
            denetle(etag(id) == it.value(), u"%1: %2 sayfasının etag'i değişti"_s.arg(etiket, it.key()));
        }
        for (const Kayit& k : depo_->kayitlar(sozluk_ns::NOT))
            denetle(damga.value(k.key) == k.hlc, u"%1: Okur'daki not %2 yeniden yazıldı"_s.arg(etiket, k.key));
    }

    // (b) Sayfada `eski`ye göre yalnız `yer:` blokları ve özellikler değişmiş (kaydın kendisi de bir özelliktir).
    void yalnizYerler(const QString& etiket, const QJsonObject& eski, const QJsonObject& yeni, int yeniYer)
    {
        const KelimeEslemesi k
            = KelimeEslemesi::coz(yeni.value(u"properties"_s).toObject().value(KelimeEslemesi::OZELLIK).toString());
        QHash<QString, QString> anahtari;
        for (auto it = k.bloklar.cbegin(); it != k.bloklar.cend(); ++it) anahtari.insert(it.value(), it.key());
        const auto harita = [](const QJsonObject& n) {
            QMap<QString, QString> m;
            for (const QJsonValue& v : n.value(u"blocks"_s).toArray())
                m.insert(v.toObject().value(u"id"_s).toString(), QString::fromUtf8(QJsonDocument(v.toObject()).toJson(QJsonDocument::Compact)));
            return m;
        };
        const auto e = harita(eski), y = harita(yeni);
        int eklenen = 0;
        for (auto it = y.cbegin(); it != y.cend(); ++it) {
            if (e.value(it.key()) == it.value()) continue;
            if (!e.contains(it.key())) ++eklenen;
            denetle(anahtari.value(it.key()).startsWith(u"yer:"_s),
                u"(b) %1: `yer:` olmayan blok değişti: %2 %3"_s.arg(etiket, anahtari.value(it.key()), it.value()));
        }
        for (auto it = e.cbegin(); it != e.cend(); ++it) denetle(y.contains(it.key()), u"(b) %1: blok silinmiş: %2"_s.arg(etiket, it.value()));
        denetle(eklenen == yeniYer, u"(b) %1: %2 yeni yer bekleniyordu, %3 var"_s.arg(etiket).arg(yeniYer).arg(eklenen));
        denetle(eski.value(u"properties"_s).toObject().value(u"okur_bakis_sayisi"_s).toInt() + yeniYer
                == yeni.value(u"properties"_s).toObject().value(u"okur_bakis_sayisi"_s).toInt(),
            u"(b) %1: bakış sayısı"_s.arg(etiket));
    }

    // (d) Kelimenin tek sayfası var, Lügat'ta bir kez; fazla arşivde, öbür cihazın satırı kalanda bir kez.
    void birlesmis(const QString& ad, const QString& fazla, const QString& kalan, const QString& serbest)
    {
        denetle(aramaBekle(kelime(ad), 1), u"(d) %1: aramada tek sayfa yok"_s.arg(ad));
        denetle(ara(kelime(ad)) == QStringList{kalan}, u"(d) %1: kalan sayfa başka"_s.arg(ad));
        denetle(arsivde(oku(fazla)), u"(d) %1: fazla arşivde değil"_s.arg(ad));
        const QStringList u = LugatKoleksiyonu::uyeler(oku(lugat_));
        denetle(u.count(kalan) == 1 && !u.contains(fazla), u"(d) %1: Lügat'ta tek üye değil"_s.arg(ad));
        int n = 0;
        for (const QJsonValue& v : oku(kalan).value(u"blocks"_s).toArray())
            if (v.toObject().value(u"text"_s).toString() == serbest) ++n;
        denetle(n == 1, u"(d) %1: öbür sayfanın satırı kalanda %2 kez"_s.arg(ad).arg(n));
    }

    // Çevrimdışı cihazın kendi sayfası: aynı anahtar, başka Idempotency-Key; kendi planı ve kaydıyla, Lügat'ta, sonunda serbest satır.
    QString ikinciSayfa(const QString& anahtar, const QString& serbest)
    {
        const Kelime k = kelimeVer(anahtar);
        QString h;
        const QString id = istemci_->nesneOlustur(alan_,
            QJsonObject{{u"type"_s, u"okur_kelime"_s},
                {u"properties"_s, QJsonObject{{u"name"_s, k.plan.ad}, {u"okur_kelime_anahtari"_s, anahtar}}}},
            u"iki-istemci-masaustu"_s, &h);
        gerek(!id.isEmpty(), h);
        KelimeNotBaglami nb = notBaglami(anahtar);
        KelimeYazici::SayfaGirdisi g;
        g.yazilislar = k.girdi.yazilislar;
        g.lugataEkle = [&] { return LugatKoleksiyonu::ekle(*istemci_, alan_, lugat_, {id}, &h); };
        g.notlar = &nb;
        KelimeYazici::Sonuc s;
        gerek(KelimeYazici::sayfayiYaz(*SayfaYazici::hedefYap(*istemci_, alan_, id), k.plan, g, {}, &s, &h), h);
        gerek(istemci_->bloklariKonumaEkle(alan_, id, QJsonObject{{u"position"_s, u"last"_s}},
                  QJsonArray{QJsonObject{{u"type"_s, u"paragraph"_s}, {u"text"_s, serbest}}}, nullptr, &h), h);
        return id;
    }

    // Kullanıcı Anytype'ta notun son satırını değiştirir.
    void anytypedaDuzenle(const QString& anahtar, const QString& not_, const QString& metin)
    {
        const QString id = sayfaKimligi(anahtar);
        const auto k = KelimeEslemesi::coz(oku(id).value(u"properties"_s).toObject().value(KelimeEslemesi::OZELLIK).toString());
        gerek(k.notlar.contains(not_) && !k.notlar.value(not_).bloklar.isEmpty(), u"sayfada not yok: "_s + not_);
        QString h;
        gerek(istemci_->yamala(alan_, id,
                  QJsonArray{QJsonObject{{u"op"_s, u"update_block"_s}, {u"id"_s, k.notlar.value(not_).bloklar.last()},
                      {u"set"_s, QJsonObject{{u"text"_s, metin}}}}}, &h).has_value(), h);
    }
    QString notMetni(const QString& n) const
    {
        const auto k = depo_->kayit(sozluk_ns::NOT, n);
        return k && k->doc ? k->doc->value(u"metin"_s).toString() : u"<yok>"_s;
    }

    // ---- döküm ve ortak dosyalar

    // Kotlin IkiIstemciTest.kelimeDokumu ile aynı biçim.
    void dok(const QString& ad, const QStringList& adlar)
    {
        QString s;
        const auto sayfa = [&](const QString& baslik, const QString& id, const QStringList& ozellikler) {
            const QJsonObject n = oku(id);
            s += u"# %1 %2\n"_s.arg(baslik, id);
            for (const QJsonValue& v : n.value(u"blocks"_s).toArray()) {
                const QJsonObject b = v.toObject();
                s += b.value(u"id"_s).toString() + u'|' + QString::number(b.value(u"indent"_s).toInt()) + u'|'
                    + b.value(u"type"_s).toString() + u'|' + b.value(u"text"_s).toString().replace(u'\n', u"⏎"_s) + u'\n';
            }
            for (const QString& o : ozellikler) s += o + u'=' + ozellikMetni(n.value(u"properties"_s).toObject().value(o)) + u'\n';
        };
        for (const QString& a : adlar)
            for (const QString& id : ara(kelime(a)))
                sayfa(a + u' ' + kelime(a), id,
                    {u"name"_s, u"okur_kelime_anahtari"_s, u"okur_tdv_listesi"_s, u"okur_favori"_s, u"okur_ilk_bakis"_s,
                        u"okur_son_bakis"_s, u"okur_bakis_sayisi"_s, u"okur_esleme"_s});
        QStringList u = LugatKoleksiyonu::uyeler(oku(lugat_));
        u.sort();
        s += u"# lügat %1\n"_s.arg(lugat_);
        for (const QString& x : std::as_const(u)) s += u"üye=%1\n"_s.arg(x);
        QStringList oz{SayfaYazici::OZELLIK_KITAP, SayfaYazici::OZELLIK_YAZAR};
        for (int i = 0; i < EslemeKaydi::PARCA_SAYISI; ++i) oz << EslemeKaydi::parcaAnahtari(i);
        sayfa(u"kitap"_s, kitapSayfasi(), oz);
        gerek(dosyaYaz(QDir(ortak_).filePath(u"dokum-kelime-%1-masaustu.txt"_s.arg(ad)), s.toUtf8()), u"döküm yazılamadı"_s);
    }
    void nesneSakla(const QString& ad)
    {
        gerek(dosyaYaz(yol(u"nesne-%1-%2.json"_s.arg(ad).arg(adim_)), QJsonDocument(oku(sayfaKimligi(kelime(ad)))).toJson(QJsonDocument::Compact)),
            u"nesne saklanamadı"_s);
    }
    void sunucuyaYaz()
    {
        QJsonObject sunucu = jsonOku(yol(u"sunucu.json"_s)).value_or(QJsonObject());
        for (const QString& ns : SOZLUK) {
            QJsonObject kayitlar = sunucu.value(ns).toObject();
            for (const Kayit& k : depo_->kayitlar(ns)) {
                if (kayitlar.value(k.key).toObject().value(u"hlc"_s).toString() >= k.hlc) continue;
                kayitlar.insert(k.key, QJsonObject{{u"hlc"_s, k.hlc}, {u"silindi"_s, k.silindi},
                                           {u"belge"_s, k.doc ? QJsonValue(*k.doc) : QJsonValue(QJsonValue::Null)}});
            }
            sunucu.insert(ns, kayitlar);
        }
        gerek(dosyaYaz(yol(u"sunucu.json"_s), QJsonDocument(sunucu).toJson(QJsonDocument::Compact)), u"sunucu.json yazılamadı"_s);
    }
    void sunucudanAl()
    {
        const QJsonObject sunucu = jsonOku(yol(u"sunucu.json"_s)).value_or(QJsonObject());
        for (const QString& ns : SOZLUK) {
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
                hlc_->gozlem(k.hlc);
                depo_->uzaktanUygula(k);
            }
        }
    }

    // ---- Okur verisi

    struct Gecis {
        int bolum = 0, konum = 0;
        QString yazilis;   // metindeki biçim
    };
    // Bölümde bu katlı yazılışın sıra'ncı geçişi.
    Gecis gecis(int bolum, const QString& katli, int sira)
    {
        const Bolum b = kulliyat_->bolum(*kulliyat_->kitap(KITAP), bolum);
        for (const Sayfa& s : b.sayfalar)
            for (const Blok& bl : s.bloklar)
                for (const Parca& p : bl.parcalar)
                    if (!p.anlam.isEmpty() && katliAnahtar(p.metin) == katli && sira-- == 0) return {bolum, p.bas, p.metin};
        throw Hata{u"kelime bölümde yeterince geçmiyor: "_s + katli};
    }
    BakisYeri yeri(const Gecis& g, bool konumlu)
    {
        const Bolum b = kulliyat_->bolum(*kulliyat_->kitap(KITAP), g.bolum);
        BakisYeri y;
        y.kitapId = KITAP;
        y.bolum = g.bolum;
        y.konum = g.konum;
        y.cevreMetin = b.metin.mid(std::max(0, g.konum - 25), 60);
        if (konumlu) y.locatorJson = konum::olustur(b, g.konum, konum::sayfaSirasi(b, g.konum), int(b.sayfalar.size()));
        return y;
    }
    void sozcukYaz(const QString& tdv, const QString& kubbealti, const QString& gorunen, const QString& tanim, qint64 ilk, qint64 son,
        bool favori = false)
    {
        Sozcuk s;
        s.gorunen = gorunen;
        s.katliAnahtar = katliAnahtar(gorunen);
        s.tdvId = tdv;
        s.kubbealtiId = kubbealti;
        if (!tdv.isEmpty()) {
            s.tdvBaslik = gorunen.toUpper();
            s.tdvTanim = tanim;
            s.tdvTur = TUR_DOGRUDAN;
        }
        s.favori = favori;
        if (favori) s.favoriTarih = son;
        s.ilkBakis = ilk;
        s.sonBakis = son;
        depo_->yerelYaz(sozluk_ns::SOZCUK, s.anahtar(), s.belge(), hlc_->damga());
    }
    void bakisYaz(int n, const QString& sozcuk, const BakisYeri& y, const QString& yazilis, qint64 tarih)
    {
        Bakis b;
        b.anahtar = u"b%1000000-0000-4000-8000-000000000000"_s.arg(n);
        b.sozcuk = sozcuk;
        b.kitapId = y.kitapId;
        b.bolum = y.bolum;
        b.konum = y.konum;
        b.locatorJson = y.locatorJson;
        b.cevreMetin = y.cevreMetin;
        b.tarih = tarih;
        b.katliYazilis = katliAnahtar(yazilis);
        depo_->yerelYaz(sozluk_ns::BAKIS, b.anahtar, b.belge(), hlc_->damga());
    }

    // 1. Söz'de en az iki, 2. Söz'de en az bir kez geçen anlamlı tek kelimeler (sıklık azalan, eşitte anahtar).
    QStringList sikKelimeler()
    {
        QHash<QString, int> say[2];
        const auto kitap = kulliyat_->kitap(KITAP);
        for (int i : {0, 1}) {
            const Bolum bolum = kulliyat_->bolum(*kitap, i);
            for (const Sayfa& s : bolum.sayfalar)
                for (const Blok& bl : s.bloklar)
                    for (const Parca& p : bl.parcalar)
                        if (const QString k = katliAnahtar(p.metin); !p.anlam.isEmpty() && k.size() > 2 && !k.contains(u' ')) ++say[i][k];
        }
        QStringList l;
        for (auto it = say[0].cbegin(); it != say[0].cend(); ++it)
            if (it.value() > 1 && say[1].contains(it.key())) l << it.key();
        const auto n = [&](const QString& k) { return say[0].value(k) + say[1].value(k); };
        std::sort(l.begin(), l.end(), [&](const QString& x, const QString& y) { return n(x) != n(y) ? n(x) > n(y) : x < y; });
        return l;
    }

    void okurVerisi()
    {
        const QStringList sik = sikKelimeler();
        gerek(sik.size() >= 5, u"1. Söz'de yeterli anlamlı kelime yok"_s);
        paylasim_ = QJsonObject{{u"k1"_s, sik[0]}, {u"k2"_s, sik[1]}, {u"k3"_s, sik[2]}, {u"k4"_s, sik[3]}, {u"y2"_s, sik[4]},
            {u"k5"_s, katliAnahtar(OZEL)}, {u"kitap"_s, KITAP}};
        const Gecis g1 = gecis(0, sik[0], 0), g1b = gecis(0, sik[0], 1), g2 = gecis(0, sik[1], 0), g3 = gecis(0, sik[2], 0),
                    g4 = gecis(0, sik[3], 0);
        sozcukYaz(u"k1"_s, {}, sik[0], u"Birinci kelimenin tanımı."_s, gun(12, 1, 9), gun(12, 5, 23), true);
        sozcukYaz({}, KUBBEALTI, sik[0], {}, gun(12, 2, 9), gun(12, 2, 9));
        bakisYaz(1, u"k1|"_s, yeri(g1, true), g1.yazilis, gun(12, 1, 9));
        bakisYaz(2, u"k1|"_s, yeri(g1b, false), g1b.yazilis, gun(12, 5, 23));
        BakisYeri baska = yeri(g1, false);
        baska.kitapId = BASKA_KITAP;
        baska.bolum = 3;
        baska.konum = 500;
        bakisYaz(3, u"|"_s + KUBBEALTI, baska, g1.yazilis, gun(12, 2, 9));
        depo_->durumYaz(u"anytype.kubbealti."_s + KUBBEALTI,
            u"{\"baslik\":\"%1\",\"arapca\":\"حقيقت\",\"anlamlar\":[{\"sira\":1,\"metin\":\"Birinci *anlam*.\"},{\"sira\":2,\"metin\":\"İkinci anlam.\"}]}"_s
                .arg(sik[0]));
        depo_->yerelYaz(sozluk_ns::ACILIS, acilisAnahtariKur(u"tdv"_s, u"k1"_s, CIHAZ), Acilis{2, gun(12, 5, 23)}.belge(), hlc_->damga());

        sozcukYaz(u"k2"_s, {}, sik[1], u"İkinci kelimenin tanımı."_s, gun(12, 3, 9), gun(12, 3, 9));
        bakisYaz(4, u"k2|"_s, yeri(g2, true), g2.yazilis, gun(12, 3, 9));
        sozcukYaz(u"k3"_s, {}, sik[2], u"Üçüncü kelimenin tanımı."_s, gun(12, 4, 9), gun(12, 4, 9));
        bakisYaz(5, u"k3|"_s, yeri(g3, true), g3.yazilis, gun(12, 4, 9));
        sozcukYaz(u"k4"_s, {}, sik[3], u"Dördüncü kelimenin tanımı."_s, gun(12, 6, 0), gun(12, 6, 0));
        bakisYaz(6, u"k4|"_s, yeri(g4, true), g4.yazilis, gun(12, 6, 0));   // gece yarısı
        sozcukYaz(u"k5"_s, {}, OZEL, u"“Tırnak” <i>x</i> [a](b) \\ ters_bölü ve ~~çizgi~~ `kod`"_s, gun(12, 7, 9), gun(12, 7, 9));
        BakisYeri yok = yeri(g4, false);
        yok.kitapId = u"herkul:risale:olmayan"_s;
        bakisYaz(7, u"k5|"_s, yok, OZEL, gun(12, 7, 9));
        BakisYeri tuhaf = yeri(g4, false);
        tuhaf.cevreMetin = u"  çevre\n metin [x] *y* <z> & \"tırnak\" "_s;
        bakisYaz(8, u"k5|"_s, tuhaf, OZEL, gun(12, 7, 8));
        depo_->yerelYaz(sozluk_ns::GIZLI, u"k5"_s, gizliBelgesi(gun(12, 7, 10)), hlc_->damga());

        SozlukYazici y(*depo_, *hlc_, [] { return simdi(); });
        gerek(y.notKaydet(N1, u"k2|"_s, u"birinci satır\nikinci satır"_s, gun(12, 3, 10))
                && y.notKaydet(N2, u"k2|"_s, u"tek satır: *yıldız*, alt_çizgi_ ve [köşeli]"_s, gun(12, 3, 11))
                && y.notKaydet(N4, u"k4|"_s, u"dördüncü kelimenin notu"_s, gun(12, 6, 1)),
            u"kelime notu yazılamadı"_s);
        for (int b : {0, 1})
            depo_->yerelYaz(okunan_bolum::NS, okunan_bolum::anahtar(KITAP, b),
                QJsonObject{{u"bookId"_s, KITAP}, {u"bolum"_s, b}, {u"ilk"_s, 1.0}, {u"son"_s, 2.0}}, hlc_->damga());
        depo_->durumYaz(kelime_durum::AKTARIM_DURUM, kelime_durum::BITTI);
    }

    // Bu cihazda yeni bakış (üretim yazıcısıyla).
    void yeniBakis(const QString& tdv, const QString& gorunen, const Gecis& g, const QString& anahtar)
    {
        BakSonucu b;
        b.kelime = gorunen;
        b.tdv = TdvOzet{tdv, gorunen.toUpper(), {}, {}, {}, true, TdvTur::Dogrudan};
        SozlukYazici y(*depo_, *hlc_, [] { return simdi(); });
        gerek(y.bakisKaydet(b, g.yazilis, yeri(g, true), anahtar) == std::optional<QString>(tdv + u'|'), u"bakış kaydedilemedi"_s);
    }

    void semayiKur()
    {
        QString h;
        const auto tur = [&](const QString& ad, const QString& cogul, const QString& anahtar, const QList<QStringList>& ozellikler) {
            QJsonArray tanimlar;
            for (const QStringList& o : ozellikler) {
                if ((o[0] != u"okur_esleme"_s && o[0] != u"okur_favori"_s) || anahtar != u"okur_kelime"_s)   // kitapla ortak
                    gerek(!istemci_->ozellikOlustur(alan_, QJsonObject{{u"key"_s, o[0]}, {u"name"_s, o[1]}, {u"format"_s, o[2]}}, &h).isEmpty(), h);
                if (!o[0].startsWith(u"okur_lugat"_s)) tanimlar << QJsonObject{{u"property"_s, o[0]}};
            }
            gerek(!istemci_->turOlustur(alan_,
                      QJsonObject{{u"name"_s, ad}, {u"plural_name"_s, cogul}, {u"api_key"_s, anahtar}, {u"layout"_s, u"basic"_s},
                          {u"property_definitions"_s, tanimlar}}, &h).isEmpty(), h);
        };
        QList<QStringList> kitap{{SayfaYazici::OZELLIK_KITAP, u"Okur kitap kimliği"_s, u"text"_s},
            {SayfaYazici::OZELLIK_YAZAR, u"Yazar"_s, u"text"_s}};
        for (int p = 0; p < EslemeKaydi::PARCA_SAYISI; ++p)
            kitap << QStringList{EslemeKaydi::parcaAnahtari(p), u"Okur eşleme kaydı %1"_s.arg(p), u"text"_s};
        // Okuma özellikleri (Aşama 3) ve Durum (türe eklenmez; tanımlı olması yeter).
        kitap << QStringList{u"okur_ilerleme"_s, u"İlerleme (%)"_s, u"number"_s} << QStringList{u"okur_baslama"_s, u"Başlama tarihi"_s, u"date"_s}
              << QStringList{u"okur_son_okuma"_s, u"Son okuma"_s, u"date"_s} << QStringList{u"okur_bitirme"_s, u"Bitirme tarihi"_s, u"date"_s}
              << QStringList{u"okur_okuma_sayisi"_s, u"Okuma sayısı"_s, u"number"_s} << QStringList{u"okur_favori"_s, u"Favori"_s, u"checkbox"_s}
              << QStringList{u"okur_not_sayisi"_s, u"Not sayısı"_s, u"number"_s} << QStringList{u"okur_vurgu_sayisi"_s, u"Vurgu sayısı"_s, u"number"_s}
              << QStringList{u"okur_yer_imi_sayisi"_s, u"Yer imi sayısı"_s, u"number"_s}
              << QStringList{u"okur_kelime_sayisi"_s, u"Bakılan kelime sayısı"_s, u"number"_s};
        gerek(!istemci_->ozellikOlustur(alan_,
                  QJsonObject{{u"key"_s, u"okur_durum"_s}, {u"name"_s, u"Durum"_s}, {u"format"_s, u"select"_s},
                      {u"options"_s, QJsonArray{QJsonObject{{u"name"_s, u"Okunuyor"_s}}, QJsonObject{{u"name"_s, u"Bitti"_s}}}}}, &h).isEmpty(), h);
        tur(u"Kitap"_s, u"Kitaplar"_s, u"okur_kitap"_s, kitap);
        tur(u"Kelime"_s, u"Kelimeler"_s, u"okur_kelime"_s,
            {{u"okur_kelime_anahtari"_s, u"Okur kelime anahtarı"_s, u"text"_s}, {u"okur_esleme"_s, u"Okur eşleme kaydı"_s, u"text"_s},
                {u"okur_tdv_listesi"_s, u"TDV Listesinde"_s, u"checkbox"_s}, {u"okur_favori"_s, u"Favori"_s, u"checkbox"_s},
                {u"okur_ilk_bakis"_s, u"İlk bakış"_s, u"date"_s}, {u"okur_son_bakis"_s, u"Son bakış"_s, u"date"_s},
                {u"okur_bakis_sayisi"_s, u"Bakış sayısı"_s, u"number"_s}, {u"okur_lugat"_s, u"Okur Lügat koleksiyonu"_s, u"checkbox"_s},
                {u"okur_lugat_kurulum"_s, u"Okur Lügat kurulumu"_s, u"number"_s}});
    }

    void birinci()
    {
        QString h, ifade;
        gerek(istemci_->hesapOlustur(u"Okur İki İstemci Kelime"_s, AgKipi::YalnizYerel, &ifade, &h).has_value(), h);
        gerek(dosyaYaz(yol(u"ifade"_s), ifade.toUtf8(), true), u"ifade dosyası yazılamadı"_s);
        ifade.fill(u' ');
        alan_ = istemci_->alanOlustur(u"Kitaplar"_s, &h);
        gerek(!alan_.isEmpty(), h);
        semayiKur();
        okurVerisi();
        lugatiHazirla();
        const QStringList yazilan{u"k1"_s, u"k2"_s, u"k4"_s, u"k5"_s};
        for (const QString& ad : yazilan) kelimeYaz(kelime(ad));
        kitapYaz();
        for (const QString& ad : yazilan) denetle(aramaBekle(kelime(ad), 1), ad + u" aramada yok"_s);
        denetle(LugatKoleksiyonu::uyeler(oku(lugat_)).size() == 4, u"Lügat'ta dört üye yok"_s);
        sifirIslem(u"yankı"_s, yazilan);
        paylasim_.insert(u"alan"_s, alan_);
        paylasim_.insert(u"lugat"_s, lugat_);
        paylasim_.insert(u"k4kalan"_s, sayfaKimligi(kelime(u"k4"_s)));
        nesneSakla(u"k1"_s);
        gerek(dosyaYaz(yol(u"paylasim.json"_s), QJsonDocument(paylasim_).toJson(QJsonDocument::Compact)), u"paylasim.json yazılamadı"_s);
        sunucuyaYaz();
        dok(u"1"_s, yazilan);
        yaz(u"kelime adımı 1 (masaüstü): 4 kelime sayfası, Lügat ve kitap sayfası yazıldı"_s);
    }

    void ucuncu()
    {
        const auto p = jsonOku(yol(u"paylasim.json"_s));
        gerek(p.has_value(), u"paylasim.json okunamadı"_s);
        paylasim_ = *p;
        alan_ = kelime(u"alan"_s);
        {
            QFile f(yol(u"ifade"_s));
            gerek(f.open(QIODevice::ReadOnly), u"ifade okunamadı"_s);
            QString ifade = QString::fromUtf8(f.readAll()).trimmed(), h;
            const bool girdi = istemci_->hesabaGir(ifade, AgKipi::YalnizYerel, &h).has_value();
            ifade.fill(u' ');
            gerek(girdi, h);
        }
        const QStringList hepsi{u"k1"_s, u"k2"_s, u"k3"_s, u"k4"_s, u"k5"_s};
        lugatiHazirla();
        denetle(lugat_ == kelime(u"lugat"_s), u"Lügat değişti"_s);
        dok(u"3a"_s, hepsi);

        // (b) telefonun yeni bakışı: yalnız yer blokları ve özellikler.
        const auto k1Once = jsonOku(yol(u"nesne-k1-1.json"_s));
        gerek(k1Once.has_value(), u"k1'in adım 1 sayfası yok"_s);
        yalnizYerler(u"telefonun k1 bakışı"_s, *k1Once, oku(sayfaKimligi(kelime(u"k1"_s))), 1);

        // (c) Okur eşitlemesi gelmeden çekme: telefonun aldığı değişiklik ezilmez, Anytype'ta duran yeni değişiklik buraya iner.
        kelimeCek(kelime(u"k2"_s));
        denetle(notMetni(N2) == kelime(u"n2metni"_s), u"(c) Anytype'taki not değişikliği masaüstüne inmedi: "_s + notMetni(N2));
        sunucudanAl();
        denetle(notMetni(N1) == kelime(u"n1metni"_s), u"(c) telefonun aldığı not metni masaüstünde farklı: "_s + notMetni(N1));
        denetle(notMetni(N2) == kelime(u"n2metni"_s), u"(c) not eşitlemeden sonra değişti: "_s + notMetni(N2));

        // (d) telefonun birleştirdiği k4; sonra bütün sayfalar ve kitap 0 işlem (k3'ün sayfasını telefon açtı, burada ilk kez görülür).
        birlesmis(u"k4"_s, kelime(u"k4fazla"_s), kelime(u"k4kalan"_s), kelime(u"serbestK"_s));
        sifirIslem(u"telefondan sonra"_s, {u"k1"_s, u"k2"_s, u"k4"_s, u"k5"_s});
        sifirIslem(u"telefonun açtığı k3"_s, hepsi);

        // (d) tersi: masaüstü k3'ün sayfasını "çevrimdışı" kendi açmış; bağlantı kendi sayfasına, sonra birleşir.
        const QString k3 = kelime(u"k3"_s), kalan = sayfaKimligi(k3);
        const QString fazla = ikinciSayfa(k3, SERBEST_M);
        depo_->durumYaz(KelimeYazici::durumAnahtari(k3), fazla);
        kitapYaz();
        denetle(aramaBekle(k3, 2), u"(d) k3 için aramada iki sayfa yok"_s);
        auto s = kelimeYaz(k3);
        denetle(s.nesne == kalan, u"(d) k3: en eski sayfa seçilmedi"_s);
        CiftBirlestirici::Sonuc c;
        QString h;
        gerek(CiftBirlestirici::kelimeBirlestir(*istemci_, alan_, k3, baglam(k3), &c, &h), h);
        denetle(c.arsivlenen == QStringList{fazla} && !c.engel, u"(d) k3 birleşmedi: "_s + c.engelNedeni);
        denetle(aramaBekle(k3, 1), u"(d) k3 için aramada tek sayfa yok"_s);
        kelimeYaz(k3);
        kitapYaz();
        birlesmis(u"k3"_s, fazla, kalan, SERBEST_M);
        paylasim_.insert(u"k3fazla"_s, fazla);
        paylasim_.insert(u"k3kalan"_s, kalan);
        paylasim_.insert(u"serbestM"_s, SERBEST_M);

        // (b) tersi: yeni bakış; (c) tersi: Anytype'ta değişen notu masaüstü alır.
        nesneSakla(u"k1"_s);
        yeniBakis(u"k1"_s, kelime(u"k1"_s), gecis(1, kelime(u"k1"_s), 0), u"bd000000-0000-4000-8000-000000000000"_s);
        kelimeYaz(kelime(u"k1"_s));
        anytypedaDuzenle(kelime(u"k2"_s), N1, u"ikinci satır (Anytype'ta yeniden)"_s);
        denetle(kelimeCek(kelime(u"k2"_s)).degisen == QStringList{N1}, u"(c) değişen not alınmadı"_s);
        paylasim_.insert(u"n1metni"_s, notMetni(N1));
        denetle(notMetni(N1) == u"birinci satır\nikinci satır (Anytype'ta yeniden)"_s, u"(c) alınan metin farklı: "_s + notMetni(N1));
        sifirIslem(u"yankı"_s, hepsi);
        anytypedaDuzenle(kelime(u"k4"_s), N4, u"dördüncü kelimenin notu, Anytype'ta"_s);   // telefon alacak
        paylasim_.insert(u"n4metni"_s, u"dördüncü kelimenin notu, Anytype'ta"_s);
        gerek(dosyaYaz(yol(u"paylasim.json"_s), QJsonDocument(paylasim_).toJson(QJsonDocument::Compact)), u"paylasim.json yazılamadı"_s);
        sunucuyaYaz();
        dok(u"3"_s, hepsi);
        yaz(u"kelime adımı 3 (masaüstü): telefonun sayfalarında 0 işlem; k3 birleşti, yeni bakış ve not yazıldı"_s);
    }
};

}  // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    const QStringList a = app.arguments();
    if (a.size() != 3 || (a[1] != u"1"_s && a[1] != u"3"_s)) {
        hataYaz(u"Kullanım: kelam-anytype-iki-istemci-kelime <1|3> <ortak dizin>"_s);
        return 2;
    }
    if (!QDir(QDir(a[2]).filePath(u"kelime"_s)).exists()) {
        hataYaz(u"Ortak dizin yok: "_s + a[2] + u"/kelime"_s);
        return 2;
    }
    return KelimeAdimi(a[2], a[1].toInt()).calistir();
}
