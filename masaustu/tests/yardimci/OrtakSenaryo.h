#pragma once

// İki istemcinin ortak senaryoları ve fikstür kaydı (Android planı Görev 3, karar D8).
//
// Ortak fikstürler (masaustu/tests/veri/anytype-ortak/*.json) masaüstünün çekirdeğinden üretilir, depoda durur; Android
// (app/src/test/.../anytype/OrtakFikstur.kt) aynı dosyaları okur. Senaryoların tek kopyası vardır:
//   - Saf tablolar (özet metinleri, eşleme kaydı örnekleri, not blokları satırları, oturum karar tablosu) bu dosyadadır;
//     mevcut sınamalar (tst_anytype_not, tst_anytype_sayfa, tst_anytype_oturum) onları buradan okur.
//   - Adım adım senaryolar (sayfa yazımı, not eşitleme, plan, çeviri) mevcut sınama işlevlerinde kalır; kurucuları
//     (Kurulum, Ortam) burada. Ortak üretici (tst_anytype_ortak) o sınama sınıflarını kendi içinde koşar; her
//     `yaz`/`esitle`/`planla`/`cevir` çağrısı, kayıtçı açıkken, girdisi ve çıktısıyla bir örnek olur.
// Kayıtçı yokken (olağan sınama koşusu) buradaki sarmalayıcılar doğrudan çekirdeği çağırır.
//
// Taşınamayan örnek kaydedilmez (sayılır): çağrının ortasında koşan geri çağrısı (kanonik, reddet, yamaOncesi,
// kosulluOncesi) olan sahte sayfa, çok büyük örnek (ORNEK_SINIRI).

#include "cekirdek/Kaynaklar.h"
#include "cekirdek/anytype/AnyBlockCevirici.h"
#include "cekirdek/anytype/CiftBirlestirici.h"
#include "cekirdek/anytype/DefterKaydi.h"
#include "cekirdek/anytype/EslemeKaydi.h"
#include "cekirdek/anytype/HerkulAnlamlari.h"
#include "cekirdek/anytype/KelimeDizini.h"
#include "cekirdek/anytype/KelimeEslemesi.h"
#include "cekirdek/anytype/KelimeSayfasiPlani.h"
#include "cekirdek/anytype/KelimeYazici.h"
#include "cekirdek/anytype/KisaTarih.h"
#include "cekirdek/anytype/KitapOzellikleri.h"
#include "cekirdek/anytype/KitapSayfasiPlani.h"
#include "cekirdek/anytype/LugatKoleksiyonu.h"
#include "cekirdek/anytype/NotBloklari.h"
#include "cekirdek/anytype/NotEsitleyici.h"
#include "cekirdek/anytype/OkumaGunlugu.h"
#include "cekirdek/anytype/OturumKilidi.h"
#include "cekirdek/anytype/SayfaYazici.h"
#include "cekirdek/arama/Katlama.h"
#include "cekirdek/depo/Depo.h"
#include "cekirdek/depo/Hlc.h"
#include "cekirdek/isaret/IsaretBelgeleri.h"
#include "cekirdek/isaret/IsaretPlani.h"
#include "cekirdek/isaret/IsaretRenkleri.h"
#include "cekirdek/kulliyat/Kulliyat.h"
#include "cekirdek/okuma/OkunanBolumler.h"
#include "cekirdek/sozluk/SozlukOzeti.h"
#include "yardimci/SahteSayfa.h"
#include "yardimci/Varlik.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QMap>
#include <QTemporaryDir>
#include <QtTest>

#include <algorithm>
#include <climits>
#include <functional>
#include <optional>
#include <utility>

namespace kelam::anytype::ortak {

using namespace Qt::StringLiterals;

// ================================================================================================= kayıtçı

// Bir örneğin sıkı JSON'u bundan büyükse kaydedilmez (ör. binlerce bloklu işlem sınırı sınamaları).
inline constexpr qsizetype ORNEK_SINIRI = 384 * 1024;

struct Kayitci {
    QMap<QString, QJsonArray> ornekler;   // dosya (uzantısız) → örnekler, kayıt sırasıyla
    QHash<QString, int> sayac;            // dosya + ad tabanı → çağrı sırası
    QMap<QString, int> atlanan;           // dosya → taşınamayan ya da çok büyük olduğu için atlanan örnek
    QString sinif;                        // koşan sınama sınıfının kısa adı ("not", "sayfa", "plan", "cevirici")
};
inline Kayitci* kayitci = nullptr;

// Kural etiketleri: örnek adının önüne (Android sınaması adlarla arar, ör. "P15").
inline QString etiket(const QString& islev)
{
    static const QHash<QString, QString> e{
        {u"test_anytypeta_silinen_notun_vurgusu_kalir"_s, u"P14"_s},
        {u"test_bolunen_satir_notta_kalir"_s, u"P15"_s},
        {u"test_anytypeta_eklenen_satir_nota_katilir"_s, u"P15"_s},
        {u"test_eski_komsu_katilmaz"_s, u"P15"_s},
        {u"test_iki_notun_arasindaki_yeni_satir_usttekinindir"_s, u"P15"_s},
        {u"test_bos_satir_serbest_tutar"_s, u"P15"_s},
        {u"test_anytypeta_silinen_not_okurda_silinir"_s, u"P16"_s},
        {u"test_silme_guvenligi"_s, u"P16"_s},
        {u"test_notun_satirlari_arasinda_kalan_eski_yazi_serbesttir"_s, u"P17"_s},
        {u"test_komsusu_tasininca_eski_yazi_katilmaz"_s, u"P17"_s},
        {u"test_katilan_satir_notla_silinmez"_s, u"P20"_s},
        {u"test_yarim_eklemenin_satiri_komsu_nota_girmez"_s, u"yarım ekleme"_s},
        {u"test_yaniti_gelmeyen_paketten_onceki_satirlar_bilinir"_s, u"yarım ekleme"_s},
        {u"test_taninmayan_yarim_ekleme_hicbir_nota_katilmaz"_s, u"yarım ekleme"_s},
        {u"test_bayat_is_daha_yeni_okur_metnini_ezmez"_s, u"bayat iş"_s},
        {u"test_bayat_is_cakismada_yeni_okur_metnini_saklar"_s, u"bayat iş"_s},
        {u"test_yazarken_degisen_not_eski_isle_ezilmez"_s, u"bayat iş"_s},
        {u"test_kesilip_yeniden_denenen_is_iki_tarafi_ayirmaz"_s, u"bayat iş"_s},
        {u"test_silinen_notun_eski_isi_yazilmaz"_s, u"bayat iş"_s},
        {u"test_rastgele_kesintide_satir_kaybolmaz"_s, u"rastgele"_s},
        // Aşama 3 Görev 5: okuma günlüğü ve özellikler (sayfa.json, kitap_kelime.json).
        {u"test_gunluk_ilk_yazim"_s, u"gunluk_ilk"_s},
        {u"test_yeni_gun_yalniz_ay_blogu_guncellenir"_s, u"gunluk_yeni_gun"_s},
        {u"test_yeni_ay_yeni_blok"_s, u"gunluk_yeni_ay"_s},
        {u"test_gunluk_kelime_listesinin_onunde"_s, u"gunluk_kelimeler_varken"_s},
        {u"test_eksik_ay_parcasinda_gunluge_dokunulmaz"_s, u"gunluk_eksik_parca"_s},
        {u"test_okunamayan_ayda_yalniz_o_aya_dokunulmaz"_s, u"gunluk_okunamayan_ay"_s},
        {u"test_onarimdan_sonra_ay_blogu"_s, u"gunluk_onarim"_s},   // A3-17
        {u"test_ozellikler_yazilir"_s, u"ozellikler"_s},
        {u"test_elle_degisen_okuma_ozelligi_yazilmaz"_s, u"ozellikler"_s},
        {u"test_motor_biciminde_elle_sayilmaz"_s, u"ozellikler"_s},
        {u"test_baska_okuma_bicimleri_elle_sayilmaz"_s, u"ozellikler"_s},
        {u"test_onceden_doldurulmus_okuma_ozelligi_ezilmez"_s, u"ozellikler"_s},
        {u"test_kayit_yazimi_dusunce_ozellik_elle_sayilmaz"_s, u"ozellik_kesinti"_s},   // Görev 5 denetimi I1
        {u"test_kesilen_yazimda_elle_degisen_ozellik_korunur"_s, u"ozellik_kesinti"_s},
        {u"test_sayfadaki_deger_istenense_elle_sayilmaz"_s, u"ozellik_kesinti"_s},
        {u"test_silinen_secenekte_ay_ikilenmez"_s, u"secenek_silinmis"_s},   // Görev 5 düzeltme 2
        {u"test_silinen_secenekte_kelime_listesi_ikilenmez"_s, u"secenek_silinmis"_s},
        {u"test_silinen_secenekte_elle_degisen_ozellik_korunur"_s, u"secenek_silinmis"_s},
        {u"test_ozelliksiz_kayit_da_duserse_iz_kalir"_s, u"secenek_silinmis"_s},
        {u"test_bayat_yerel_katki_kayittaki_sureyi_kisaltmaz"_s, u"A3-19"_s},
        {u"test_kesilen_eklemeden_sonra_satiri_degisen_ay_ikilenmez"_s, u"gunluk_kesinti"_s},
        {u"test_supheli_gunluk_blogu_degismisse_kullanicinin"_s, u"gunluk_kesinti"_s},
        {u"test_rastgele_okuma_sirasinda_bolumler_sirada"_s, u"rastgele"_s},
        {u"test_kesilen_ekleme_kopya_birakmaz"_s, u"kesinti"_s},
        {u"test_islemlerden_sonra_kesinti"_s, u"kesinti"_s},
        {u"test_kesintide_etiket_ikilenmez"_s, u"kesinti"_s},
        {u"test_sayfada_metni_olan_bolum_okunmus_sayilir"_s, u"D11"_s},
        {u"test_kayitta_metni_olan_bolum_okunmus_sayilir"_s, u"D11"_s},
        {u"test_yer_etiketi_tarihi"_s, u"dilim"_s},   // kelime_plani.json: gece yarısı çevresinde iki saat dilimi
        {u"test_kisa_tarih"_s, u"dilim"_s},
    };
    return e.value(islev);
}

// Kaçıncı çağrı kaydedilir: rastgele sınamalardan seçme, çok çağrılı döngülerden ilk örnekler.
inline bool kaydedilsin(const QString& islev, int n)
{
    if (islev == u"test_rastgele_kesintide_satir_kaybolmaz"_s) return n == 150;   // tohum başına bir örnek
    if (islev == u"test_rastgele_okuma_sirasinda_bolumler_sirada"_s) return n % 7 == 1;   // küçük olanlardan (aşağıda) 20
    if (islev == u"test_metin_kaybi_yok"_s || islev == u"test_cumle_sonu_gercek_metin"_s) return n <= 12;
    return n <= 40;
}

inline QByteArray sikiJson(const QJsonObject& o) { return QJsonDocument(o).toJson(QJsonDocument::Compact); }
inline QByteArray sikiJson(const QJsonArray& a) { return QJsonDocument(a).toJson(QJsonDocument::Compact); }

// Örneği ekler. ozelAd boşsa ad koşan sınamadan: "[etiket · ]<sınıf>/<işlev>[/<veri etiketi>] #<n>".
inline void kaydet(const QString& dosya, const QJsonObject& girdi, const QJsonObject& cikti, const QString& ozelAd = {})
{
    if (!kayitci) return;
    QString taban = ozelAd, islev;
    if (taban.isEmpty()) {
        islev = QString::fromUtf8(QTest::currentTestFunction());
        taban = kayitci->sinif + u'/' + islev;
        if (const char* v = QTest::currentDataTag(); v && *v) taban += u'/' + QString::fromUtf8(v);
        if (const QString e = etiket(islev); !e.isEmpty()) taban = e + u" · "_s + taban;
    }
    const int n = ++kayitci->sayac[dosya + u'\x1f' + taban];
    if (!islev.isEmpty() && !kaydedilsin(islev, n)) return;
    const QJsonObject o{{u"ad"_s, ozelAd.isEmpty() ? u"%1 #%2"_s.arg(taban).arg(n) : taban}, {u"girdi"_s, girdi},
        {u"cikti"_s, cikti}};
    // Rastgele sayfa senaryosunun 320 paragraflık bölümleri dosyayı şişirmesin: ondan yalnız küçük 20 örnek.
    const bool rastgeleSayfa = islev == u"test_rastgele_okuma_sirasinda_bolumler_sirada"_s;
    if (sikiJson(o).size() > (rastgeleSayfa ? 48 * 1024 : ORNEK_SINIRI)
        || (rastgeleSayfa && kayitci->sayac.value(u"rastgele-sayfa"_s) >= 20)) {
        ++kayitci->atlanan[dosya];
        return;
    }
    if (rastgeleSayfa) ++kayitci->sayac[u"rastgele-sayfa"_s];
    kayitci->ornekler[dosya].append(o);
}
inline void atla(const QString& dosya)
{
    if (kayitci) ++kayitci->atlanan[dosya];
}

// ================================================================================================= JSON biçimleri
// Masaüstü modelinin adlarıyla; varsayılan değerli alan yazılmaz. Android eşlemesi Görev 4'te.

inline QString adi(BlokTuru t)
{
    static const char* a[] = {"paragraf", "baslik", "arapca", "dipnot", "siir", "farsca", "imza", "kaynakca", "liste",
        "resim", "tablo", "sayfaIsareti"};
    return QString::fromLatin1(a[int(t)]);
}
inline QString adi(Hiza h)
{
    static const char* a[] = {"ikiYana", "sol", "orta", "sag"};
    return QString::fromLatin1(a[int(h)]);
}
inline QString adi(ParcaTuru t)
{
    static const char* a[] = {"metin", "arapca", "dipnotIsareti", "satirSonu"};
    return QString::fromLatin1(a[int(t)]);
}
inline QString adi(Bicim b)
{
    static const char* a[] = {"risale", "pirlanta", "arapcaKitap", "dua", "tesbihat", "kitaplarim"};
    return QString::fromLatin1(a[int(b)]);
}

inline QJsonArray siraliDizi(const QStringList& l)
{
    QStringList s = l;
    s.sort();
    return QJsonArray::fromStringList(s);
}
inline QJsonArray siraliDizi(const QSet<int>& k)
{
    QList<int> l(k.begin(), k.end());
    std::sort(l.begin(), l.end());
    QJsonArray a;
    for (int i : l) a << i;
    return a;
}

inline QJsonObject parcaJson(const Parca& p)
{
    QJsonObject o{{u"bas"_s, p.bas}, {u"metin"_s, p.metin}};
    if (p.tur != ParcaTuru::Metin) o[u"tur"_s] = adi(p.tur);
    if (!p.anlam.isEmpty()) o[u"anlam"_s] = p.anlam;
    if (p.kalin) o[u"kalin"_s] = true;
    if (p.egik) o[u"egik"_s] = true;
    if (!p.hedef.isEmpty()) o[u"hedef"_s] = p.hedef;
    if (p.numara) o[u"numara"_s] = true;
    if (!p.baglanti.isEmpty()) o[u"baglanti"_s] = p.baglanti;
    return o;
}
inline QJsonArray parcalarJson(const QList<Parca>& l)
{
    QJsonArray a;
    for (const Parca& p : l) a << parcaJson(p);
    return a;
}

inline QJsonObject blokJson(const Blok& b)
{
    QJsonObject o{{u"tur"_s, adi(b.tur)}, {u"parcalar"_s, parcalarJson(b.parcalar)}};
    if (!b.kimlik.isEmpty()) o[u"kimlik"_s] = b.kimlik;
    if (b.derinlik != 1) o[u"derinlik"_s] = b.derinlik;
    if (b.hiza != Hiza::IkiYana) o[u"hiza"_s] = adi(b.hiza);
    if (!b.capalar.isEmpty()) o[u"capalar"_s] = siraliDizi(QStringList(b.capalar.begin(), b.capalar.end()));
    if (b.liste)
        o[u"liste"_s] = QJsonObject{{u"sirali"_s, b.liste->sirali}, {u"numara"_s, b.liste->numara},
            {u"derinlik"_s, b.liste->derinlik}, {u"stil"_s, b.liste->stil}, {u"devam"_s, b.liste->devam}};
    if (b.alinti) o[u"alinti"_s] = true;
    if (b.altyazi) o[u"altyazi"_s] = true;
    if (b.resim)
        o[u"resim"_s] = QJsonObject{{u"varlik"_s, b.resim->varlik}, {u"genislik"_s, b.resim->genislik},
            {u"yukseklik"_s, b.resim->yukseklik}, {u"alt"_s, b.resim->alt}};
    if (b.tablo) {
        QJsonArray satirlar;
        for (const TabloSatiri& s : b.tablo->satirlar) {
            QJsonArray hucreler;
            for (const TabloHucresi& h : s.hucreler)
                hucreler << QJsonObject{{u"sutun"_s, h.sutun}, {u"sutunAyir"_s, h.sutunAyir}, {u"satirAyir"_s, h.satirAyir},
                    {u"baslik"_s, h.baslik}, {u"hiza"_s, adi(h.hiza)}, {u"parcalar"_s, parcalarJson(h.parcalar)}};
            satirlar << hucreler;
        }
        o[u"tablo"_s] = QJsonObject{{u"sutunSayisi"_s, b.tablo->sutunSayisi}, {u"satirlar"_s, satirlar}};
    }
    if (!b.etiket.isEmpty()) o[u"etiket"_s] = b.etiket;
    if (b.yer != 0) o[u"yer"_s] = b.yer;
    if (!b.notCapalari.isEmpty()) {
        QJsonObject n;
        for (auto it = b.notCapalari.begin(); it != b.notCapalari.end(); ++it) n[it.key()] = it.value();
        o[u"notCapalari"_s] = n;
    }
    if (b.wordNotu) o[u"wordNotu"_s] = true;
    return o;
}
inline QJsonArray bloklarJson(const QList<Blok>& l)
{
    QJsonArray a;
    for (const Blok& b : l) a << blokJson(b);
    return a;
}

inline QJsonObject bolumSatiri(const Bolum& b)
{
    QJsonArray sayfalar;
    for (const Sayfa& s : b.sayfalar) {
        QJsonObject o{{u"bloklar"_s, bloklarJson(s.bloklar)}, {u"dipnotlar"_s, bloklarJson(s.dipnotlar)}};
        if (s.no) o[u"no"_s] = *s.no;
        sayfalar << o;
    }
    QJsonObject o{{u"sira"_s, b.sira}, {u"baslik"_s, b.baslik}, {u"metin"_s, b.metin}, {u"sayfalar"_s, sayfalar}};
    if (b.arapcaAgirlikli) o[u"arapcaAgirlikli"_s] = true;
    if (!b.disNotlar.isEmpty()) {
        QJsonObject d;
        for (auto it = b.disNotlar.begin(); it != b.disNotlar.end(); ++it) d[it.key()] = bloklarJson(it.value());
        o[u"disNotlar"_s] = d;
    }
    return o;
}

// Sınamaların kullandığı külliyat bölümleri dosyada adla anılır ({"kulliyat": kitap, "sira": n}); iki istemci de aynı
// külliyattan (app/src/main/assets/herkul) yükler. Başka bölüm satır satır yazılır.
inline const QList<std::pair<QString, QList<int>>>& kulliyatBolumleri()
{
    static const QList<std::pair<QString, QList<int>>> l{
        {u"herkul:risale:sozler"_s, {0, 1, 2, 3, 4, 5, 6, 7}},
        {u"herkul:pirlanta:kirik_testi_13_mefkure_yolculugu-169"_s, {0}},
        {u"herkul:pirlanta:prizma9-kendi-ruhumuzu-ararken-155"_s, {0, 1, 2}},
    };
    return l;
}
inline QJsonObject bolumJson(const Bolum& b)
{
    struct Bilinen { QString kitap; int sira; QJsonObject satir; };
    static const QHash<QString, QList<Bilinen>> bilinen = [] {
        QHash<QString, QList<Bilinen>> h;
        if (!kelam::sinama::kulliyatVar()) return h;   // açık depo, varlık paketi yok
        const Kulliyat k(Kaynaklar::herkulKoku());
        for (const auto& [kimlik, siralar] : kulliyatBolumleri()) {
            const auto kitap = k.kitap(kimlik);
            if (!kitap) continue;
            for (int i : siralar) {
                const Bolum x = k.bolum(*kitap, i);
                h[x.metin].append(Bilinen{kimlik, i, bolumSatiri(x)});
            }
        }
        return h;
    }();
    if (b.metin.size() >= 1000)
        if (const auto it = bilinen.constFind(b.metin); it != bilinen.cend()) {
            const QJsonObject satir = bolumSatiri(b);
            for (const Bilinen& x : *it)
                if (x.satir == satir) return QJsonObject{{u"kulliyat"_s, x.kitap}, {u"sira"_s, x.sira}};
        }
    return bolumSatiri(b);
}
inline QJsonArray bolumlerJson(const QList<Bolum>& l)
{
    QJsonArray a;
    for (const Bolum& b : l) a << bolumJson(b);
    return a;
}

inline QJsonObject kitapJson(const KitapBilgisi& k)
{
    QJsonObject o{{u"kimlik"_s, k.kimlik}, {u"baslik"_s, k.baslik}, {u"bicim"_s, adi(k.bicim)}};
    if (!k.yazar.isEmpty()) o[u"yazar"_s] = k.yazar;
    if (!k.koleksiyon.isEmpty()) o[u"koleksiyon"_s] = k.koleksiyon;
    if (!k.slug.isEmpty()) o[u"slug"_s] = k.slug;
    return o;
}

inline QJsonObject isaretJson(const Isaret& i)
{
    QJsonObject o{{u"anahtar"_s, i.anahtar}, {u"kitap"_s, i.kitap}, {u"bolum"_s, i.bolum}, {u"bas"_s, i.bas},
        {u"son"_s, i.son}, {u"secili"_s, i.secili}, {u"not"_s, i.notMetni}, {u"renk"_s, i.renk}, {u"tur"_s, i.tur},
        {u"olusturma"_s, i.olusturma}, {u"guncelleme"_s, i.guncelleme}};
    if (i.basKonum) o[u"basKonum"_s] = *i.basKonum;
    if (i.sonKonum) o[u"sonKonum"_s] = *i.sonKonum;
    return o;
}
inline QJsonArray isaretlerJson(const QList<Isaret>& l)
{
    QJsonArray a;
    for (const Isaret& i : l) a << isaretJson(i);
    return a;
}
inline QJsonObject yerImiJson(const YerImi& y)
{
    QJsonObject o{{u"anahtar"_s, y.anahtar}, {u"kitap"_s, y.kitap}, {u"bolum"_s, y.bolum}, {u"konum"_s, y.konum},
        {u"baslik"_s, y.baslik}, {u"olusturma"_s, y.olusturma}, {u"guncelleme"_s, y.guncelleme}};
    if (y.konumJson) o[u"konumJson"_s] = *y.konumJson;
    return o;
}
inline QJsonArray yerImleriJson(const QList<YerImi>& l)
{
    QJsonArray a;
    for (const YerImi& y : l) a << yerImiJson(y);
    return a;
}

inline QJsonArray vurgularJson(const QList<VurguAraligi>& l)
{
    QJsonArray a;
    for (const VurguAraligi& v : l)
        a << QJsonObject{{u"bas"_s, v.bas}, {u"son"_s, v.son}, {u"renk"_s, v.renk}, {u"altiCizili"_s, v.altiCizili}};
    return a;
}

inline QJsonObject planJson(const KitapSayfasiPlani& p, int bolumSayisi)
{
    QJsonArray bolumler;
    for (const PlanBolumu& b : p.bolumler)
        bolumler << QJsonObject{{u"tur"_s, b.tur == PlanBolumu::Metin ? u"metin"_s : u"okunmadi"_s},
            {u"bas"_s, QJsonArray{b.basBolum, b.basOfset}}, {u"son"_s, QJsonArray{b.sonBolum, b.sonOfset}},
            {u"notlar"_s, QJsonArray::fromStringList(b.notlar)}, {u"baslik"_s, b.baslik}};
    QJsonArray yerImleri, vurgu;
    for (const YerImi& y : p.yerImleri) yerImleri << y.anahtar;
    for (const Isaret& i : p.vurguIsaretleri) vurgu << i.anahtar;
    QJsonObject vurgular;
    for (int i = 0; i < bolumSayisi; ++i)
        if (const QList<VurguAraligi> v = p.vurgular(i); !v.isEmpty()) vurgular[QString::number(i)] = vurgularJson(v);
    return QJsonObject{{u"bolumler"_s, bolumler}, {u"yerImleri"_s, yerImleri}, {u"vurguIsaretleri"_s, vurgu},
        {u"vurgular"_s, vurgular}};
}

inline QJsonObject haritaJson(const QHash<QString, QString>& h)
{
    QJsonObject o;
    for (auto it = h.begin(); it != h.end(); ++it) o[it.key()] = it.value();
    return o;
}

// Sahte sayfanın durumu: düz blok listesi (derinlik sırasıyla, `indent` ağacı verir), özellikler ve sayaçlar. Yeni blok
// kimliği "b<sayac+1>", etag "e<surum>" (SahteSayfa.h).
inline QJsonObject sayfaDurumu(SahteSayfa& s)
{
    QJsonArray bloklar;
    std::function<void(const QString&, int)> gez = [&](const QString& id, int girinti) {
        QJsonObject o = s.d[id].alan;
        o[u"id"_s] = id;
        o[u"indent"_s] = girinti;
        bloklar.append(o);
        for (const QString& c : s.d[id].cocuk) gez(c, girinti + 1);
    };
    for (const QString& id : s.kok) gez(id, 0);
    QJsonObject o{{u"bloklar"_s, bloklar}, {u"ozellikler"_s, s.ozellikler}, {u"sayac"_s, s.sayac}, {u"surum"_s, s.surum}};
    if (s.degisme > 0) o[u"degisme"_s] = s.degisme;
    if (s.arsiv) o[u"arsiv"_s] = true;
    if (s.arsivGecikir) o[u"arsivGecikir"_s] = true;
    if (s.etagsiz) o[u"etagsiz"_s] = true;
    if (s.motorBicimi) o[u"motorBicimi"_s] = true;
    if (s.secimler != SahteSayfa().secimler) {   // kullanıcı seçenek silmiş: yalnız öntanımlıdan farklıysa
        QJsonObject secimler;
        for (auto it = s.secimler.cbegin(); it != s.secimler.cend(); ++it) secimler[it.key()] = QJsonArray::fromStringList(it.value());
        o[u"secimler"_s] = secimler;
    }
    if (!s.kanonikKurallari.isEmpty()) o[u"kanonik"_s] = QJsonArray::fromStringList(s.kanonikKurallari);
    return o;
}

// Bu çağrıda düşecek işlemler, çağrının kendi sayacıyla (1'den): {"ekle": n, "ekleTuru", "yama": n, "okuma": n,
// "yanitKaybi": true, "kosullu": {"sira": n, "tur"}}.
inline QJsonObject kesintiJson(const SahteSayfa& s)
{
    QJsonObject o;
    if (s.ekleHatasi > s.eklemeSayisi) {
        o[u"ekle"_s] = s.ekleHatasi - s.eklemeSayisi;
        static const char* t[] = {"dusur", "yanitKayip", "eksikKimlik", "reddet"};
        o[u"ekleTuru"_s] = QString::fromLatin1(t[int(s.ekleKesintisi)]);
    }
    if (s.yamaHatasi > s.yamaSayisi) o[u"yama"_s] = s.yamaHatasi - s.yamaSayisi;
    if (s.okumaHatasi > s.okumaSayisi) o[u"okuma"_s] = s.okumaHatasi - s.okumaSayisi;
    if (s.yanitKaybi) o[u"yanitKaybi"_s] = true;
    if (s.kosulluKesinti != SahteSayfa::KosulluKesinti::Yok && s.kosulluKesintiSirasi > s.kosulluSayisi) {
        static const char* t[] = {"", "etag", "yama", "yanit"};
        o[u"kosullu"_s] = QJsonObject{{u"sira"_s, s.kosulluKesintiSirasi - s.kosulluSayisi},
            {u"tur"_s, QString::fromLatin1(t[int(s.kosulluKesinti)])}};
    }
    return o;
}
// Motorun kanonikleştirmesi, adlandırılmış kurallarla (fikstürde sayfa.kanonik: [ad…], verilen sırayla uygulanır; yazılan
// her metne, okunanı değiştirerek): "kalin": `**x**` → `<b>x</b>` (x boş olmayan en kısa eşleşme, satır sonu içermez);
// "gri888": `<font color="grey">` → `<font color="#888">`.
inline void kanonikKur(SahteSayfa& s, const QStringList& kurallar)
{
    for (const QString& k : kurallar)
        if (k != u"kalin"_s && k != u"gri888"_s) qFatal("kanonikKur: bilinmeyen kural %s", qPrintable(k));
    s.kanonikKurallari = kurallar;
    s.kanonik = [kurallar](const QString& t) {
        static const QRegularExpression kalin(u"\\*\\*(.+?)\\*\\*"_s);
        QString x = t;
        for (const QString& k : kurallar) {
            if (k == u"kalin"_s) x.replace(kalin, u"<b>\\1</b>"_s);
            else x.replace(u"<font color=\"grey\">"_s, u"<font color=\"#888\">"_s);
        }
        return x;
    };
}

inline bool tasinamaz(const SahteSayfa& s)
{
    return (bool(s.kanonik) && s.kanonikKurallari.isEmpty()) || bool(s.reddet) || bool(s.yamaOncesi) ||
        bool(s.kosulluOncesi);
}

// Kaydı sınamalarda okunur tek JSON nesnesi (EslemeKaydi::yaz).
inline QJsonObject kayitJson(const EslemeKaydi& k) { return QJsonDocument::fromJson(k.yaz().toUtf8()).object(); }

inline QJsonObject parcalarJsonu(const QMap<QString, QString>& p)
{
    QJsonObject o;
    for (auto it = p.begin(); it != p.end(); ++it) o[it.key()] = it.value();
    return o;
}

// ================================================================================================= çeviri ve plan
// Sınamalar çekirdeği bu sarmalayıcılarla çağırır (kayitli::planla …): kayıtçı açıkken her çağrı bir örnek olur.

namespace kayitli {

inline QJsonArray cevir(const Bolum& bolum, const CeviriAyari& ayar, int girinti)
{
    if (!kayitci) return bolumBloklari(bolum, ayar, girinti);
    QJsonObject kelimeler;
    CeviriAyari a = ayar;
    if (ayar.kelimeNesnesi)
        a.kelimeNesnesi = [&](const QString& katli) {
            const QString n = ayar.kelimeNesnesi(katli);
            kelimeler[katli] = n;
            return n;
        };
    const QJsonArray bloklar = bolumBloklari(bolum, a, girinti);
    const QJsonObject bolumGirdisi = bolumJson(bolum);
    QJsonObject cikti;
    if (sikiJson(bloklar).size() <= 24 * 1024 && !bolumGirdisi.contains(u"kulliyat"_s)) {
        cikti[u"bloklar"_s] = bloklar;
    } else {   // uzun ya da külliyattan (metni depoya girmez) çıktı: blok başına sıkı JSON'un SHA-256'sı
        QJsonArray ozetler;
        for (const QJsonValue& v : bloklar)
            ozetler << QString::fromLatin1(QCryptographicHash::hash(sikiJson(v.toObject()), QCryptographicHash::Sha256).toHex());
        cikti = QJsonObject{{u"blokSayisi"_s, bloklar.size()}, {u"ozetler"_s, ozetler}};
    }
    QJsonObject girdi{{u"islem"_s, u"bolumBloklari"_s}, {u"bolum"_s, bolumGirdisi}, {u"girinti"_s, girinti},
        {u"vurgular"_s, vurgularJson(ayar.vurgular)}};
    if (ayar.kelimeNesnesi) girdi[u"kelimeler"_s] = kelimeler;
    kaydet(u"cevirici"_s, girdi, cikti);
    return bloklar;
}
inline QString kacis(const QString& metin)
{
    const QString c = anytype::kacis(metin);
    kaydet(u"cevirici"_s, {{u"islem"_s, u"kacis"_s}, {u"metin"_s, metin}}, {{u"sonuc"_s, c}});
    return c;
}
inline QString anytypeRengi(const QString& renk)
{
    const QString c = anytype::anytypeRengi(renk);
    kaydet(u"cevirici"_s, {{u"islem"_s, u"anytypeRengi"_s}, {u"renk"_s, renk}}, {{u"sonuc"_s, c}});
    return c;
}

inline KitapSayfasiPlani planla(const KitapBilgisi& kitap, const QList<Bolum>& bolumler, const QSet<int>& okunan,
    const QList<Isaret>& isaretler, const QList<YerImi>& yerImleri)
{
    const KitapSayfasiPlani p = anytype::planla(kitap, bolumler, okunan, isaretler, yerImleri);
    if (kayitci)
        kaydet(u"plan"_s,
            {{u"islem"_s, u"planla"_s}, {u"kitap"_s, kitapJson(kitap)}, {u"bolumler"_s, bolumlerJson(bolumler)},
                {u"okunan"_s, siraliDizi(okunan)}, {u"isaretler"_s, isaretlerJson(isaretler)},
                {u"yerImleri"_s, yerImleriJson(yerImleri)}},
            planJson(p, int(bolumler.size())));
    return p;
}
inline int cumleSonu(const Bolum& bolum, int ofset)
{
    const int c = anytype::cumleSonu(bolum, ofset);
    if (kayitci)
        kaydet(u"plan"_s, {{u"islem"_s, u"cumleSonu"_s}, {u"bolum"_s, bolumJson(bolum)}, {u"ofset"_s, ofset}},
            {{u"sonuc"_s, c}});
    return c;
}
inline NotSayfasi notSayfasi(const Bolum& bolum, int ofset)
{
    const NotSayfasi c = anytype::notSayfasi(bolum, ofset);
    if (kayitci)
        kaydet(u"plan"_s, {{u"islem"_s, u"notSayfasi"_s}, {u"bolum"_s, bolumJson(bolum)}, {u"ofset"_s, ofset}},
            {{u"sonuc"_s, QJsonArray{c.bas, c.son}}});
    return c;
}
inline NotSayfasi notSayfasi(const Bolum& bolum, const Isaret& isaret)
{
    const NotSayfasi c = anytype::notSayfasi(bolum, isaret);
    if (kayitci)
        kaydet(u"plan"_s,
            {{u"islem"_s, u"notSayfasiIsaret"_s}, {u"bolum"_s, bolumJson(bolum)}, {u"isaret"_s, isaretJson(isaret)}},
            {{u"sonuc"_s, QJsonArray{c.bas, c.son}}});
    return c;
}
inline NotNoktasi notNoktasi(const Isaret& isaret, const Bolum& bolum)
{
    const NotNoktasi c = anytype::notNoktasi(isaret, bolum);
    if (kayitci)
        kaydet(u"plan"_s,
            {{u"islem"_s, u"notNoktasi"_s}, {u"bolum"_s, bolumJson(bolum)}, {u"isaret"_s, isaretJson(isaret)}},
            {{u"anahtar"_s, c.anahtar}, {u"bolum"_s, c.bolum}, {u"ofset"_s, c.ofset}});
    return c;
}
inline QString kesilmisAlinti(const QString& soz)
{
    const QString c = anytype::kesilmisAlinti(soz);
    kaydet(u"plan"_s, {{u"islem"_s, u"kesilmisAlinti"_s}, {u"soz"_s, soz}}, {{u"sonuc"_s, c}});
    return c;
}

// Vurgu renkleri ve not sırası (§7.10; Görev 9b): vurgu-sirasi.json (app/src/test/resources/anytype/).
inline int siradakiRenkYuvasi(const QList<Isaret>& sayfaVurgulari)
{
    const int c = kelam::siradakiRenkYuvasi(sayfaVurgulari);
    kaydet(u"vurgu-sirasi"_s, {{u"islem"_s, u"siradakiRenkYuvasi"_s}, {u"isaretler"_s, isaretlerJson(sayfaVurgulari)}},
        {{u"yuva"_s, c}});
    return c;
}
inline int vurguRenkYuvasi(const Bolum& bolum, const QList<Isaret>& bolumIsaretleri, int bas)
{
    const int c = anytype::vurguRenkYuvasi(bolum, bolumIsaretleri, bas);
    const NotSayfasi s = anytype::notSayfasi(bolum, bas);
    kaydet(u"vurgu-sirasi"_s,
        {{u"islem"_s, u"vurguRenkYuvasi"_s}, {u"bolum"_s, bolumJson(bolum)}, {u"isaretler"_s, isaretlerJson(bolumIsaretleri)},
            {u"bas"_s, bas}},
        {{u"yuva"_s, c}, {u"sayfa"_s, QJsonArray{s.bas, s.son}}});
    return c;
}
inline QStringList sayfaNotSirasi(const QList<Isaret>& isaretler)
{
    const QStringList c = kelam::sayfaNotSirasi(isaretler);
    kaydet(u"vurgu-sirasi"_s, {{u"islem"_s, u"sayfaNotSirasi"_s}, {u"isaretler"_s, isaretlerJson(isaretler)}},
        {{u"sira"_s, QJsonArray::fromStringList(c)}});
    return c;
}

}  // namespace kayitli

// ================================================================================================= sayfa (tst_anytype_sayfa)

// ---- Sentetik kitap ----
inline const QString KITAP = u"deneme:kitap"_s;

inline Bolum bolumYap(int sira, const QStringList& paragraflar, int sayfaNo, const QStringList& dipnotlar = {})
{
    Bolum b;
    b.sira = sira;
    b.baslik = u"%1. Bölüm"_s.arg(sira + 1);
    Sayfa s;
    s.no = sayfaNo;
    auto blok = [&](const QString& m) {
        if (!b.metin.isEmpty()) b.metin += u"\n"_s;   // bloklar arası boşluk (hiçbir parçaya ait değil)
        Blok bl;
        Parca p;
        p.bas = int(b.metin.size());
        p.metin = m;
        b.metin += m;
        bl.parcalar << p;
        return bl;
    };
    for (const QString& m : paragraflar) s.bloklar << blok(m);
    for (const QString& m : dipnotlar) {
        Blok bl = blok(m);
        bl.tur = BlokTuru::Dipnot;
        s.dipnotlar << bl;
    }
    b.sayfalar = {s};
    return b;
}

// Her paragrafı (ya da `n` paragrafı) ayrı basılı sayfada olan bölüm; not, sayfasının sonunda böler (P29).
inline Bolum sayfalaraBol(Bolum b, int n = 1)
{
    QList<Sayfa> l;
    const Sayfa eski = b.sayfalar[0];
    for (qsizetype i = 0; i < eski.bloklar.size(); i += n) {
        Sayfa s;
        s.no = *eski.no + int(i / n);
        s.bloklar = eski.bloklar.mid(i, n);
        l << s;
    }
    l.last().dipnotlar = eski.dipnotlar;
    b.sayfalar = l;
    return b;
}

struct Kurulum {
    KitapBilgisi kitap;
    QList<Bolum> bolumler;
    QSet<int> okunan;
    QList<Isaret> isaretler;
    QList<YerImi> yerImleri;
    QString yazar = u"Yazar Adı"_s;
    // Okuma günlüğü ve özelliklerin verisi (Aşama 3 Görev 5; SayfaYazici::KitapVerisi'nin okuma alanları). Boşsa içerikte
    // `okuma` yoktur (Aşama 1/2 yolu): günlüğe ve yeni özelliklere dokunulmaz.
    struct Okuma {
        GunlukKatkilari yerelKatkilar;
        QList<OkunanBolumKaydi> okunanKayitlari;
        double ilerleme = 0;
        qint64 sonOkuma = 0;
        bool favori = false;
        int kelimeSayisi = 0;
        bool durumYazilir = true;
        QByteArray dilimAdi = "Europe/Istanbul";
    };
    std::optional<Okuma> okuma;

    Kurulum()
    {
        kitap.kimlik = KITAP;
        kitap.baslik = u"Deneme Kitabı"_s;
        bolumler << sayfalaraBol(bolumYap(0, {u"Alfa bir."_s, u"Alfa iki."_s, u"Alfa üç."_s, u"Beta bir."_s}, 1))
                 << bolumYap(1, {u"Gama bir."_s, u"Delta bir."_s}, 5) << bolumYap(2, {u"Epsilon bir."_s}, 6)
                 << bolumYap(3, {u"Zeta bir. Zeta iki."_s}, 7);
        okunan = {0, 1, 3};
        notEkle(u"n1"_s, 0, u"Alfa iki."_s, u"Birinci not"_s, 100);
        YerImi y;
        y.anahtar = u"y1"_s;
        y.kitap = KITAP;
        y.bolum = 1;
        y.konum = YerImi::karakterKonumu(0);
        yerImleri << y;
    }

    void notEkle(const QString& anahtar, int bolum, const QString& secili, const QString& metin, qint64 zaman)
    {
        Isaret i;
        i.anahtar = anahtar;
        i.kitap = KITAP;
        i.bolum = bolum;
        i.bas = int(bolumler[bolum].metin.indexOf(secili));
        i.son = i.bas + int(secili.size());
        i.secili = secili;
        i.notMetni = metin;
        i.renk = QString();   // renksiz: kitap metninde arka plan işareti yok (vurgu ayrıca sınanır)
        i.olusturma = i.guncelleme = zaman;
        isaretler << i;
    }

    KitapSayfasiPlani plan() const { return anytype::planla(kitap, bolumler, okunan, isaretler, yerImleri); }

    // Okuma verisiyle KitapVerisi (SayfaYazici::kitapOkumasi'nın girdisi); kelimeVerisiYok kelime ayarından (KelimeAyari::yok).
    SayfaYazici::KitapVerisi okumaVerisi(bool kelimeVerisiYok) const
    {
        SayfaYazici::KitapVerisi v;
        v.kitap = kitap;
        v.bolumler = bolumler;
        v.isaretler = isaretler;
        v.yerImleri = yerImleri;
        v.yerelKatkilar = okuma->yerelKatkilar;
        v.okunanKayitlari = okuma->okunanKayitlari;
        v.durum.kimlik = kitap.kimlik;
        v.durum.ilerleme = okuma->ilerleme;
        v.durum.sonOkuma = okuma->sonOkuma;
        v.durum.favori = okuma->favori;
        v.kelimeSayisi = okuma->kelimeSayisi;
        v.kelimeVerisiYok = kelimeVerisiYok;
        v.durumYazilir = okuma->durumYazilir;
        return v;
    }

    IcerikKaynagi icerik(bool kelimeVerisiYok = false) const
    {
        IcerikKaynagi k;
        if (okuma)
            k.okuma = [this, kelimeVerisiYok](const EslemeKaydi& kayit) {
                return SayfaYazici::kitapOkumasi(okumaVerisi(kelimeVerisiYok), kayit, QTimeZone(okuma->dilimAdi));
            };
        k.bolum = [this](int i) -> const Bolum* { return i >= 0 && i < bolumler.size() ? &bolumler[i] : nullptr; };
        k.notIcerigi = [this](const QString& a) -> std::optional<NotIcerigi> {
            for (const Isaret& i : isaretler)
                if (i.anahtar == a)
                    return NotIcerigi{NotBloklari::duzMetinden(i.notMetni), u"0000000000100-0000-c"_s};
            return std::nullopt;
        };
        if (!yazar.isEmpty()) k.ozellikler[SayfaYazici::OZELLIK_YAZAR] = yazar;
        k.simdi = 1000;
        return k;
    }
};

inline QJsonObject gunlukKatkilariJson(const GunlukKatkilari& k);

// Kurulumun girdisi: kitap, bölümler, okunanlar, işaretler, yer imleri ve içerik kaynağı (icerik() ile aynı). Okuma verisi
// varsa "okuma" (yoksa alan yok: eski örnekler bayt bayt aynı).
inline QJsonObject kurulumJson(const Kurulum& k)
{
    const IcerikKaynagi ic = k.icerik();
    QJsonObject notlar;
    for (const Isaret& i : k.isaretler)
        if (const auto n = ic.notIcerigi(i.anahtar))
            notlar[i.anahtar] = QJsonObject{{u"bloklar"_s, n->bloklar}, {u"hlc"_s, n->hlc}};
    QJsonObject o{{u"kitap"_s, kitapJson(k.kitap)}, {u"bolumler"_s, bolumlerJson(k.bolumler)},
        {u"okunan"_s, siraliDizi(k.okunan)}, {u"isaretler"_s, isaretlerJson(k.isaretler)},
        {u"yerImleri"_s, yerImleriJson(k.yerImleri)},
        {u"icerik"_s, QJsonObject{{u"notlar"_s, notlar}, {u"ozellikler"_s, ic.ozellikler}, {u"simdi"_s, ic.simdi}}}};
    if (k.okuma) {
        QJsonArray okunan;
        for (const OkunanBolumKaydi& x : k.okuma->okunanKayitlari)
            okunan << QJsonObject{{u"bolum"_s, x.bolum}, {u"ilk"_s, x.ilk}, {u"son"_s, x.son}};
        o[u"okuma"_s] = QJsonObject{{u"yerelKatkilar"_s, gunlukKatkilariJson(k.okuma->yerelKatkilar)},
            {u"okunanKayitlari"_s, okunan}, {u"ilerleme"_s, k.okuma->ilerleme}, {u"sonOkuma"_s, k.okuma->sonOkuma},
            {u"favori"_s, k.okuma->favori}, {u"kelimeSayisi"_s, k.okuma->kelimeSayisi},
            {u"durumYazilir"_s, k.okuma->durumYazilir}, {u"dilim"_s, QString::fromLatin1(k.okuma->dilimAdi)}};
    }
    return o;
}

// Kurulumun planıyla sayfayı yazar (SayfaYazici::sayfayiYaz, defterli). yazilmisOkunur: plan sayfanın kaydı okunduktan
// sonra okunan ∪ sayfada metni olan bölümlerle kurulur (servisin yolu, D11); değilse okunanlarla.
// Kayıtçı açıkken örnek (sayfa.json): girdi {sayfa, kesinti, defter, kitap, butce?, yazimIzni, yazilmisOkunur};
// çıktı {donus, hata, devamVar, yeniSurum, cagrilar, sayfa, defter}.
inline bool yaz(SahteSayfa& s, const Kurulum& k, QString* hataCikti = nullptr, std::function<bool()> izin = {},
    int butce = INT_MAX, bool* devam = nullptr, bool yazilmisOkunur = false)
{
    QString hata;
    SayfaYazici::YerelDefter d = defteri(s);
    // Verilen yazım izni işlevi çağrı ortasında değişebilir (kapı iş ortasında kapanır): veriyle anlatılamaz.
    const bool kaydet_ = kayitci && !tasinamaz(s) && !izin;
    if (kayitci && !kaydet_) atla(u"sayfa"_s);
    QJsonObject girdi;
    if (kaydet_) {
        girdi = QJsonObject{{u"sayfa"_s, sayfaDurumu(s)}, {u"kesinti"_s, kesintiJson(s)},
            {u"defter"_s, haritaJson(s.defter)}, {u"kitap"_s, kurulumJson(k)},
            {u"yazimIzni"_s, true}, {u"yazilmisOkunur"_s, yazilmisOkunur}};
        if (butce != INT_MAX) girdi[u"butce"_s] = butce;
        s.cagrilar = QJsonArray();
        s.cagrilariKaydet = true;
    }
    bool devamVar = false, yeniSurum = false;
    const auto izinli = izin ? izin : [] { return true; };
    const bool tamam = yazilmisOkunur
        ? SayfaYazici::sayfayiYaz(s,
              SayfaYazici::PlanKurucu([&k](const EslemeKaydi& kayit) {
                  return anytype::planla(k.kitap, k.bolumler, SayfaYazici::okunmusBolumler(k.okunan, kayit), k.isaretler,
                      k.yerImleri);
              }),
              k.icerik(), izinli, &hata, butce, &devamVar, &d, &yeniSurum)
        : SayfaYazici::sayfayiYaz(s, k.plan(), k.icerik(), izinli, &hata, butce, &devamVar, &d, &yeniSurum);
    if (kaydet_) {
        s.cagrilariKaydet = false;
        kaydet(u"sayfa"_s, girdi,
            {{u"donus"_s, tamam}, {u"hata"_s, hata}, {u"devamVar"_s, devamVar}, {u"yeniSurum"_s, yeniSurum},
                {u"cagrilar"_s, s.cagrilar}, {u"sayfa"_s, sayfaDurumu(s)}, {u"defter"_s, haritaJson(s.defter)}});
    }
    if (devam) *devam = devamVar;
    if (!tamam && !hataCikti) qWarning() << "sayfayiYaz:" << hata;
    if (hataCikti) *hataCikti = hata;
    return tamam;
}

// ================================================================================================= not (tst_anytype_not)

constexpr qint64 T0 = 1765000000000;
constexpr qint64 SAAT = 3600 * 1000;
inline const QString CIHAZ = u"buCihaz"_s;
inline const QString N1 = u"n1"_s;

inline QJsonObject blok(const QString& tur, const QString& metin, QJsonObject ek = {})
{
    ek[u"type"_s] = tur;
    ek[u"text"_s] = metin;
    return ek;
}
inline QJsonObject par(const QString& metin) { return blok(u"paragraph"_s, metin); }

// Bir bölüm toggle'ı + notlar; kayıt, sayfa ve Depo birbirini tutar (son eşitleme T0'da).
struct Ortam {
    QTemporaryDir dizin;
    Depo depo{dizin.filePath(u"kelam.sqlite"_s)};
    qint64 saat = T0;
    Hlc hlc{CIHAZ, [this] { return saat; }};
    SahteSayfa s;
    EslemeKaydi kayit;
    NotEsitleyici::Sonuc sonuc;
    QString hata;
    bool izin = true;
    // A2-37: kapı kapalıyken (izin false) tarama Okur'a inenleri yerelde uygular; saklanan: Okur'un çakışan sürümleri.
    bool yerelSurer = false;
    struct Saklanan {
        QString anahtar, ad;
        qint64 zaman = 0;
        QJsonArray bloklar;
    };
    QList<Saklanan> saklananlar;

    Ortam()
    {
        if (!depo.ac()) qFatal("depo açılamadı");
        kayit.bolumler << EslemeKaydi::Bolum();
        kayit.bolumler[0].k = u"0.0-0.9"_s;
        kayit.bolumler[0].toggle = ekle(blok(u"toggle"_s, u"Bölüm"_s));
        s.degisme = T0;
    }
    QString ekle(const QJsonObject& b, const QJsonObject& hedef = {})
    {
        QString e, h;
        int k = 0;
        QStringList id;
        s.hedef(hedef, &e, &k, &h);
        s.ekle(e, k, QJsonArray{b}, &id, &h);
        ++s.surum;
        return id.value(0);
    }
    QHash<QString, QString> renkler;   // notun vurgu rengi (yoksa vurgusuz; Görev 9b)
    void belgeYaz(const QString& n, const QString& metin, const QString& damga)
    {
        Isaret i;
        i.anahtar = n;
        i.kitap = u"k"_s;
        i.secili = u"alıntı"_s;
        i.notMetni = metin;
        i.renk = renkler.value(n);
        i.olusturma = T0;
        depo.yerelYaz(isaret_ns::NOT, n, i.belge(), damga);
    }
    QStringList notKur(const QString& n, const QJsonArray& bloklar)
    {
        EslemeKaydi::Not k;
        for (const QJsonValue& v : bloklar) k.bloklar << ekle(v.toObject());
        k.ozet = NotBloklari::ozet(bloklar);
        k.hlc = hlc.damga();
        k.zaman = saat;
        k.kendi = k.bloklar;
        kayit.notlar.insert(n, k);
        kayit.bolumler[0].notlar << n;
        belgeYaz(n, NotBloklari::duzMetin(bloklar), k.hlc);
        kayitKoy();
        return k.bloklar;
    }
    void kayitKoy()
    {
        const auto p = kayit.parcalar();
        for (auto it = p.begin(); it != p.end(); ++it) s.ozellikler[it.key()] = it.value();
    }
    // Son eşitlemenin gördüğü komşular kayda girer. Çağrılmazsa kayıt eski biçimdedir (komşu bilinmiyor).
    void komsulariOgren()
    {
        for (auto& n : kayit.notlar) {
            const qsizetype a = s.kok.indexOf(n.bloklar.first()), z = s.kok.indexOf(n.bloklar.last());
            n.komsu = {s.kok.value(a - 1), s.kok.value(z + 1)};
        }
        kayitKoy();
    }
    // Kullanıcı Okur'da (bu cihazda ya da `cihaz`da) notun metnini `t` anında değiştirir.
    QString okurdaYaz(const QString& n, const QString& metin, qint64 t, const QString& cihaz = CIHAZ)
    {
        const QString damga = Hlc::bicim(t, 0, cihaz);
        belgeYaz(n, metin, damga);
        hlc.gozlem(damga);
        return damga;
    }
    void anytypetaYaz(const QString& id, const QJsonObject& set, qint64 t)
    {
        QString h;
        if (!s.islemUygula(QJsonObject{{u"op"_s, u"update_block"_s}, {u"id"_s, id}, {u"set"_s, set}}, &h)) qFatal("%s", qPrintable(h));
        ++s.surum;
        s.degisme = t;
    }
    void anytypetaSil(const QString& id, qint64 t)
    {
        s.altAgaciSil(id);
        s.kok.removeAll(id);
        ++s.surum;
        s.degisme = t;
    }
    // Kayıtçı açıkken örnek (not_esitle.json): girdi {sayfa, kesinti, defter, notlar, hlcSon, cihaz, cihazAdi, saat,
    // yazimIzni, duzenleme?}; çıktı {donus, hata, cagrilar, sayfa, defter, notlar, hlcSon, anytypeYazdi, sonuc}. Yerel kipte
    // (A2-37) ayrıca girdi yerelSurer, çıktı oncekiSakla ve sonuc.kayitBekliyor; adı "yerel kip · " ile başlar ve kendi
    // sırasıyla sayılır (öbür örneklerin adı kaymaz).
    bool esitle(const std::optional<NotEsitleyici::Duzenleme>& d = {})
    {
        NotEsitleyici::Baglam b = NotEsitleyici::depoBaglami(depo, hlc);
        b.yazimIzni = [this] { return izin; };
        b.yerelSurebilir = [this] { return yerelSurer; };
        b.oncekiSakla = [this](const QString& n, const QString& ad, qint64 zaman, const QJsonArray& bloklar) {
            saklananlar << Saklanan{n, ad, zaman, bloklar};
        };
        b.saat = [this] { return saat; };
        b.cihazAdi = u"masa_ustu"_s;
        b.defter = defteri(s);
        hata.clear();
        const bool kaydet_ = kayitci && !tasinamaz(s);
        if (kayitci && !kaydet_) atla(u"not_esitle"_s);
        if (!kaydet_) return NotEsitleyici(b).esitle(s, d, &sonuc, &hata);
        QJsonObject girdi{{u"sayfa"_s, sayfaDurumu(s)}, {u"kesinti"_s, kesintiJson(s)}, {u"defter"_s, haritaJson(s.defter)},
            {u"notlar"_s, notlarJson()}, {u"hlcSon"_s, hlc.son()}, {u"cihaz"_s, b.cihaz}, {u"cihazAdi"_s, b.cihazAdi},
            {u"saat"_s, saat}, {u"yazimIzni"_s, izin}};
        if (d) girdi[u"duzenleme"_s] = duzenlemeJson(*d);
        if (yerelSurer) girdi[u"yerelSurer"_s] = true;
        const qsizetype oncekiSaklanan = saklananlar.size();
        QJsonArray yazdi;
        const auto asil = b.anytypeYazdi;
        b.anytypeYazdi = [&](const QString& a, const QString& h, qint64 z) {
            yazdi << QJsonObject{{u"anahtar"_s, a}, {u"hlc"_s, h}, {u"zaman"_s, z}};
            asil(a, h, z);
        };
        s.cagrilar = QJsonArray();
        s.cagrilariKaydet = true;
        const bool tamam = NotEsitleyici(b).esitle(s, d, &sonuc, &hata);
        s.cagrilariKaydet = false;
        QJsonObject sonucu = sonucJson(sonuc);
        QJsonObject cikti{{u"donus"_s, tamam}, {u"hata"_s, hata}, {u"cagrilar"_s, s.cagrilar}, {u"sayfa"_s, sayfaDurumu(s)},
            {u"defter"_s, haritaJson(s.defter)}, {u"notlar"_s, notlarJson()}, {u"hlcSon"_s, hlc.son()},
            {u"anytypeYazdi"_s, yazdi}};
        QString ad;
        if (yerelSurer) {
            sonucu[u"kayitBekliyor"_s] = sonuc.kayitBekliyor;
            QJsonArray saklanan;
            for (const Saklanan& x : saklananlar.mid(oncekiSaklanan))
                saklanan << QJsonObject{{u"anahtar"_s, x.anahtar}, {u"ad"_s, x.ad}, {u"zaman"_s, x.zaman},
                    {u"bloklar"_s, x.bloklar}};
            cikti[u"oncekiSakla"_s] = saklanan;
            ad = u"yerel kip · %1/%2"_s.arg(kayitci->sinif, QString::fromUtf8(QTest::currentTestFunction()));
            ad += u" #%1"_s.arg(++kayitci->sayac[u"not_esitle\x1fyerel kip\x1f"_s + ad]);
        }
        cikti[u"sonuc"_s] = sonucu;
        kaydet(u"not_esitle"_s, girdi, cikti, ad);
        return tamam;
    }
    // Okur'daki `not` kayıtları: anahtar → {hlc, silindi, belge (eşitleme belgesi; silinmişse null)}.
    QJsonObject notlarJson() const
    {
        QJsonObject o;
        for (const Kayit& k : depo.kayitlar(isaret_ns::NOT))
            o[k.key] = QJsonObject{{u"hlc"_s, k.hlc}, {u"silindi"_s, k.silindi},
                {u"belge"_s, k.doc ? QJsonValue(*k.doc) : QJsonValue()}};
        return o;
    }
    static QJsonObject duzenlemeJson(const NotEsitleyici::Duzenleme& d)
    {
        QJsonArray oncekiler;
        for (const NotEsitleyici::OncekiSurum& o : d.oncekiler)
            oncekiler << QJsonObject{{u"ad"_s, o.ad}, {u"zaman"_s, o.zaman}, {u"bloklar"_s, o.bloklar}};
        return QJsonObject{{u"anahtar"_s, d.anahtar}, {u"metin"_s, d.metin ? QJsonValue(*d.metin) : QJsonValue()},
            {u"oncekiler"_s, oncekiler}};
    }
    static QJsonObject sonucJson(const NotEsitleyici::Sonuc& s)
    {
        QJsonObject metinler, surumler;
        for (auto it = s.metinler.begin(); it != s.metinler.end(); ++it)
            metinler[it.key()] = it.value() ? QJsonValue(*it.value()) : QJsonValue();
        for (auto it = s.surumler.begin(); it != s.surumler.end(); ++it) {
            QJsonArray l;
            for (const NotEsitleyici::SurumBlogu& b : it.value())
                l << QJsonObject{{u"baslik"_s, b.baslik}, {u"metin"_s, b.metin}};
            surumler[it.key()] = l;
        }
        return QJsonObject{{u"degisen"_s, QJsonArray::fromStringList(s.degisen)}, {u"sayfaYaz"_s, s.sayfaYaz},
            {u"devamVar"_s, s.devamVar}, {u"sayfadaYok"_s, s.sayfadaYok}, {u"yeniSurum"_s, s.yeniSurum},
            {u"oncekilerEklendi"_s, s.oncekilerEklendi}, {u"silinenler"_s, QJsonArray::fromStringList(s.silinenler)},
            {u"metinler"_s, metinler}, {u"surumler"_s, surumler}, {u"sayfadakiler"_s, siraliDizi(s.sayfadakiler)}};
    }
    Kayit not_(const QString& n) const { return depo.kayit(isaret_ns::NOT, n).value_or(Kayit{}); }
    QString notMetni(const QString& n = N1) const
    {
        const Kayit k = not_(n);
        return k.doc ? k.doc->value(u"note"_s).toString() : u"<silinmiş>"_s;
    }
    int yazim() const { return s.yamaSayisi + s.eklemeSayisi; }
    QStringList govde()   // bölüm başı dışındaki bloklar
    {
        return s.duzen().mid(1);
    }
};

inline QString tarih(qint64 t)
{
    return QLocale(QLocale::Turkish, QLocale::Turkey).toString(QDateTime::fromMSecsSinceEpoch(t), u"dd MMM yyyy HH:mm"_s);
}
inline QString eskiBaslik(const QString& ad, qint64 t, const QString& baslik = u"Önceki sürüm"_s)
{
    return u"0|paragraph|<font color=\"grey\">%1 · %2 · %3</font>"_s.arg(baslik, ad, tarih(t));
}

// ================================================================================================= özet metinleri

// Özetlerin girdi metinleri: kodlamanın iki istemcide ayrılabileceği yerler (NBSP, U+200F, birleşen im, vekil çift…).
inline QList<std::pair<QString, QString>> ozetMetinleri()
{
    return {
        {u"boş"_s, QString()},
        {u"abc"_s, u"abc"_s},
        {u"Türkçe"_s, u"Düz satır: çğıöşü ÇĞİÖŞÜ"_s},
        {u"NBSP"_s, u"Risale\u00A0-i\u00A0Nur"_s},
        {u"U+200F"_s, u"\u200Fبِسْمِ اللّٰهِ\u200F sonra"_s},
        {u"birleşen im"_s, u"e\u0301 ve \u00E9 ayrı; i\u0307"_s},
        {u"vekil çift"_s, u"𝔸 😀 ❤️ 👨‍👩‍👧"_s},
        {u"Arapça"_s, u"اَلْحَمْدُ لِلّٰهِ رَبِّ الْعَالَم۪ينَ"_s},
        {u"kaçışlar"_s, u"**kalın** \\* <u>a</u> [x](y) `k` ~~z~~ &amp; a_b"_s},
        {u"satırlar"_s, u"  bir\n\n- iki \n# üç"_s},
        {u"sekme ve denetim"_s, u"a\tb\u0001c\u007Fd"_s},
        {u"uzun"_s, QString(u"Söz "_s).repeated(500)},
    };
}

// ================================================================================================= eşleme kaydı

// Bütün alanları dolu kayıt (tst_anytype_sayfa test_esleme_kaydi_gidis_donus ve kayit.json).
inline EslemeKaydi ornekKayit()
{
    EslemeKaydi k;
    k.yerImleri.baslik = u"a"_s;
    k.yerImleri.liste = u"b"_s;
    k.yerImleri.uretimOzet = {{u"a"_s, u"0123456789ab"_s}};
    EslemeKaydi::Bolum b;
    b.k = u"0.0-0.19"_s;
    b.toggle = u"t"_s;
    b.metin = {u"m1"_s, u"m2"_s};
    b.metinOzet = {{u"m1"_s, u"01234567"_s}, {u"t"_s, u"89abcdef"_s}};
    b.uretimOzet = {{u"t"_s, u"aaaaaaaaaaaa"_s}, {u"m2"_s, u"bbbbbbbbbbbb"_s}};
    b.notlar = {u"n1"_s};
    k.bolumler << b;
    k.notlar.insert(u"n1"_s, EslemeKaydi::Not{{u"x"_s}, u"ff"_s, 5, u"h"_s, u"01234567"_s, {u"önce"_s, QString()},
                                 {u"x"_s, u"z"_s}, {QString(), u"öte"_s}, {u"x"_s},
                                 {{u"s1"_s, u"01234567"_s}, {u"s2"_s, u"-"_s}}});   // sürüm blokları
    k.notlar.insert(u"n2"_s, EslemeKaydi::Not{{u"y"_s}, u"ff"_s, 5, u"h"_s});      // eski kayıt: "d" ve "k" yok
    k.ozellikler[u"okur_yazar"_s] = u"Y"_s;
    return k;
}

// Parçalara bölünen, birden çok bölümlü, bekleyen ("e") ve elle değişen özellikli ("el") kayıt.
inline EslemeKaydi buyukKayit()
{
    EslemeKaydi k = ornekKayit();
    for (int i = 1; i <= 6; ++i) {
        EslemeKaydi::Bolum b;
        b.k = u"%1.0-%1.%2"_s.arg(i).arg(i * 40);
        b.toggle = u"t%1"_s.arg(i);
        for (int j = 0; j < 3; ++j) {
            const QString m = u"m%1_%2"_s.arg(i).arg(j);
            b.metin << m;
            b.metinOzet.insert(m, EslemeKaydi::metinOzeti(m));
            b.uretimOzet.insert(m, EslemeKaydi::uretimOzeti(QJsonObject{{u"type"_s, u"paragraph"_s}, {u"text"_s, m}}));
        }
        b.notlar = {u"n%1"_s.arg(i + 10)};
        k.bolumler << b;
        k.notlar.insert(b.notlar[0], EslemeKaydi::Not{{u"x%1"_s.arg(i)}, u"0123456789abcdef"_s, 1765000000000 + i,
                                         Hlc::bicim(1765000000000 + i, 0, u"c"_s), u"89abcdef"_s, {u"?"_s, QString()}});
    }
    EslemeKaydi::Bolum o;
    o.k = u"u7-9"_s;
    o.toggle = u"g"_s;
    k.bolumler << o;
    EslemeKaydi::Bolum e;
    e.k = u"9.0-9.4"_s;
    e.toggle = u"te"_s;
    e.metin = {u"me"_s};
    k.eski << e;
    k.elle = {u"okur_yazar"_s};
    k.ozellikler[u"okur_kitap_kimligi"_s] = u"herkul:risale:sozler"_s;
    return k;
}

// coz()'un bozuk saydığı metinler (boş kayıt + bozuk), sürümü yeni olan ve boş metin ayrıca.
inline QStringList bozukKayitMetinleri()
{
    return {u"{bozuk"_s, u"[1,2]"_s, u"{\"s\":0}"_s, u"{\"b\":[]}"_s, u"\"metin\""_s, u"{\"s\":\"1\"}"_s};
}

// ================================================================================================= not blokları (tst_anytype_not)

struct GidisDonus { const char* ad; QString metin, tur, yazi; };
inline QList<GidisDonus> gidisDonusSatirlari()
{
    return {
        {"paragraf", u"Düz satır"_s, u"paragraph"_s, u"Düz satır"_s},
        {"baslik1", u"# Başlık"_s, u"heading_1"_s, u"Başlık"_s},
        {"baslik2", u"## Başlık"_s, u"heading_2"_s, u"Başlık"_s},
        {"baslik3", u"### Başlık"_s, u"heading_3"_s, u"Başlık"_s},
        {"madde", u"- madde"_s, u"bulleted_list_item"_s, u"madde"_s},
        {"numara", u"1. birinci"_s, u"numbered_list_item"_s, u"birinci"_s},
        {"alinti", u"> söz"_s, u"quote"_s, u"söz"_s},
        {"kutu", u"[ ] iş"_s, u"checkbox"_s, u"iş"_s},
        {"isaretli kutu", u"[x] iş"_s, u"checkbox"_s, u"iş"_s},
        {"kalin", u"bu **kalın** yazı"_s, u"paragraph"_s, u"bu **kalın** yazı"_s},
        {"italik", u"- bu *eğik* yazı"_s, u"bulleted_list_item"_s, u"bu *eğik* yazı"_s},
        {"kalin egik", u"***ikisi*** ve **dış *iç* dış**"_s, u"paragraph"_s, u"***ikisi*** ve **dış *iç* dış**"_s},
        {"onek degil", u"14. Söz"_s, u"paragraph"_s, u"14. Söz"_s},
        {"boslukla onek", u"  - x"_s, u"paragraph"_s, u"  - x"_s},
        {"kacisli onek", u"\\- eksi"_s, u"paragraph"_s, u"- eksi"_s},
        {"kacisli numara", u"1\\. Söz"_s, u"paragraph"_s, u"1. Söz"_s},
        {"alt cizgi", u"dosya_adi_x"_s, u"paragraph"_s, u"dosya\\_adi\\_x"_s},
        {"yildiz", u"2 * 3 = 6"_s, u"paragraph"_s, u"2 \\* 3 = 6"_s},
        {"essiz yildiz", u"**yarım"_s, u"paragraph"_s, u"\\*\\*yarım"_s},
        {"kacisli yildiz", u"\\*yazı\\*"_s, u"paragraph"_s, u"\\*yazı\\*"_s},
        {"etiket", u"<u>ham</u> [x](y) `k` ~~z~~"_s, u"paragraph"_s, u"\\<u>ham\\</u> \\[x\\](y) \\`k\\` \\~\\~z\\~\\~"_s},
        {"dort yildiz", u"a****b"_s, u"paragraph"_s, u"a\\*\\*\\*\\*b"_s},
        {"bos", QString(), u"paragraph"_s, QString()},
        {"bos baslik", u"# "_s, u"heading_1"_s, QString()},
    };
}

// Çok satırlı düzenleme metinleri (test_cok_satir_gidis_donus, test_html).
inline const QString COK_SATIRLI_NOT = u"# Ders\n\n- **bir**\n- iki\n[x] bitti\n> söz\n1. ilk\nson *satır*"_s;
inline const QString HTML_NOTU =
    u"## Baş <lık>\n**Kalın *iç*** & yazı\n- bir\n- iki\n\n1. ilk\n1. son\n> söz\n[ ] yap\n[x] bitti\n2 * 3"_s;

inline QList<std::pair<const char*, QJsonArray>> temsilEdilemeyenSatirlar()
{
    return {
        {"resim", QJsonArray{par(u"a"_s), QJsonObject{{u"type"_s, u"image"_s}}}},
        {"tablo", QJsonArray{QJsonObject{{u"type"_s, u"table"_s}}}},
        {"toggle", QJsonArray{blok(u"toggle"_s, u"a"_s)}},
        {"renkli yazi", QJsonArray{par(u"bir <font color=\"red\">iki</font>"_s)}},
        {"renkli blok", QJsonArray{blok(u"paragraph"_s, u"a"_s, {{u"color"_s, u"red"_s}})}},
        // Kullanıcının zemini (Okur'un vurgu zeminlerinden biri değil; onlar notu salt okunur yapmaz, Görev 9b).
        {"zemin", QJsonArray{blok(u"paragraph"_s, u"a"_s, {{u"background_color"_s, u"purple"_s}})}},
        {"baglanti", QJsonArray{par(u"[söz](https://example.org)"_s)}},
        {"alti cizili", QJsonArray{par(u"<u>a</u>"_s)}},
        {"ustu cizili", QJsonArray{par(u"~~a~~"_s)}},
        {"kod", QJsonArray{par(u"`a`"_s)}},
        {"blok ici satir", QJsonArray{par(u"a\nb"_s)}},
        {"ic ice", QJsonArray{par(u"a"_s), blok(u"bulleted_list_item"_s, u"b"_s, {{u"indent"_s, 1}})}},
    };
}

// (ad, taban, öteki/yerel, yeni/uzak, sonuç; "-": birleşmez)
struct EkSatiri { const char* ad; QString taban, a, b, sonuc; };
inline QList<EkSatiri> ekleriBirlestirSatirlari()   // taban, öteki, yeni
{
    return {
        {"iki ek", u"asıl"_s, u"asıl\n- **öteki**"_s, u"asıl\nbenim"_s, u"asıl\n- **öteki**\nbenim"_s},
        {"son satır uzadı", u"bir\niki"_s, u"bir\niki\nöteki"_s, u"bir\niki ve üç\ndört"_s, u"bir\niki ve üç\nöteki\ndört"_s},
        {"öteki araya ekledi", u"bir\niki"_s, u"bir\nara\niki"_s, u"bir\niki\nüç"_s, u"bir\nara\niki\nüç"_s},
        {"biçim durur", u"Ders\nbir"_s, u"# Ders\nbir\nöteki"_s, u"# Ders\nbir\n\n- benim"_s, u"# Ders\nbir\nöteki\n\n- benim"_s},
        {"ek zaten içinde", u"asıl"_s, u"asıl\nöteki\nbenim"_s, u"asıl\nbenim"_s, u"asıl\nöteki\nbenim"_s},
        {"yazarken süren", u"asıl\nbenim"_s, u"asıl\nöteki\nbenim"_s, u"asıl\nbenim sözüm"_s, u"asıl\nöteki\nbenim sözüm"_s},
        {"öteki değiştirdi", u"asıl"_s, u"başka"_s, u"asıl\nbenim"_s, u"-"_s},
        {"kullanıcı değiştirdi", u"asıl"_s, u"asıl\nöteki"_s, u"benim"_s, u"-"_s},
        {"kullanıcı başa yazdı", u"asıl"_s, u"asıl\nöteki"_s, u"benim\nasıl"_s, u"-"_s},
        {"kullanıcı sildi", u"bir\niki"_s, u"bir\niki\nöteki"_s, u"bir"_s, u"-"_s},
        {"kelimenin ortası", u"bir iki"_s, u"bir iki\nöteki"_s, u"bir ikisi"_s, u"bir ikisi\nöteki"_s},
    };
}
// Eşitlemede bekleyen yerel yazım + sonra gelen uzak düz metin (8c düzeltme turu 1): taban, yerel, uzak.
inline QList<EkSatiri> uzakEkiniEkleSatirlari()
{
    return {
        {"yerel içini düzeltti", u"bir\niki"_s, u"bir\nİKİ"_s, u"bir\niki\nüç"_s, u"bir\nİKİ\nüç"_s},
        {"yerelin biçimi durur", u"bir\niki"_s, u"**bir**\n- iki\n\n"_s, u"bir\niki\n2*3*4"_s, u"**bir**\n- iki\n2\\*3\\*4"_s},
        {"uzak eklemedi (renk)", u"bir"_s, u"BİR"_s, u"bir"_s, u"BİR"_s},
        {"ek zaten yerelde", u"bir"_s, u"bir\nüç"_s, u"bir\nüç"_s, u"bir\nüç"_s},
        {"uzak eski satırı değiştirdi", u"bir\niki"_s, u"bir\nİKİ"_s, u"bir\nikİ\nüç"_s, u"-"_s},
        {"uzak sildi", u"bir\niki"_s, u"bir\nİKİ"_s, u"bir"_s, u"-"_s},
        // 8c düzeltme turu 2 (Mi-1): son satırın uzatılması da ek sayılır (telefonda aynı satıra devam).
        {"uzak son satırı uzattı", u"bir\niki"_s, u"BİR\niki"_s, u"bir\niki ve üç"_s, u"BİR\niki ve üç"_s},
        {"uzak son satırı uzattı ve ekledi", u"bir\niki"_s, u"BİR\niki"_s, u"bir\niki ve\nüç"_s, u"BİR\niki ve\nüç"_s},
        {"uzattığı satırı yerel değiştirdi", u"bir\niki"_s, u"bir\nİKİ"_s, u"bir\niki ve üç"_s, u"-"_s},
    };
}
// Simetriği (8c düzeltme turu 2, Mi-1): yerel yalnız eklemiş, uzak eski satıra dokunmuş: taban, yerel, uzak.
inline QList<EkSatiri> yerelEkiniEkleSatirlari()
{
    return {
        {"uzak içini düzeltti", u"bir\niki"_s, u"bir\niki\nüç"_s, u"BİR\niki"_s, u"BİR\niki\nüç"_s},
        {"yerelin ekinin biçimi durur", u"bir\niki"_s, u"bir\niki\n- **üç**"_s, u"BİR\n2*3*4"_s, u"BİR\n2\\*3\\*4\n- **üç**"_s},
        {"yerel son satırı uzattı", u"bir\niki"_s, u"bir\niki ve üç"_s, u"BİR\niki"_s, u"BİR\niki ve üç"_s},
        {"uzattığı satırı uzak değiştirdi", u"bir\niki"_s, u"bir\niki ve üç"_s, u"bir\nİKİ"_s, u"-"_s},
        {"yerel eklemedi", u"bir\niki"_s, u"bir\niki"_s, u"BİR\niki"_s, u"BİR\niki"_s},
        {"yerel eski satırı değiştirdi", u"bir\niki"_s, u"BİR\niki\nüç"_s, u"bir\nİKİ"_s, u"-"_s},
    };
}
// Düz metin yardımcıları (duzMetinden, duzdenMetin, ayniMetin, kapsar): (ad, a, b).
inline QList<std::tuple<const char*, QString, QString>> duzMetinSatirlari()
{
    return {
        {"boşluklar ve boş satır", u" a*b_\n\n# c "_s, u"a*b_\n# c"_s},
        {"aynı", u"bir\niki"_s, u"bir\niki"_s},
        {"satır eksik", u"bir\niki\nüç"_s, u"iki\nüç"_s},
        {"ortadan eksik", u"bir\niki\nüç"_s, u"bir\nüç"_s},
        {"önek yazı", u"- madde\n1. sayı\n> alıntı\n[x] kutu"_s, u"madde"_s},
        {"farklı", u"bir"_s, u"BİR"_s},
        {"boş", QString(), u"\n \n"_s},
    };
}

// ================================================================================================= oturum karar tablosu (tst_anytype_oturum)

inline OturumKaydi oturumKaydi(const QString& cihaz, qint64 acilis, qint64 nabiz, const QString& ad = u"Ev bilgisayarı"_s,
    std::optional<KapatmaIstegi> istek = std::nullopt)
{
    OturumKaydi k;
    k.cihaz = cihaz;
    k.ad = ad;
    k.acilis = acilis;
    k.nabiz = nabiz;
    k.istek = std::move(istek);
    return k;
}

struct OturumKararSatiri {
    const char* ad;
    OturumKaydi kayit;
    QString cihaz;
    qint64 acilis = 0, simdi = 0;
    bool agVar = true, sahibiydik = false, kaydediyordu = false;
    std::optional<bool> canliGozlemi;
    OturumKarari beklenen;
};
// OturumKilidi::karar'ın öncelik sırası (OturumKilidi.h) satır satır.
inline QList<OturumKararSatiri> oturumKararTablosu()
{
    namespace K = OturumKilidi;
    using O = OturumKarari;
    const OturumKaydi olu = oturumKaydi(u"B"_s, 10, 1000), canli = oturumKaydi(u"B"_s, 10, 4000);
    const OturumKaydi kendi = oturumKaydi(u"A"_s, 10, 4000);
    const OturumKaydi kapatIstenen = oturumKaydi(u"A"_s, 10, 4000, u"Ev bilgisayarı"_s, KapatmaIstegi{u"B"_s, u"Dizüstü"_s, 4500});
    const OturumKaydi kendiIsareti = oturumKaydi(u"A"_s, 10, 4000, u"Ev bilgisayarı"_s, KapatmaIstegi{u"A"_s, u"Ev"_s, 4500});
    const OturumKaydi istegimiz = oturumKaydi(u"B"_s, 10, 4000, u"Ev bilgisayarı"_s, KapatmaIstegi{u"A"_s, u"Dizüstü"_s, 4500});
    const OturumKaydi devralan = oturumKaydi(u"B"_s, 500, 4000, u"Ev bilgisayarı"_s, KapatmaIstegi{u"B"_s, u"Dizüstü"_s, 3900});
    const OturumKaydi sonraAcilan = oturumKaydi(u"B"_s, 500, 4000), onceAcilan = oturumKaydi(u"B"_s, 50, 4000);
    return {
        // 1. ağ yok
        {"ağ yokken başkası canlı: sürdür", canli, u"A"_s, 100, 5000, false, false, false, {}, O::Surdur},
        {"ağ yokken kayıt boş: sürdür", OturumKaydi{}, u"A"_s, 100, 5000, false, false, false, {}, O::Surdur},
        // 2. boş ya da ölü
        {"boş kayıt alınır", OturumKaydi{}, u"A"_s, 100, 5000, true, false, false, {}, O::Al},
        {"ölü kayıt alınır", olu, u"A"_s, 100, 1000 + K::OLU_MS + 1, true, false, false, {}, O::Al},
        {"sınırda (tam OLU_MS) hâlâ canlı", olu, u"A"_s, 100, 1000 + K::OLU_MS, true, false, false, {}, O::BaskasiAcik},
        // 3. kayıt bu cihazın
        {"kendi kaydı, başkasının isteği: kapan", kapatIstenen, u"A"_s, 10, 5000, true, false, false, {}, O::Kapan},
        {"kendi kaydı, kendi işareti: sürdür", kendiIsareti, u"A"_s, 10, 5000, true, true, false, {}, O::Surdur},
        {"kendi kaydı, istek yok, sahibiz: sürdür", kendi, u"A"_s, 10, 5000, true, true, false, {}, O::Surdur},
        {"kendi kaydı, yeniden açılış: al", kendi, u"A"_s, 10, 5000, true, false, false, {}, O::Al},
        // 4. başka cihazın, canlı
        {"başkası canlı: kaydetmeyen kip", canli, u"A"_s, 100, 5000, true, false, false, {}, O::BaskasiAcik},
        {"bizim isteğimiz: bırakmasını bekle", istegimiz, u"A"_s, 100, 5000, true, false, false, {}, O::BekleBirak},
        {"sahibiydik, o cihaz yine de burada kaydet dedi: kapan", devralan, u"A"_s, 100, 5000, true, true, false, {}, O::Kapan},
        {"sahibiydik, işaretsiz, bizden sonra açılmış: geri al", sonraAcilan, u"A"_s, 100, 5000, true, true, false, {}, O::Al},
        {"sahibiydik, bizden önce açılmış: yarışı kaybettik", onceAcilan, u"A"_s, 100, 5000, true, true, false, {}, O::BaskasiAcik},
        {"çevrimdışı kaydediyorduk, başkası sonra açılmış: al", sonraAcilan, u"A"_s, 100, 5000, true, false, true, {}, O::Al},
        {"çevrimdışı kaydediyorduk, başkası önce açılmış", onceAcilan, u"A"_s, 100, 5000, true, false, true, {}, O::BaskasiAcik},
        // Canlılık gözlemi verilince saat yerine o geçer (saati farklı cihaz).
        {"saati ileri cihaz gözlemde ölü: al", canli, u"A"_s, 100, 5000, true, false, false, false, O::Al},
        {"saati geri cihaz gözlemde canlı", olu, u"A"_s, 100, 1000 + K::OLU_MS + 1, true, false, false, true, O::BaskasiAcik},
    };
}

struct YanitYokSatiri {
    const char* ad;
    OturumKaydi kayit;
    qint64 simdi;
    std::optional<bool> canliGozlemi;
    bool beklenen;
};
inline QList<YanitYokSatiri> yanitYokTablosu()
{
    namespace K = OturumKilidi;
    auto k = [](qint64 nabiz, const QString& isteyen) {
        return oturumKaydi(u"B"_s, 10, nabiz, u"Ev bilgisayarı"_s,
            isteyen.isEmpty() ? std::nullopt : std::optional(KapatmaIstegi{isteyen, u"Dizüstü"_s, 4500}));
    };
    return {
        {"süre dolmadı", k(4000, u"A"_s), 4500 + K::ISTEK_ZAMAN_ASIMI_MS - 1, {}, false},
        {"süre doldu, o cihaz canlı", k(4500 + K::ISTEK_ZAMAN_ASIMI_MS, u"A"_s), 4500 + K::ISTEK_ZAMAN_ASIMI_MS, {}, true},
        {"başkasının isteği", k(4500 + K::ISTEK_ZAMAN_ASIMI_MS, u"C"_s), 4500 + K::ISTEK_ZAMAN_ASIMI_MS, {}, false},
        {"istek yok", k(4500 + K::ISTEK_ZAMAN_ASIMI_MS, QString()), 4500 + K::ISTEK_ZAMAN_ASIMI_MS, {}, false},
        {"süre doldu, gözlemde ölü", k(4500 + K::ISTEK_ZAMAN_ASIMI_MS, u"A"_s), 4500 + K::ISTEK_ZAMAN_ASIMI_MS, false, false},
    };
}

// Bozuk / boş / nesne olmayan oturum kaydı metni → boş kayıt (karar Al).
inline QList<QByteArray> bozukOturumMetinleri()
{
    return {"", "{", "[]", "\"x\"", "null", "{\"cihaz\":5}", "{\"nabiz\":\"x\"}", "çöp"};
}
// JSON gidiş-dönüş: bütün alanlar (istek, adlar).
inline OturumKaydi tamOturumKaydi()
{
    OturumKaydi k = oturumKaydi(u"cihaz-1"_s, 1700000000123, 1700000030456, u"Ev bilgisayarı"_s,
        KapatmaIstegi{u"cihaz-2"_s, u"Dizüstü"_s, 1700000031000});
    k.adlar = {{u"cihaz-1"_s, u"Ev bilgisayarı"_s}, {u"cihaz-2"_s, u"Dizüstü"_s}};
    return k;
}

// NabizIzleyici: aynı izleyiciyle sırayla gözlenen kayıtlar → canlı mı.
struct NabizAdimi { OturumKaydi kayit; qint64 an; bool canli; };
inline QList<std::pair<const char*, QList<NabizAdimi>>> nabizSenaryolari()
{
    namespace K = OturumKilidi;
    const OturumKaydi b = oturumKaydi(u"B"_s, 10, 1000), b5 = oturumKaydi(u"B"_s, 10, 5);
    const OturumKaydi ileri = oturumKaydi(u"B"_s, 10, 1000 + 600000);
    return {
        // İlk görüş saatle tahmin (yaş 100 sn → canlı); aynı nabız yerel saatle 2 dk'yı aşınca ölü; nabız değişti (saat
        // geri gitse de) → canlı.
        {"saati geri cihaz: değişim canlılıktır",
            {{b, 101000, true}, {b, 121000, true}, {b, 121001, false}, {b5, 500000, true}, {b5, 500000 + K::OLU_MS, true},
                {b5, 500000 + K::OLU_MS + 1, false}, {OturumKaydi{}, 1, false}}},
        // Nabzı gelecekte olan cihaz canlı görünür; nabzı değişmezse yerel saatle 2 dk sonra ölü.
        {"saati ileri cihaz uyuyunca iki dakikada ölü",
            {{ileri, 2000, true}, {ileri, 2000 + K::OLU_MS, true}, {ileri, 2000 + K::OLU_MS + 1, false}}},
    };
}
inline QString kararAdi(OturumKarari k)
{
    static const char* a[] = {"Al", "BaskasiAcik", "BekleBirak", "Kapan", "Surdur"};
    return QString::fromLatin1(a[int(k)]);
}
inline QJsonObject oturumKaydiJson(const OturumKaydi& k) { return QJsonDocument::fromJson(k.jsona()).object(); }

// ================================================================================================= Aşama 2
// Android Aşama 2 planı Görev 1: kelime_anahtari ve herkul_anlam (tst_anytype_ortak külliyattan kurar), kelime_dizini ve
// kelime_plani (tst_anytype_kelime_plan), kelime_yazici (tst_anytype_kelime), kelime_not (tst_anytype_kelime_not), cift
// (tst_anytype_cift), lugat (tst_anytype_lugat), kitap_kelime (tst_anytype_sayfa'nın Görev 6 sınamaları). Sınamalar çekirdeği
// aşağıdaki kayitli:: sarmalayıcılarıyla çağırır; kayıtçı yokken sarmalayıcı yalnız çekirdeği çağırır.

// Kelime dizini ve planının senaryoları (tst_anytype_kelime_plan): bellekte kurulan SozlukOzeti'ler, sabit ms zamanları.
namespace kelime_senaryo {

// Sabit zaman: T(0) = 2026-05-28T20:26:40Z, dakika adımlı.
constexpr qint64 T0 = 1'780'000'000'000;
constexpr qint64 T(int n) { return T0 + qint64(n) * 60'000; }

inline const QString K1 = u"herkul:risale:sozler"_s;
inline const QString K2 = u"herkul:risale:mektubat"_s;

inline Sozcuk sozcuk(const QString& tdvId, const QString& kubbealtiId, const QString& gorunen, qint64 ilk, qint64 son = 0,
              const QString& tdvTur = TUR_DOGRUDAN)
{
    Sozcuk s;
    s.tdvId = tdvId;
    s.kubbealtiId = kubbealtiId;
    s.gorunen = gorunen;
    s.katliAnahtar = katliAnahtar(gorunen);
    s.tdvTur = tdvId.isEmpty() ? QString() : tdvTur;
    s.ilkBakis = ilk;
    s.sonBakis = son ? son : ilk;
    return s;
}

inline Bakis bakis(const QString& anahtar, const Sozcuk& s, const QString& kitap, qint64 tarih, const QString& basilan,
            const QString& cevre = {})
{
    Bakis b;
    b.anahtar = anahtar;
    b.sozcuk = s.anahtar();
    b.kitapId = kitap;
    b.cevreMetin = cevre.isEmpty() ? basilan : cevre;
    b.tarih = tarih;
    b.katliYazilis = katliAnahtar(basilan);
    return b;
}

inline SozcukNotu notu(const QString& anahtar, const Sozcuk& s, const QString& metin, qint64 olusturma, qint64 guncelleme)
{
    return SozcukNotu{anahtar, s.anahtar(), metin, olusturma, guncelleme};
}

// SozlukOzeti'nin değişmezleriyle: bakışlar tarih azalan (eşitte anahtar azalan), notlar guncelleme azalan.
// ters: ters ekleme sırası ve büyük kapasite (QHash yineleme sırası başka çıksın).
inline SozlukOzeti ozetKur(QList<Sozcuk> sozcukler, QList<Bakis> bakislar = {}, QList<SozcukNotu> notlar = {}, bool ters = false)
{
    SozlukOzeti o;
    if (ters) {
        std::reverse(sozcukler.begin(), sozcukler.end());
        std::reverse(bakislar.begin(), bakislar.end());
        std::reverse(notlar.begin(), notlar.end());
        o.sozcukler.reserve(1024);
        o.bakislar.reserve(512);
        o.notlar.reserve(256);
    }
    for (const Sozcuk& s : sozcukler)
        o.sozcukler.insert(s.anahtar(), s);
    for (const Bakis& b : bakislar)
        o.bakislar[b.sozcuk] << b;
    for (QList<Bakis>& l : o.bakislar)
        std::sort(l.begin(), l.end(), [](const Bakis& a, const Bakis& b) {
            return a.tarih != b.tarih ? a.tarih > b.tarih : a.anahtar > b.anahtar;
        });
    for (const SozcukNotu& n : notlar)
        o.notlar[n.sozcuk] << n;
    for (QList<SozcukNotu>& l : o.notlar)
        std::sort(l.begin(), l.end(), [](const SozcukNotu& a, const SozcukNotu& b) {
            return a.guncelleme != b.guncelleme ? a.guncelleme > b.guncelleme : a.anahtar > b.anahtar;
        });
    return o;
}

// Herkul dizininin parmak izi (özete girer; Ruling A2-12). Fikstürde sözleşme değeri.
inline const QByteArray PARMAK_IZI = "parmak-izi-1";

inline QString notHlc(const QString& anahtar) { return u"hlc:"_s + anahtar; }

inline QString yerEtiketiSahte(const Bakis& b) { return u"YER:"_s + b.anahtar; }

// Tam sayfa senaryosu: iki sözcük aynı katlı anahtarda ("tefekkür"), TDV + iki Kubbealtı maddesi (biri önbellekte
// yok), bir not, bir bakış; tek Herkul anlamı.
struct TamSayfa {
    Sozcuk s1 = sozcuk(u"tefekkur"_s, u"700001"_s, u"tefekkür"_s, T(0), T(5));
    Sozcuk s2 = sozcuk(QString(), u"700099"_s, u"Tefekkür"_s, T(1));
    QList<Bakis> bakislar{bakis(u"b1"_s, s1, K1, T(5), u"tefekkürün"_s, u"arada kalan zaman tefekkürün zamanıdır"_s)};
    QList<SozcukNotu> notlar{notu(u"n1"_s, s1, u"Düşünmek ibadettir."_s, T(2), T(2))};
    QHash<QString, KubbealtiKaydi> kubbealti{
        {u"700001"_s, KubbealtiKaydi{u"tefekkür"_s, u"تفكّر"_s, {{1, u"Düşünme."_s}, {2, u"Derin düşünce."_s}}}}};

    TamSayfa()
    {
        s1.tdvBaslik = u"TEFEKKÜR"_s;
        s1.tdvTanim = u"Bir konu üzerinde derinlemesine düşünme."_s;
    }
    SozlukOzeti ozet() const { return ozetKur({s1, s2}, bakislar, notlar); }
    static QList<AnlamSayisi> anlamlar(const QString& katli)
    {
        if (katli == katliAnahtar(u"tefekkür"_s))
            return {{u"düşünme"_s, 3}};
        return {};
    }
};

} // namespace kelime_senaryo

// Kelime notu eşitlemesinin Okur tarafı (tst_anytype_kelime_not): bellekteki `sozcuk_notu` kayıtları, durum ve SozlukYazici'nın
// koşullu yazımları. Fikstürde "okur" olarak yazılır (kelime_not.json açıklaması bu sahtenin kurallarını anlatır).
namespace kelime_not {

constexpr qint64 T0 = 1'765'000'000'000;
inline const QString CIHAZ = u"bucihaz"_s;

struct SahteOkur {
    QMap<QString, KelimeNotuHali> notlar;
    QHash<QString, QString> durum;
    QHash<QString, QString> defter;
    bool reddet = false;   // yaz/sil: arada Okur'da değişmiş gibi
    bool izin = true;      // yazım kapısı (yazabilir(); A2-16)
    bool yerelSurer = false;   // A2-37: kapı kapalıyken çekme Okur'a inenleri yerelde uygular
    int sayac = 0;
    qint64 ms = T0;
    QList<QStringList> yazimlar;   // [not, beklenen, metin]
    QList<QStringList> silmeler;   // [not, beklenen]

    QString damga(qint64 m = 0)
    {
        ms = std::max(ms + 1, m);
        return Hlc::bicim(ms, ++sayac % 9999, CIHAZ);
    }
    void yaz(const QString& n, const QString& metin, qint64 m = 0) { notlar[n] = {metin, damga(m), false}; }
    void sil(const QString& n, qint64 m = 0) { notlar[n] = {QString(), damga(m), true}; }
    QString metin(const QString& n) const { return notlar.value(n).metin; }

    KelimeNotBaglami baglam()
    {
        KelimeNotBaglami b;
        b.oku = [this](const QString& n) -> std::optional<KelimeNotuHali> {
            if (!notlar.contains(n)) return std::nullopt;
            return notlar.value(n);
        };
        b.yaz = [this](const QString& n, const QString& beklenen, const QString& m) -> std::optional<QString> {
            yazimlar << QStringList{n, beklenen, m};
            const auto it = notlar.find(n);
            if (reddet || it == notlar.end() || it->silindi || it->hlc != beklenen || m.trimmed().isEmpty()) return std::nullopt;
            if (it->metin == m.trimmed()) return it->hlc;
            *it = {m.trimmed(), damga(), false};
            return it->hlc;
        };
        b.sil = [this](const QString& n, const QString& beklenen) {
            silmeler << QStringList{n, beklenen};
            const auto it = notlar.find(n);
            if (reddet || it == notlar.end() || it->silindi || it->hlc != beklenen) return false;
            *it = {QString(), damga(), true};
            return true;
        };
        b.durumOku = [this](const QString& a) -> std::optional<QString> {
            if (!durum.contains(a)) return std::nullopt;
            return durum.value(a);
        };
        b.durumYaz = [this](const QString& a, const QString& d) {
            if (d.isEmpty())
                durum.remove(a);
            else
                durum.insert(a, d);
        };
        b.yazimIzni = [this] { return izin; };
        b.yerelSurebilir = [this] { return yerelSurer; };
        b.saat = [this] { return ms; };
        b.cihaz = CIHAZ;
        b.cihazAdi = u"Masaüstü"_s;
        b.defter.oku = [this](const QString& a) { return defter.value(a); };
        b.defter.yaz = [this](const QString& a, const QString& d) { defter.insert(a, d); };
        return b;
    }

    // Fikstürdeki "okur": {notlar: {anahtar: {metin, hlc, silindi}}, durum, defter, reddet, izin, yerelSurer, sayac, ms}.
    QJsonObject json() const
    {
        QJsonObject n;
        for (auto it = notlar.cbegin(); it != notlar.cend(); ++it)
            n[it.key()] = QJsonObject{{u"metin"_s, it->metin}, {u"hlc"_s, it->hlc}, {u"silindi"_s, it->silindi}};
        QJsonObject d, f;
        for (auto it = durum.cbegin(); it != durum.cend(); ++it) d[it.key()] = it.value();
        for (auto it = defter.cbegin(); it != defter.cend(); ++it) f[it.key()] = it.value();
        return {{u"notlar"_s, n}, {u"durum"_s, d}, {u"defter"_s, f}, {u"reddet"_s, reddet}, {u"izin"_s, izin},
            {u"yerelSurer"_s, yerelSurer}, {u"sayac"_s, sayac}, {u"ms"_s, ms}};
    }
};

}  // namespace kelime_not

// Kitap sayfasının kelime verisi (tst_anytype_sayfa, Görev 6): bağlantı nesneleri, 🔤 listesi, dizin tamlığı.
struct KelimeAyari {
    QHash<QString, QString> nesneler;   // katlı yazılış → nesne
    QList<BakilanKelime> liste;
    bool tam = false;
    bool yok = false;   // sözlük okunamadı
    QSet<QString> bilinmeyen;   // A2-41: sayfası bilinmiyor (işi bekliyor ya da başarısız; anahtar ya da yazılış)
};

inline IcerikKaynagi kelimeIcerigi(const Kurulum& k, const KelimeAyari& a)
{
    IcerikKaynagi ic = k.icerik(a.yok);
    if (!a.nesneler.isEmpty() || a.tam)
        ic.kelimeNesnesi = [n = a.nesneler](const QString& y) { return n.value(y); };
    ic.bakilanKelimeler = a.liste;
    ic.kelimeDizinTam = a.tam;
    ic.kelimeVerisiYok = a.yok;
    if (!a.bilinmeyen.isEmpty()) ic.kelimeBilinmiyor = [b = a.bilinmeyen](const QString& k) { return b.contains(k); };
    return ic;
}

// Kayıt örnekleri (kayit.json; tst_anytype_cift test_kayit_surumu, tst_anytype_sayfa test_kayit_surumu_kelimeli).
inline EslemeKaydi tasinanliKayit()
{
    EslemeKaydi k = ornekKayit();
    k.tasinan.insert(u"F"_s, {{u"b1"_s, u"0123456789ab"_s}, {u"b2"_s, u"ba9876543210"_s}});
    return k;
}
inline EslemeKaydi kelimeliKayit()
{
    EslemeKaydi k = ornekKayit();
    k.kelimeler.baslik = u"kb"_s;
    k.kelimeler.liste = {u"kl1"_s, u"kl2"_s};
    k.kelimeler.uretimOzet = {{u"kb"_s, u"0123456789ab"_s}, {u"kl2"_s, u"ba9876543210"_s}};
    k.kelimeler.metinOzet = {{u"kl1"_s, u"01234567"_s}};
    k.kelimeler.nesneler = {{u"hakikat"_s, u"nesne-1"_s}};
    return k;
}
// A2-26: kl.n anahtar özetiyle parçalara dağılan 40 nesneli kayıt (tst_anytype_sayfa test_kelime_nesneleri_parcalarda).
inline EslemeKaydi cokNesneliKayit()
{
    EslemeKaydi k = ornekKayit();
    k.kelimeler.baslik = u"kb"_s;
    k.kelimeler.liste = {u"kl1"_s};
    for (int i = 0; i < 40; ++i) k.kelimeler.nesneler.insert(u"yazılış%1"_s.arg(i), u"nesne-%1"_s.arg(i));
    return k;
}
// Aşama 3 (Ek §6, A3-1/C1): 📖 günlüğü ve bitirmeler taşıyan kayıt → s:3 (kayit.json, tst_anytype_kayit). Üç ay: Ekim
// katkısız (yalnız bitirme günü satırı), Kasım tek cihaz, Aralık iki cihaz ve bölümü bilinmeyen katkı; Aralık'ın okunan
// özeti bilinmiyor. İki bitirme: ilki eşiği geçen bölümüyle (24), ikincisi bölümü bilinmeyen (eski biçim).
inline EslemeKaydi gunlukluKayit()
{
    const auto an = [](int ay, int gun, int saat, int dakika) {
        return QDateTime(QDate(2026, ay, gun), QTime(saat, dakika), QTimeZone::UTC).toMSecsSinceEpoch();
    };
    constexpr qint64 DK = 60'000;
    const QString A = cihazOzeti(u"cihazA"_s), B = cihazOzeti(u"cihazB"_s);
    EslemeKaydi k = ornekKayit();
    k.gunluk.baslik = u"g0"_s;
    k.gunluk.baslikUretim = u"0123456789ab"_s;
    k.gunluk.baslikMetin = u"01234567"_s;
    EslemeKaydi::GunlukAyiKaydi ekim{u"g10"_s, u"cccccccccccc"_s, u"76543210"_s, {}};
    EslemeKaydi::GunlukAyiKaydi kasim{u"g11"_s, u"aaaaaaaaaaaa"_s, u"89abcdef"_s, {}};
    kasim.katkilar[u"30"_s][A] = GunKatkisi{35 * DK, an(11, 30, 8, 0), 1, an(11, 30, 8, 40), 2};
    EslemeKaydi::GunlukAyiKaydi aralik{u"g12"_s, u"bbbbbbbbbbbb"_s, QString(), {}};
    aralik.katkilar[u"01"_s][A] = GunKatkisi{20 * DK, an(12, 1, 9, 0), 2, an(12, 1, 9, 25), 3};
    aralik.katkilar[u"01"_s][B] = GunKatkisi{5 * DK, an(12, 1, 21, 0), -1, an(12, 1, 21, 5), -1};
    aralik.katkilar[u"14"_s][B] = GunKatkisi{61 * DK, an(12, 14, 7, 0), 3, an(12, 14, 8, 10), 24};
    k.gunluk.aylar = {{u"2026-10"_s, ekim}, {u"2026-11"_s, kasim}, {u"2026-12"_s, aralik}};
    k.bitirmeler = {Bitirme{an(10, 20, 18, 0), 24}, Bitirme{an(12, 14, 8, 10), -1}};
    return k;
}

// A2-26 öncesi biçim: kl.n baş parçanın "kl" nesnesinde, parçalarda "kn" yok.
inline QJsonObject eskiBicim(const EslemeKaydi& k)
{
    EslemeKaydi k0 = k;
    k0.kelimeler.nesneler.clear();
    const QMap<QString, QString> p = k0.parcalar();
    QJsonObject oz;
    for (auto it = p.cbegin(); it != p.cend(); ++it) oz.insert(it.key(), it.value());
    QJsonObject bas = QJsonDocument::fromJson(p.value(EslemeKaydi::parcaAnahtari(0)).toUtf8()).object();
    QJsonObject kl = bas.value(u"kl"_s).toObject();
    QJsonObject n;
    for (auto it = k.kelimeler.nesneler.cbegin(); it != k.kelimeler.nesneler.cend(); ++it) n.insert(it.key(), it.value());
    kl.insert(u"n"_s, n);
    bas.insert(u"kl"_s, kl);
    bas.insert(u"s"_s, 2);
    oz.insert(EslemeKaydi::parcaAnahtari(0), QString::fromUtf8(QJsonDocument(bas).toJson(QJsonDocument::Compact)));
    return oz;
}

// Herkul dizininin tam özeti (tst_herkul_anlamlari ve herkul_anlam.json): anahtar sırasıyla `anahtar\tanlam\tsayi` satırları,
// sonra `anahtar\tkitap:bolum` satırları; UTF-8, satır sonu \n; SHA-256 onaltılı.
inline QByteArray herkulOzeti(const HerkulAnlamlari& h)
{
    QCryptographicHash s(QCryptographicHash::Sha256);
    const QStringList anahtarlar = h.anahtarlar();
    for (const QString& a : anahtarlar)
        for (const AnlamSayisi& x : h.anlamlar(a))
            s.addData(u"%1\t%2\t%3\n"_s.arg(a, x.anlam).arg(x.sayi).toUtf8());
    for (const QString& a : anahtarlar)
        for (const KitapBolumu& b : h.gectigiBolumler(a))
            s.addData(u"%1\t%2:%3\n"_s.arg(a, b.kitap).arg(b.bolum).toUtf8());
    return s.result().toHex();
}

// Katlanmış anahtarın kenar durumları (kelime_anahtari.json; Sözler'deki yazılışlara ek).
inline QList<std::pair<const char*, QString>> kelimeAnahtariSatirlari()
{
    return {
        {"şapka", u"Kur’ân"_s}, {"şapka büyük", u"İHLÂS"_s}, {"şapkalı i ve u", u"îmân ve ûlûhiyet"_s},
        {"makron", u"istikāmet"_s}, {"makron ī ū", u"tevḥīd ve şuʿūr"_s},
        {"kesme düz", u"MA'RİFET"_s}, {"kesme sağ tek tırnak", u"Kur’an"_s}, {"kesme sol tek tırnak", u"Kur‘an"_s},
        {"kesme ʼ (U+02BC)", u"Kurʼan"_s}, {"ayn ʿ (U+02BF)", u"şuʿûr"_s}, {"hemze ʾ (U+02BE)", u"mesʾele"_s},
        {"I büyük", u"IŞIK"_s}, {"İ büyük", u"İSTİKAMET"_s}, {"ı küçük", u"ışık"_s}, {"Iı karışık", u"Iİıi"_s},
        {"birleşen şapka (U+0302)", u"Kura\u0302n"_s}, {"birleşen makron (U+0304)", u"istika\u0304met"_s},
        {"birleşen nokta (U+0307)", u"i\u0307man"_s}, {"birleşen çengel (U+0327)", u"c\u0327ok"_s},
        {"NBSP", u"lisan-ı\u00A0hâl"_s}, {"dar NBSP", u"a\u202Fb"_s}, {"em boşluk", u"a\u2003b"_s},
        {"tire", u"lisan-ı hâl"_s}, {"uzun tire", u"âlem—i kebir"_s}, {"yumuşak tire", u"Haz\u00ADreti"_s},   // yumuşak tire: çağıran siler (A2A-5)
        {"çok kelimeli", u"  Kâinat  ,  hikmet "_s}, {"çok kelimeli noktalı", u"Allah’a hamd olsun."_s},
        {"rakam", u"19. Mektup"_s}, {"arapça", u"بِسْمِ اللّٰهِ"_s}, {"vekil çift", u"a\U0001D49Cb"_s},
        {"ç ş ğ ö ü kalır", u"ÇŞĞÖÜ çşğöü"_s}, {"kuran küran ayrı", u"küran"_s}, {"boş", QString()}, {"yalnız boşluk", u" \t "_s},
        {"yalnız noktalama", u"…!?"_s}, {"sıfır genişlik", u"a\u200Bb"_s}, {"sağdan sola im", u"a\u200Fb"_s},
    };
}

// ---- JSON biçimleri (Aşama 2)

inline QJsonArray dizi(const QList<QJsonObject>& l)
{
    QJsonArray a;
    for (const QJsonObject& o : l) a << o;
    return a;
}
inline QJsonArray siraliDizi(const QSet<QString>& k) { return siraliDizi(QStringList(k.begin(), k.end())); }

// Bölge (saat dilimi) bu anda UTC'den kaç saniye ileride.
inline int dilimJson(const QTimeZone& z, qint64 an) { return z.offsetFromUtc(QDateTime::fromMSecsSinceEpoch(an, QTimeZone::UTC)); }

// SozlukOzeti eşitleme belgeleriyle (SozlukBelgeleri.h): sozcuk (anahtar tdvId|kubbealtiId), sozcuk_bakis, sozcuk_notu (anahtar →
// belge), madde_acilis ("site:maddeId" → bütün payların toplamı), tdv_gizli (slug'lar).
inline QJsonObject sozlukJson(const SozlukOzeti& o)
{
    QJsonObject sozcukler, bakislar, notlar, acilislar;
    for (auto it = o.sozcukler.cbegin(); it != o.sozcukler.cend(); ++it) sozcukler[it.key()] = it->belge();
    for (const QList<Bakis>& l : o.bakislar)
        for (const Bakis& b : l) bakislar[b.anahtar] = b.belge();
    for (const QList<SozcukNotu>& l : o.notlar)
        for (const SozcukNotu& n : l) notlar[n.anahtar] = n.belge();
    for (auto s = o.acilislar.cbegin(); s != o.acilislar.cend(); ++s)
        for (auto m = s->cbegin(); m != s->cend(); ++m) acilislar[s.key() + u':' + m.key()] = m.value();
    return {{u"sozcuk"_s, sozcukler}, {u"sozcuk_bakis"_s, bakislar}, {u"sozcuk_notu"_s, notlar},
        {u"madde_acilis"_s, acilislar}, {u"tdv_gizli"_s, siraliDizi(o.gizliler)}};
}

inline QJsonArray anlamlarJson(const QList<AnlamSayisi>& l)
{
    QJsonArray a;
    for (const AnlamSayisi& x : l) a << QJsonObject{{u"anlam"_s, x.anlam}, {u"sayi"_s, x.sayi}};
    return a;
}
inline QJsonArray kitapBolumleriJson(const QList<KitapBolumu>& l)
{
    QJsonArray a;
    for (const KitapBolumu& b : l) a << QJsonArray{b.kitap, b.bolum};
    return a;
}

// Kelime girdisi. tam: sözcük, bakış ve notlar belgeleriyle ({anahtar, belge}; notta hlc da); değilse yalnız anahtarları
// (belgeleri örneğin sozluk'undadır).
inline QJsonObject girdiJson(const KelimeGirdisi& g, bool tam)
{
    QJsonArray sozcukler, bakislar, notlar;
    for (const Sozcuk& s : g.sozcukler)
        sozcukler << (tam ? QJsonValue(QJsonObject{{u"anahtar"_s, s.anahtar()}, {u"belge"_s, s.belge()}}) : QJsonValue(s.anahtar()));
    for (const Bakis& b : g.bakislar)
        bakislar << (tam ? QJsonValue(QJsonObject{{u"anahtar"_s, b.anahtar}, {u"belge"_s, b.belge()}}) : QJsonValue(b.anahtar));
    for (const KelimeNotu& n : g.notlar) {
        QJsonObject o{{u"anahtar"_s, n.not_.anahtar}, {u"hlc"_s, n.hlc}};
        if (tam) o[u"belge"_s] = n.not_.belge();
        notlar << o;
    }
    return {{u"anahtar"_s, g.anahtar}, {u"gorunen"_s, g.gorunen}, {u"sozcukler"_s, sozcukler}, {u"bakislar"_s, bakislar},
        {u"notlar"_s, notlar}, {u"yazilislar"_s, siraliDizi(g.yazilislar)}, {u"tdvListesinde"_s, g.tdvListesinde},
        {u"favori"_s, g.favori}, {u"ilkBakis"_s, g.ilkBakis}, {u"sonBakis"_s, g.sonBakis}, {u"bakisSayisi"_s, g.bakisSayisi}};
}

inline QJsonObject kelimePlaniJson(const KelimeSayfasiPlani& p)
{
    QJsonArray k, bloklar;
    for (const PlanBlogu& b : p.okurBloklari) {
        k << b.k;
        bloklar << b.blok;
    }
    return {{u"ad"_s, p.ad}, {u"k"_s, k}, {u"bloklar"_s, bloklar}, {u"notlar"_s, QJsonArray::fromStringList(p.notlar)},
        {u"ozellikler"_s, p.ozellikler}, {u"korunacakOnekler"_s, siraliDizi(p.korunacakOnekler)}};
}

inline QJsonObject kubbealtiKaydiJson(const KubbealtiKaydi& k)
{
    QJsonArray anlamlar;
    for (const KubbealtiAnlam& a : k.anlamlar) anlamlar << QJsonObject{{u"sira"_s, a.sira}, {u"metin"_s, a.metin}};
    QJsonObject o{{u"baslik"_s, k.baslik}, {u"anlamlar"_s, anlamlar}};
    if (k.arapca) o[u"arapca"_s] = *k.arapca;
    return o;
}

// Kelime eşleme kaydı: json (KelimeEslemesi::yaz), bozuk ve yeniSurum (bellekte).
inline QJsonObject kelimeKaydiJson(const KelimeEslemesi& k)
{
    return {{u"json"_s, QJsonDocument::fromJson(k.yaz().toUtf8()).object()}, {u"bozuk"_s, k.bozuk}, {u"yeniSurum"_s, k.yeniSurum}};
}

// Notlar kitap kaydının biçimiyle (EslemeKaydi "n": b, z, t, h, d, …).
inline QJsonObject notKayitlariJson(const QHash<QString, EslemeKaydi::Not>& notlar)
{
    EslemeKaydi k;
    for (auto it = notlar.cbegin(); it != notlar.cend(); ++it) k.notlar.insert(it.key(), it.value());
    return QJsonDocument::fromJson(k.yaz().toUtf8()).object().value(u"n"_s).toObject();
}

inline QJsonObject tasinanJson(const QHash<QString, QMap<QString, QString>>& t)
{
    QJsonObject o;
    for (auto it = t.cbegin(); it != t.cend(); ++it) {
        QJsonObject b;
        for (auto x = it->cbegin(); x != it->cend(); ++x) b[x.key()] = x.value();
        o[it.key()] = b;
    }
    return o;
}

inline QJsonObject tasimaGirdisiJson(const TasimaGirdisi& t)
{
    QJsonObject imzalar;
    for (auto it = t.surumImzalari.cbegin(); it != t.surumImzalari.cend(); ++it) imzalar[it.key()] = siraliDizi(*it);
    return {{u"okurBloklari"_s, siraliDizi(t.okurBloklari)}, {u"notlar"_s, notKayitlariJson(t.notlar)},
        {u"tasinan"_s, tasinanJson(t.tasinan)}, {u"surumImzalari"_s, imzalar}, {u"silinmis"_s, siraliDizi(t.silinmis)},
        {u"bozuk"_s, t.bozuk}, {u"eksikParca"_s, t.eksikParca}, {u"yeniSurum"_s, t.yeniSurum}};
}

inline QJsonObject tasimaPlaniJson(const TasimaPlani& p)
{
    QJsonArray partiler;
    for (const TasimaPartisi& x : p.partiler)
        partiler << QJsonObject{{u"capa"_s, x.capa}, {u"bloklar"_s, x.bloklar},
            {u"fazlaBloklari"_s, QJsonArray::fromStringList(x.fazlaBloklari)},
            {u"fazlaImzalari"_s, QJsonArray::fromStringList(x.fazlaImzalari)}, {u"not"_s, x.not_}, {u"surum"_s, x.surum}};
    return {{u"partiler"_s, partiler}, {u"birlestirilemez"_s, p.birlestirilemez}, {u"neden"_s, p.neden}};
}

inline QJsonObject kelimeNotSonucuJson(const KelimeNotSonucu& s)
{
    return {{u"degisen"_s, QJsonArray::fromStringList(s.degisen)}, {u"sayfaYaz"_s, s.sayfaYaz},
        {u"saltOkunurDegisti"_s, s.saltOkunurDegisti}, {u"kayitBekliyor"_s, s.kayitBekliyor}};
}
inline QJsonObject kelimeSonucuJson(const KelimeYazici::Sonuc& s)
{
    return {{u"nesne"_s, s.nesne}, {u"baglantiDegisti"_s, s.baglantiDegisti}, {u"guncelle"_s, s.guncelle},
        {u"arsivde"_s, s.arsivde}, {u"lugatta"_s, s.lugatta}, {u"silinenNotlar"_s, QJsonArray::fromStringList(s.silinenNotlar)},
        {u"notlar"_s, kelimeNotSonucuJson(s.notlar)}};
}

inline QJsonObject kelimeAyariJson(const KelimeAyari& a)
{
    QJsonArray liste;
    for (const BakilanKelime& b : a.liste)
        liste << QJsonObject{{u"anahtar"_s, b.anahtar}, {u"gorunen"_s, b.gorunen}, {u"nesne"_s, b.nesne}};
    QJsonObject j{{u"nesneler"_s, !a.nesneler.isEmpty() || a.tam ? QJsonValue(haritaJson(a.nesneler)) : QJsonValue()},
        {u"liste"_s, liste}, {u"tam"_s, a.tam}, {u"yok"_s, a.yok}};
    // A2-41 (8a): sayfası bilinmeyen kelimeler (anahtar ya da yazılış; sıralı). Yalnız doluysa yazılır: yokken bilinmeyen yok.
    if (!a.bilinmeyen.isEmpty()) {
        QStringList b(a.bilinmeyen.cbegin(), a.bilinmeyen.cend());
        b.sort();
        j[u"bilinmeyen"_s] = QJsonArray::fromStringList(b);
    }
    return j;
}

// Kurulumun bölümleri örnek sınırını kesin aşıyorsa (bütün Sözler) örnek kurulmaz (kurmak bile pahalı).
inline bool buyukKurulum(const Kurulum& k)
{
    qsizetype n = 0;
    for (const Bolum& b : k.bolumler) n += b.metin.size();
    return n > ORNEK_SINIRI;
}

// Dizinin bütün sorguları: anahtarlar, girdiler, her yazılışın sayfa anahtarı, her kitabın kelimeleri, TDV listesi, özetler.
inline QJsonObject dizinJson(const KelimeDizini& d, const SozlukOzeti& o)
{
    QJsonObject girdiler, ozetler;
    QSet<QString> yazilislar;
    for (const QString& k : d.anahtarlar()) {
        const KelimeGirdisi g = *d.girdi(k);
        girdiler[k] = girdiJson(g, false);
        ozetler[k] = d.ozet(k, kelime_senaryo::PARMAK_IZI);
        yazilislar.unite(g.yazilislar);
    }
    QSet<QString> kitaplar;
    for (const QList<Bakis>& l : o.bakislar)
        for (const Bakis& b : l) {
            kitaplar.insert(b.kitapId);
            if (!b.katliYazilis.isEmpty()) yazilislar.insert(b.katliYazilis);
        }
    for (const Sozcuk& s : o.sozcukler)
        if (!s.katliAnahtar.isEmpty()) yazilislar.insert(s.katliAnahtar);
    QJsonObject sayfa, kitap;
    for (const QJsonValue& y : siraliDizi(yazilislar)) sayfa[y.toString()] = d.sayfaAnahtari(y.toString());
    for (const QJsonValue& k : siraliDizi(kitaplar)) kitap[k.toString()] = QJsonArray::fromStringList(d.kitaptakiler(k.toString()));
    QStringList tdv;
    for (const TdvSatiri& t : o.tdvListesi()) tdv << t.tdvId;
    return {{u"anahtarlar"_s, QJsonArray::fromStringList(d.anahtarlar())}, {u"girdiler"_s, girdiler},
        {u"sayfaAnahtari"_s, sayfa}, {u"kitaptakiler"_s, kitap}, {u"tdvListesi"_s, siraliDizi(tdv)}, {u"ozetler"_s, ozetler}};
}

namespace kayitli {

// ---- kelime_dizini.json, kelime_plani.json (tst_anytype_kelime_plan)

inline KelimeDizini dizinKur(const SozlukOzeti& o, const std::function<QString(const QString& notAnahtari)>& notHlc)
{
    const KelimeDizini d = KelimeDizini::kur(o, notHlc);
    if (!kayitci) return d;
    QJsonValue hlcler;   // null: işlev yok (notların hlc'si boş)
    if (notHlc) {
        QJsonObject h;
        for (const QList<SozcukNotu>& l : o.notlar)
            for (const SozcukNotu& n : l) h[n.anahtar] = notHlc(n.anahtar);
        hlcler = h;
    }
    kaydet(u"kelime_dizini"_s, {{u"sozluk"_s, sozlukJson(o)}, {u"notHlc"_s, hlcler}}, dizinJson(d, o));
    return d;
}

inline KelimeSayfasiPlani kelimePlani(const KelimeGirdisi& g, const AnlamKaynagi& anlamlar,
    const QHash<QString, KubbealtiKaydi>& kubbealti, const std::function<QString(const kelam::Bakis&)>& yer)
{
    const KelimeSayfasiPlani p = anytype::kelimePlani(g, anlamlar, kubbealti, yer);
    if (!kayitci) return p;
    QJsonValue anl;   // null: anlam kaynağı yok
    if (anlamlar) {
        QJsonObject a;
        for (const QJsonValue& y : siraliDizi(g.yazilislar))
            if (const QList<AnlamSayisi> l = anlamlar(y.toString()); !l.isEmpty()) a[y.toString()] = anlamlarJson(l);
        anl = a;
    }
    QJsonObject yerler, kub;
    if (yer)
        for (const kelam::Bakis& b : g.bakislar) yerler[b.anahtar] = yer(b);
    for (auto it = kubbealti.cbegin(); it != kubbealti.cend(); ++it) kub[it.key()] = kubbealtiKaydiJson(*it);
    kaydet(u"kelime_plani"_s,
        {{u"islem"_s, u"planla"_s}, {u"kelime"_s, girdiJson(g, true)}, {u"anlamlar"_s, anl}, {u"kubbealti"_s, kub},
            {u"yerler"_s, yerler}},
        kelimePlaniJson(p));
    return p;
}
inline KelimeSayfasiPlani kelimePlani(const KelimeGirdisi& g, const HerkulAnlamlari& h,
    const QHash<QString, KubbealtiKaydi>& kubbealti, const std::function<QString(const kelam::Bakis&)>& yer)
{
    return kayitli::kelimePlani(g, AnlamKaynagi([&h](const QString& k) { return h.anlamlar(k); }), kubbealti, yer);
}

inline QString yerEtiketi(const QString& kitapAdi, const QString& bolumBasligi, std::optional<int> basiliSayfa,
    const QString& cevreMetin, qint64 tarih, const QTimeZone& dilim)
{
    const QString m = anytype::yerEtiketi(kitapAdi, bolumBasligi, basiliSayfa, cevreMetin, tarih, dilim);
    if (!kayitci) return m;
    kaydet(u"kelime_plani"_s,
        {{u"islem"_s, u"yerEtiketi"_s}, {u"kitapAdi"_s, kitapAdi}, {u"bolumBasligi"_s, bolumBasligi},
            {u"basiliSayfa"_s, basiliSayfa ? QJsonValue(*basiliSayfa) : QJsonValue()}, {u"cevreMetin"_s, cevreMetin},
            {u"tarih"_s, tarih}, {u"dilim"_s, dilimJson(dilim, tarih)}},
        {{u"metin"_s, m}});
    return m;
}

// Kubbealtı önbellek biçimi (KelimeSayfasiPlani.h). kubbealtiJson: ozet {id, baslik, arapca, gramer, giris (yoksa
// yazılmaz), anlamlar [{sira, metin}], emin} → json. kubbealtiJsondan: json → kayit (kubbealti biçimi) ya da null.
inline QJsonObject kubbealtiJson(const kelam::KubbealtiOzet& o)
{
    const QJsonObject j = anytype::kubbealtiJson(o);
    if (!kayitci) return j;
    QJsonArray anlamlar;
    for (const KubbealtiAnlam& a : o.anlamlar) anlamlar << QJsonObject{{u"sira"_s, a.sira}, {u"metin"_s, a.metin}};
    QJsonObject oz{{u"id"_s, o.id}, {u"baslik"_s, o.baslik}, {u"anlamlar"_s, anlamlar}, {u"emin"_s, o.emin}};
    if (o.arapca) oz[u"arapca"_s] = *o.arapca;
    if (o.gramer) oz[u"gramer"_s] = *o.gramer;
    if (o.giris) oz[u"giris"_s] = *o.giris;
    kaydet(u"kelime_plani"_s, {{u"islem"_s, u"kubbealtiJson"_s}, {u"ozet"_s, oz}}, {{u"json"_s, j}});
    return j;
}
inline std::optional<KubbealtiKaydi> kubbealtiJsondan(const QJsonObject& j)
{
    const auto k = anytype::kubbealtiJsondan(j);
    if (!kayitci) return k;
    kaydet(u"kelime_plani"_s, {{u"islem"_s, u"kubbealtiJsondan"_s}, {u"json"_s, j}},
        {{u"kayit"_s, k ? QJsonValue(kubbealtiKaydiJson(*k)) : QJsonValue()}});
    return k;
}

// kisa_tarih::gun / dakika (KisaTarih.h): "gun" "14 Ara 2026", "dakika" "14 Ara 2026 09:05".
inline QString kisaTarih(const QString& tur, qint64 ms, const QTimeZone& dilim)
{
    const QString m = tur == u"dakika"_s ? kisa_tarih::dakika(ms, dilim) : kisa_tarih::gun(ms, dilim);
    if (!kayitci) return m;
    kaydet(u"kelime_plani"_s, {{u"islem"_s, u"kisaTarih"_s}, {u"tur"_s, tur}, {u"zaman"_s, ms}, {u"dilim"_s, dilimJson(dilim, ms)}},
        {{u"metin"_s, m}});
    return m;
}

// ---- kelime_yazici.json (tst_anytype_kelime), kelime_not.json (tst_anytype_kelime_not)

inline KelimeYazimi kelimeHesapla(const KelimeSayfasiPlani& plan, const KelimeEslemesi& kayit, const QJsonArray& bloklar,
    const QJsonObject& ozellikler = {})
{
    const KelimeYazimi y = KelimeYazici::hesapla(plan, kayit, bloklar, ozellikler);
    if (!kayitci) return y;
    kaydet(u"kelime_yazici"_s,
        {{u"islem"_s, u"hesapla"_s}, {u"plan"_s, kelimePlaniJson(plan)}, {u"kayit"_s, kelimeKaydiJson(kayit)},
            {u"bloklar"_s, bloklar}, {u"ozellikler"_s, ozellikler}},
        {{u"islemler"_s, dizi(y.islemler)}, {u"yeniKayit"_s, kelimeKaydiJson(y.yeniKayit)},
            {u"silinenNotlar"_s, QJsonArray::fromStringList(y.silinenNotlar)}});
    return y;
}

// KelimeYazici::tekrarAnahtari (nesneOlustur'un Idempotency-Key'i): anahtar, eskiKimlik (boş: yok) → anahtar.
inline QString tekrarAnahtari(const QString& anahtar, const QString& eskiKimlik = {})
{
    const QString r = KelimeYazici::tekrarAnahtari(anahtar, eskiKimlik);
    if (!kayitci) return r;
    kaydet(u"kelime_yazici"_s, {{u"islem"_s, u"tekrarAnahtari"_s}, {u"anahtar"_s, anahtar}, {u"eskiKimlik"_s, eskiKimlik}},
        {{u"tekrarAnahtari"_s, r}});
    return r;
}

// KelimeYazici::sayfayiYaz (yazım izni hep açık; defter sahte sayfanınki). okur verilirse notlar da eşitlenir ve örnek
// kelime_not.json'a girer. lugataEkle ve fazlaYasiyor yanıtları örnekte: "lugat" (sırayla döndürülenler), "fazlaYasiyor"
// (fazla → yanıt).
inline bool kelimeSayfayiYaz(SahteSayfa& s, const KelimeSayfasiPlani& p, KelimeYazici::SayfaGirdisi g,
    KelimeYazici::Sonuc* sonuc, QString* hata, kelime_not::SahteOkur* okur = nullptr)
{
    const SayfaYazici::YerelDefter d = defteri(s);
    if (!g.defter) g.defter = &d;
    KelimeNotBaglami nb;
    if (okur) {
        nb = okur->baglam();
        g.notlar = &nb;
    }
    const QString dosya = okur ? u"kelime_not"_s : u"kelime_yazici"_s;
    const bool kaydet_ = kayitci && !tasinamaz(s);
    if (kayitci && !kaydet_) atla(dosya);
    QJsonObject girdi;
    QJsonArray lugat;
    QJsonObject fazlalar;
    const bool lugatVar = bool(g.lugataEkle), fazlaVar = bool(g.fazlaYasiyor);
    const qsizetype y0 = okur ? okur->yazimlar.size() : 0, s0 = okur ? okur->silmeler.size() : 0;
    if (kaydet_) {
        girdi = {{u"islem"_s, u"sayfayiYaz"_s}, {u"sayfa"_s, sayfaDurumu(s)}, {u"kesinti"_s, kesintiJson(s)},
            {u"defter"_s, haritaJson(s.defter)}, {u"plan"_s, kelimePlaniJson(p)}, {u"yazilislar"_s, siraliDizi(g.yazilislar)}};
        if (okur) girdi[u"okur"_s] = okur->json();
        if (lugatVar)
            g.lugataEkle = [&lugat, asil = g.lugataEkle] {
                const bool b = asil();
                lugat << b;
                return b;
            };
        if (fazlaVar)
            g.fazlaYasiyor = [&fazlalar, asil = g.fazlaYasiyor](const QString& f) {
                const bool b = asil(f);
                fazlalar[f] = b;
                return b;
            };
        s.cagrilar = QJsonArray();
        s.cagrilariKaydet = true;
    }
    KelimeYazici::Sonuc yerel;
    QString h;
    const bool tamam = KelimeYazici::sayfayiYaz(s, p, g, {}, sonuc ? sonuc : &yerel, &h);
    if (kaydet_) {
        s.cagrilariKaydet = false;
        if (lugatVar) girdi[u"lugat"_s] = lugat;
        if (fazlaVar) girdi[u"fazlaYasiyor"_s] = fazlalar;
        QJsonObject c{{u"donus"_s, tamam}, {u"hata"_s, h}, {u"cagrilar"_s, s.cagrilar}, {u"sayfa"_s, sayfaDurumu(s)},
            {u"defter"_s, haritaJson(s.defter)}, {u"sonuc"_s, kelimeSonucuJson(sonuc ? *sonuc : yerel)}};
        if (okur) {
            QJsonArray yazimlar, silmeler;
            for (qsizetype i = y0; i < okur->yazimlar.size(); ++i) yazimlar << QJsonArray::fromStringList(okur->yazimlar[i]);
            for (qsizetype i = s0; i < okur->silmeler.size(); ++i) silmeler << QJsonArray::fromStringList(okur->silmeler[i]);
            c[u"okur"_s] = okur->json();
            c[u"yazimlar"_s] = yazimlar;
            c[u"silmeler"_s] = silmeler;
        }
        kaydet(dosya, girdi, c);
    }
    if (hata) *hata = h;
    return tamam;
}

// KelimeYazici::notlariEsitle (kelime_cek): kelime_not.json.
inline bool notlariEsitle(SahteSayfa& s, const QStringList& sira, kelime_not::SahteOkur& okur, KelimeNotSonucu* sonuc,
    QString* hata)
{
    const bool kaydet_ = kayitci && !tasinamaz(s);
    if (kayitci && !kaydet_) atla(u"kelime_not"_s);
    QJsonObject girdi;
    const qsizetype y0 = okur.yazimlar.size(), s0 = okur.silmeler.size();
    if (kaydet_) {
        girdi = {{u"islem"_s, u"notlariEsitle"_s}, {u"sayfa"_s, sayfaDurumu(s)}, {u"kesinti"_s, kesintiJson(s)},
            {u"defter"_s, haritaJson(s.defter)}, {u"sira"_s, QJsonArray::fromStringList(sira)}, {u"okur"_s, okur.json()}};
        s.cagrilar = QJsonArray();
        s.cagrilariKaydet = true;
    }
    KelimeNotSonucu yerel;
    QString h;
    const bool tamam = KelimeYazici::notlariEsitle(s, sira, okur.baglam(), sonuc ? sonuc : &yerel, &h);
    if (kaydet_) {
        s.cagrilariKaydet = false;
        QJsonArray yazimlar, silmeler;
        for (qsizetype i = y0; i < okur.yazimlar.size(); ++i) yazimlar << QJsonArray::fromStringList(okur.yazimlar[i]);
        for (qsizetype i = s0; i < okur.silmeler.size(); ++i) silmeler << QJsonArray::fromStringList(okur.silmeler[i]);
        kaydet(u"kelime_not"_s, girdi,
            {{u"donus"_s, tamam}, {u"hata"_s, h}, {u"cagrilar"_s, s.cagrilar}, {u"sayfa"_s, sayfaDurumu(s)},
                {u"defter"_s, haritaJson(s.defter)}, {u"okur"_s, okur.json()}, {u"yazimlar"_s, yazimlar},
                {u"silmeler"_s, silmeler}, {u"sonuc"_s, kelimeNotSonucuJson(sonuc ? *sonuc : yerel)}});
    }
    if (hata) *hata = h;
    return tamam;
}

// ---- cift.json (tst_anytype_cift)

inline CiftSecimi ciftSec(const QList<std::pair<qint64, QString>>& adaylar)
{
    const CiftSecimi c = CiftBirlestirici::sec(adaylar);
    if (!kayitci) return c;
    QJsonArray a;
    for (const auto& [t, id] : adaylar) a << QJsonArray{t == LLONG_MAX ? QJsonValue() : QJsonValue(t), id};
    kaydet(u"cift"_s, {{u"islem"_s, u"sec"_s}, {u"adaylar"_s, a}},
        {{u"kalan"_s, c.kalan}, {u"fazlalar"_s, QJsonArray::fromStringList(c.fazlalar)}});
    return c;
}

inline TasimaPlani tasima(const TasimaGirdisi& kalan, const TasimaGirdisi& fazla, const QJsonObject& fazlaBelge, qint64 simdi,
    const QTimeZone& dilim)
{
    const TasimaPlani p = CiftBirlestirici::tasima(kalan, fazla, fazlaBelge, simdi, dilim);
    if (!kayitci) return p;
    kaydet(u"cift"_s,
        {{u"islem"_s, u"tasima"_s}, {u"kalan"_s, tasimaGirdisiJson(kalan)}, {u"fazla"_s, tasimaGirdisiJson(fazla)},
            {u"fazlaBelge"_s, fazlaBelge}, {u"simdi"_s, simdi}, {u"dilim"_s, dilimJson(dilim, simdi)}},
        tasimaPlaniJson(p));
    return p;
}

// CiftBirlestirici::tara (.engel taraması): durumlar [[anahtar, değer]] (verildiği sırayla), simdi → isler, silinecek,
// uyarilar [{tur, ad, neden}].
inline CiftTaramasi tara(const QList<std::pair<QString, QString>>& durumlar, qint64 simdi)
{
    const CiftTaramasi t = CiftBirlestirici::tara(durumlar, simdi);
    if (!kayitci) return t;
    QJsonArray d, u;
    for (const auto& [a, v] : durumlar) d << QJsonArray{a, v};
    for (const CiftTaramasi::Uyari& x : t.uyarilar) u << QJsonObject{{u"tur"_s, x.tur}, {u"ad"_s, x.ad}, {u"neden"_s, x.neden}};
    kaydet(u"cift"_s, {{u"islem"_s, u"tara"_s}, {u"durumlar"_s, d}, {u"simdi"_s, simdi}},
        {{u"isler"_s, QJsonArray::fromStringList(t.isler)}, {u"silinecek"_s, QJsonArray::fromStringList(t.silinecek)},
            {u"uyarilar"_s, u}});
    return t;
}

// ---- lugat.json (tst_anytype_lugat)

inline QJsonArray kurulumIslemleri(const QJsonObject& gorunum, bool lugatIsareti, int* tdvIslemi = nullptr)
{
    int tdv = -1;
    const QJsonArray l = LugatKoleksiyonu::kurulumIslemleri(gorunum, lugatIsareti, &tdv);
    if (tdvIslemi) *tdvIslemi = tdv;
    if (!kayitci) return l;
    kaydet(u"lugat"_s, {{u"islem"_s, u"kurulumIslemleri"_s}, {u"gorunum"_s, gorunum}, {u"lugatIsareti"_s, lugatIsareti}},
        {{u"islemler"_s, l}, {u"tdvIslemi"_s, tdv}});
    return l;
}
inline QJsonArray uyelikIslemleri(const QString& islem, const QStringList& nesneler)
{
    const QJsonArray l = LugatKoleksiyonu::uyelikIslemleri(islem, nesneler);
    if (!kayitci) return l;
    kaydet(u"lugat"_s, {{u"islem"_s, u"uyelikIslemleri"_s}, {u"tur"_s, islem}, {u"nesneler"_s, QJsonArray::fromStringList(nesneler)}},
        {{u"islemler"_s, l}});
    return l;
}
inline QStringList kullaniciGorunumleri(const QJsonObject& koleksiyon)
{
    const QStringList l = LugatKoleksiyonu::kullaniciGorunumleri(koleksiyon);
    if (!kayitci) return l;
    kaydet(u"lugat"_s, {{u"islem"_s, u"kullaniciGorunumleri"_s}, {u"koleksiyon"_s, koleksiyon}},
        {{u"gorunumler"_s, QJsonArray::fromStringList(l)}});
    return l;
}
inline bool birlesimGerekli(const QString& engel, const QStringList& fazlalar, qint64 simdi)
{
    const bool b = LugatKoleksiyonu::birlesimGerekli(engel, fazlalar, simdi);
    if (!kayitci) return b;
    kaydet(u"lugat"_s,
        {{u"islem"_s, u"birlesimGerekli"_s}, {u"engel"_s, engel}, {u"fazlalar"_s, QJsonArray::fromStringList(fazlalar)},
            {u"simdi"_s, simdi}},
        {{u"sonuc"_s, b}});
    return b;
}

// LugatKoleksiyonu'nun okunuşu (nesneOku gövdesi): üyeler, görünümler, kurulu (okur_lugat_kurulum >= 1).
inline QStringList uyeler(const QJsonObject& koleksiyon)
{
    const QStringList l = LugatKoleksiyonu::uyeler(koleksiyon);
    if (!kayitci) return l;
    kaydet(u"lugat"_s, {{u"islem"_s, u"uyeler"_s}, {u"koleksiyon"_s, koleksiyon}}, {{u"uyeler"_s, QJsonArray::fromStringList(l)}});
    return l;
}
inline QJsonArray gorunumler(const QJsonObject& koleksiyon)
{
    const QJsonArray l = LugatKoleksiyonu::gorunumler(koleksiyon);
    if (!kayitci) return l;
    kaydet(u"lugat"_s, {{u"islem"_s, u"gorunumler"_s}, {u"koleksiyon"_s, koleksiyon}}, {{u"gorunumler"_s, l}});
    return l;
}
inline bool kurulu(const QJsonObject& koleksiyon)
{
    const bool b = LugatKoleksiyonu::kurulu(koleksiyon);
    if (!kayitci) return b;
    kaydet(u"lugat"_s, {{u"islem"_s, u"kurulu"_s}, {u"koleksiyon"_s, koleksiyon}}, {{u"sonuc"_s, b}});
    return b;
}

// ---- kitap_kelime.json (tst_anytype_sayfa, Görev 6)

// Kurulumun planıyla ve kelime verisiyle sayfayı yazar (SayfaYazici::sayfayiYaz, defterli; sayfa.json'daki yaz() gibi).
inline bool kitapKelimeYaz(SahteSayfa& s, const Kurulum& k, const KelimeAyari& a, int butce = INT_MAX, bool* devam = nullptr)
{
    const SayfaYazici::YerelDefter d = defteri(s);
    const bool kaydet_ = kayitci && !tasinamaz(s) && !buyukKurulum(k);
    if (kayitci && !kaydet_) atla(u"kitap_kelime"_s);
    QJsonObject girdi;
    if (kaydet_) {
        girdi = {{u"islem"_s, u"yaz"_s}, {u"sayfa"_s, sayfaDurumu(s)}, {u"kesinti"_s, kesintiJson(s)},
            {u"defter"_s, haritaJson(s.defter)}, {u"kitap"_s, kurulumJson(k)}, {u"kelime"_s, kelimeAyariJson(a)}};
        if (butce != INT_MAX) girdi[u"butce"_s] = butce;
        s.cagrilar = QJsonArray();
        s.cagrilariKaydet = true;
    }
    QString h;
    bool devamVar = false, yeniSurum = false;
    const bool tamam =
        SayfaYazici::sayfayiYaz(s, k.plan(), kelimeIcerigi(k, a), {}, &h, butce, &devamVar, &d, &yeniSurum);
    if (kaydet_) {
        s.cagrilariKaydet = false;
        kaydet(u"kitap_kelime"_s, girdi,
            {{u"donus"_s, tamam}, {u"hata"_s, h}, {u"devamVar"_s, devamVar}, {u"yeniSurum"_s, yeniSurum},
                {u"cagrilar"_s, s.cagrilar}, {u"sayfa"_s, sayfaDurumu(s)}, {u"defter"_s, haritaJson(s.defter)}});
    }
    if (!tamam) qWarning() << "kitapKelimeYaz:" << h;
    if (devam) *devam = devamVar;
    return tamam;
}

// Saf hesap (SayfaYazici::hesapla): sayfanın okunuşu, kayıt (parçalardan), kurulumun planı ve kelime verisi.
inline SayfaYazimi kitapKelimeHesapla(SahteSayfa& s, const Kurulum& k, const KelimeAyari& a)
{
    const bool kaydet_ = kayitci && !buyukKurulum(k);
    if (kayitci && !kaydet_) atla(u"kitap_kelime"_s);
    const QJsonObject girdiSayfa = kaydet_ ? sayfaDurumu(s) : QJsonObject();
    const QJsonObject o = *s.oku(nullptr);
    const QJsonObject oz = o.value(u"properties"_s).toObject();
    const SayfaYazimi y = SayfaYazici::hesapla(k.plan(), EslemeKaydi::parcalardan(oz), o.value(u"blocks"_s).toArray(),
        kelimeIcerigi(k, a), oz);
    if (kaydet_)
        kaydet(u"kitap_kelime"_s,
            {{u"islem"_s, u"hesapla"_s}, {u"sayfa"_s, girdiSayfa}, {u"kitap"_s, kurulumJson(k)}, {u"kelime"_s, kelimeAyariJson(a)}},
            {{u"islemler"_s, dizi(y.islemler)}, {u"yeniKayit"_s, kayitJson(y.yeniKayit)}, {u"eksik"_s, y.eksik},
                {u"etiketler"_s, QJsonArray::fromStringList(y.etiketler)},
                {u"silinenNotlar"_s, QJsonArray::fromStringList(y.silinenNotlar)}});
    return y;
}

// Yayılım (SayfaYazici::kelimeYayilimi, K19): yazılışların geçtiği bölümler, bakışın kitapları ve her ilgili kitabın Okur durumu
// (anytype.sayfa.<kitap> değeri ya da null, okunan bölümler, sayfadaki bölümler) → `kitap_sayfasi` işi alacak kitaplar.
inline QStringList kelimeYayilimi(const Depo& depo, const QSet<QString>& yazilislar,
    const std::function<QList<KitapBolumu>(const QString& katli)>& gecti, const QStringList& bakisKitaplari)
{
    const QStringList r = SayfaYazici::kelimeYayilimi(depo, yazilislar, gecti, bakisKitaplari);
    if (!kayitci) return r;
    QJsonObject gectiJ;
    QSet<QString> kitaplar(bakisKitaplari.begin(), bakisKitaplari.end());
    for (const QJsonValue& y : siraliDizi(yazilislar)) {
        const QList<KitapBolumu> l = gecti ? gecti(y.toString()) : QList<KitapBolumu>();
        gectiJ[y.toString()] = kitapBolumleriJson(l);
        for (const KitapBolumu& kb : l) kitaplar.insert(kb.kitap);
    }
    kitaplar.remove(QString());
    QJsonObject kj;
    for (const QJsonValue& v : siraliDizi(kitaplar)) {
        const QString k = v.toString();
        const auto sayfa = depo.durum(u"anytype.sayfa."_s + k);
        kj[k] = QJsonObject{{u"sayfa"_s, sayfa ? QJsonValue(*sayfa) : QJsonValue()},
            {u"okunan"_s, siraliDizi(okunanBolumler(depo, k))}, {u"sayfadakiler"_s, siraliDizi(defter_kaydi::sayfadakiler(depo, k))}};
    }
    kaydet(u"kitap_kelime"_s,
        {{u"islem"_s, u"yayilim"_s}, {u"yazilislar"_s, siraliDizi(yazilislar)}, {u"gectigiBolumler"_s, gectiJ},
            {u"bakisKitaplari"_s, QJsonArray::fromStringList(bakisKitaplari)}, {u"kitaplar"_s, kj}},
        {{u"kitaplar"_s, QJsonArray::fromStringList(r)}});
    return r;
}

}  // namespace kayitli

// ================================================================================================= Aşama 3: okuma günlüğü

// gunluk.json ve tst_anytype_gunluk (Aşama 3 Görev 2). Dilim sabit Europe/Istanbul (C9); bölüm adları Sözler'in
// başlıklarından (bolumAraligi(i, i)). Beklenen satırlar Ek §4.1 biçiminde, birebir.
inline QTimeZone gunlukDilimi() { return QTimeZone("Europe/Istanbul"); }
inline qint64 gunlukAni(int yil, int ay, int gun, int saat, int dakika, int saniye = 0)
{
    return QDateTime(QDate(yil, ay, gun), QTime(saat, dakika, saniye), gunlukDilimi()).toMSecsSinceEpoch();
}

// Sözler'in 36 bölüm başlığı, külliyattan (app/src/main/assets/herkul).
inline const QStringList& sozlerBasliklari()
{
    kelam::sinama::kulliyatGerek();
    static const QStringList l = [] {
        QStringList r;
        const Kulliyat k(Kaynaklar::herkulKoku());
        if (const auto kitap = k.kitap(u"herkul:risale:sozler"_s))
            for (const BolumBilgisi& b : k.bolumler(*kitap)) r << b.baslik;
        return r;
    }();
    return l;
}
// Sözler'in 36 bölümünün metin uzunluğu (Bolum::metin.size(), UTF-16), külliyattan; ozellikler.json'da Android kendi
// külliyatıyla karşılaştırır.
inline const QList<int>& sozlerBolumUzunluklari()
{
    kelam::sinama::kulliyatGerek();
    static const QList<int> l = [] {
        QList<int> r;
        const Kulliyat k(Kaynaklar::herkulKoku());
        if (const auto kitap = k.kitap(u"herkul:risale:sozler"_s))
            for (int i = 0; i < k.bolumler(*kitap).size(); ++i) r << int(k.bolum(*kitap, i).metin.size());
        return r;
    }();
    return l;
}
inline QList<Bolum> basliklardanBolumler(const QStringList& basliklar)
{
    QList<Bolum> l;
    for (qsizetype i = 0; i < basliklar.size(); ++i) l << Bolum{int(i), basliklar[i], {}, {}};
    return l;
}

struct GunlukOrnegi {
    QString ad;
    GunlukKatkilari katkilar;
    QList<qint64> bitirmeler;
    QList<GunlukAyi> beklenen;
    QByteArray dilimAdi = "Europe/Istanbul";   // hesaplayan cihazın dilimi (IANA); çoğu örnekte gunlukDilimi()
    QTimeZone dilim() const { return QTimeZone(dilimAdi); }
};

inline QList<GunlukOrnegi> gunlukOrnekleri()
{
    constexpr qint64 SN = 1000, DK = 60 * SN, SA = 60 * DK;
    const QString A = cihazOzeti(u"cihazA"_s), B = cihazOzeti(u"cihazB"_s);
    const auto an = [](int yil, int ay, int gun, int saat, int dakika) { return gunlukAni(yil, ay, gun, saat, dakika); };
    const auto k = [](qint64 sure, qint64 bas, int basBolum, qint64 son, int sonBolum) {
        return GunKatkisi{sure, bas, basBolum, son, sonBolum};
    };
    const qint64 geceYarisi = QDateTime(QDate(2026, 12, 14), QTime(21, 30), QTimeZone::UTC).toMSecsSinceEpoch();
    return {
        {u"tek_gun"_s, {{u"2026-12-14"_s, {{A, k(35 * DK, an(2026, 12, 14, 9, 0), 1, an(2026, 12, 14, 9, 40), 2)}}}}, {},
            {{u"2026-12"_s, {u"14 Ara 2026 · 35 dk · 2. Söz → 3. Söz"_s}}}},
        {u"iki_cihaz_ayni_gun"_s,
            {{u"2026-12-15"_s, {{A, k(40 * DK, an(2026, 12, 15, 8, 0), 2, an(2026, 12, 15, 8, 45), 2)},
                                  {B, k(30 * DK, an(2026, 12, 15, 20, 0), 2, an(2026, 12, 15, 20, 35), 2)}}}},
            {}, {{u"2026-12"_s, {u"15 Ara 2026 · 1 sa 10 dk · 3. Söz"_s}}}},
        // Gün eşiği bütün cihazların ham toplamına: 40 + 19 sn yazılmaz, 30 + 30 sn yazılır.
        {u"esik_alti"_s,
            {{u"2026-12-14"_s, {{A, k(40 * SN, an(2026, 12, 14, 9, 0), 1, an(2026, 12, 14, 9, 1), 1)},
                                  {B, k(19 * SN, an(2026, 12, 14, 10, 0), 1, an(2026, 12, 14, 10, 1), 1)}}},
                {u"2026-12-16"_s, {{A, k(30 * SN, an(2026, 12, 16, 9, 0), 3, an(2026, 12, 16, 9, 1), 3)},
                                      {B, k(30 * SN, an(2026, 12, 16, 10, 0), 3, an(2026, 12, 16, 10, 1), 3)}}}},
            {}, {{u"2026-12"_s, {u"16 Ara 2026 · 1 dk · 4. Söz"_s}}}},
        // Bitirme günü eşiğin altında da yazılır; süre parçası yuvarlanmış dakikaya göre (45 sn → 1 dk, K11).
        {u"bitirme_gunu_esik_alti"_s,
            {{u"2027-01-02"_s, {{A, k(45 * SN, an(2027, 1, 2, 9, 59), 32, an(2027, 1, 2, 10, 0), 32)}}}},
            {an(2027, 1, 2, 10, 0)}, {{u"2027-01"_s, {u"2 Oca 2027 · 1 dk · 33. Söz · Kitabı bitirdin"_s}}}},
        // Bitirme 2026-12-14T21:30:00Z: İstanbul'da 15 Ara 00:30 → "Kitabı bitirdin" 15 Ara satırında (C9).
        {u"bitirme_gece_yarisi"_s,
            {{u"2026-12-14"_s, {{A, k(50 * DK, an(2026, 12, 14, 21, 0), 31, an(2026, 12, 14, 23, 55), 32)}}},
                {u"2026-12-15"_s, {{A, k(10 * DK, an(2026, 12, 15, 0, 20), 32, an(2026, 12, 15, 0, 30), 32)}}}},
            {geceYarisi},
            {{u"2026-12"_s, {u"14 Ara 2026 · 50 dk · 32. Söz → 33. Söz"_s, u"15 Ara 2026 · 10 dk · 33. Söz · Kitabı bitirdin"_s}}}},
        {u"ikinci_okuma"_s,
            {{u"2026-03-10"_s, {{A, k(25 * DK, an(2026, 3, 10, 21, 30), 32, an(2026, 3, 10, 22, 0), 32)}}},
                {u"2027-01-02"_s, {{B, k(2 * SA, an(2027, 1, 2, 15, 0), 31, an(2027, 1, 2, 18, 0), 32)}}}},
            {an(2026, 3, 10, 22, 0), an(2027, 1, 2, 18, 0)},
            {{u"2026-03"_s, {u"10 Mar 2026 · 25 dk · 33. Söz · Kitabı bitirdin"_s}},
                {u"2027-01"_s, {u"2 Oca 2027 · 2 sa · 32. Söz → 33. Söz · Kitabı bitirdin (2. okuma)"_s}}}},
        // Bölümsüz eski katkı en erken başlayıp en geç bitse de satırın uçlarını silmez (K10); süresi toplama girer.
        {u"bolumsuz_eski_kayit"_s,
            {{u"2026-12-17"_s, {{A, k(10 * DK, an(2026, 12, 17, 7, 0), -1, an(2026, 12, 17, 23, 0), -1)},
                                  {B, k(10 * DK, an(2026, 12, 17, 9, 0), 2, an(2026, 12, 17, 9, 30), 4)}}}},
            {}, {{u"2026-12"_s, {u"17 Ara 2026 · 20 dk · 3. Söz → 5. Söz"_s}}}},
        // Yalnız başlangıç, yalnız bitiş, hiçbiri; aralık dışı bölüm sırası adsız.
        {u"bir_uc_bilinmiyor"_s,
            {{u"2026-12-18"_s, {{A, k(15 * DK, an(2026, 12, 18, 9, 0), 5, an(2026, 12, 18, 9, 15), -1)}}},
                {u"2026-12-19"_s, {{A, k(12 * DK, an(2026, 12, 19, 9, 0), -1, an(2026, 12, 19, 9, 15), 6)}}},
                {u"2026-12-20"_s, {{A, k(8 * DK, an(2026, 12, 20, 9, 0), -1, an(2026, 12, 20, 9, 15), -1)}}},
                {u"2026-12-21"_s, {{A, k(5 * DK, an(2026, 12, 21, 9, 0), 99, an(2026, 12, 21, 9, 15), 36)}}}},
            {},
            {{u"2026-12"_s, {u"18 Ara 2026 · 15 dk · 6. Söz"_s, u"19 Ara 2026 · 12 dk · 7. Söz"_s, u"20 Ara 2026 · 8 dk"_s,
                                u"21 Ara 2026 · 5 dk"_s}}}},
        {u"saat_tam"_s,
            {{u"2026-12-22"_s, {{A, k(2 * SA, an(2026, 12, 22, 9, 0), 10, an(2026, 12, 22, 11, 0), 10)}}},
                {u"2026-12-23"_s, {{A, k(59 * DK + 31 * SN, an(2026, 12, 23, 9, 0), 10, an(2026, 12, 23, 10, 0), 10)}}},
                {u"2026-12-24"_s, {{A, k(SA + 29 * DK + 30 * SN, an(2026, 12, 24, 9, 0), 10, an(2026, 12, 24, 10, 30), 10)}}}},
            {},
            {{u"2026-12"_s, {u"22 Ara 2026 · 2 sa · 11. Söz"_s, u"23 Ara 2026 · 1 sa · 11. Söz"_s,
                                u"24 Ara 2026 · 1 sa 30 dk · 11. Söz"_s}}}},
        {u"sure_29_sn"_s,
            {{u"2026-12-25"_s, {{A, k(29 * SN, an(2026, 12, 25, 9, 0), 32, an(2026, 12, 25, 9, 1), 32)}}}},
            {an(2026, 12, 25, 9, 1)}, {{u"2026-12"_s, {u"25 Ara 2026 · 33. Söz · Kitabı bitirdin"_s}}}},
        {u"sure_31_sn"_s,
            {{u"2026-12-26"_s, {{A, k(31 * SN, an(2026, 12, 26, 9, 0), 32, an(2026, 12, 26, 9, 1), 32)}}}},
            {an(2026, 12, 26, 9, 1)}, {{u"2026-12"_s, {u"26 Ara 2026 · 1 dk · 33. Söz · Kitabı bitirdin"_s}}}},
        {u"ay_gecisi"_s,
            {{u"2026-11-30"_s, {{A, k(20 * DK, an(2026, 11, 30, 22, 0), 0, an(2026, 11, 30, 22, 30), 1)}}},
                {u"2026-12-01"_s, {{A, k(15 * DK, an(2026, 12, 1, 9, 0), 1, an(2026, 12, 1, 9, 15), 1)}}},
                {u"2026-12-31"_s, {{A, k(30 * DK, an(2026, 12, 31, 23, 0), 2, an(2026, 12, 31, 23, 40), 3)}}},
                {u"2027-01-01"_s, {{A, k(45 * DK, an(2027, 1, 1, 10, 0), 3, an(2027, 1, 1, 10, 50), 3)}}}},
            {},
            {{u"2026-11"_s, {u"30 Kas 2026 · 20 dk · 1. Söz → 2. Söz"_s}},
                {u"2026-12"_s, {u"1 Ara 2026 · 15 dk · 2. Söz"_s, u"31 Ara 2026 · 30 dk · 3. Söz → 4. Söz"_s}},
                {u"2027-01"_s, {u"1 Oca 2027 · 45 dk · 4. Söz"_s}}}},
        // Geç eşitlenen geçmiş günler (B'nin 28 Kas ve 12 Ara'sı) kendi tarihlerinin yerine girer.
        {u"gec_gelen_gecmis_gun"_s,
            {{u"2026-11-28"_s, {{B, k(20 * DK, an(2026, 11, 28, 9, 0), 0, an(2026, 11, 28, 9, 30), 0)}}},
                {u"2026-12-10"_s, {{A, k(30 * DK, an(2026, 12, 10, 9, 0), 1, an(2026, 12, 10, 9, 40), 1)}}},
                {u"2026-12-12"_s, {{B, k(15 * DK, an(2026, 12, 12, 9, 0), 1, an(2026, 12, 12, 9, 20), 2)}}},
                {u"2026-12-14"_s, {{A, k(25 * DK, an(2026, 12, 14, 9, 0), 2, an(2026, 12, 14, 9, 30), 2)}}}},
            {},
            {{u"2026-11"_s, {u"28 Kas 2026 · 20 dk · 1. Söz"_s}},
                {u"2026-12"_s, {u"10 Ara 2026 · 30 dk · 2. Söz"_s, u"12 Ara 2026 · 15 dk · 2. Söz → 3. Söz"_s,
                                   u"14 Ara 2026 · 25 dk · 3. Söz"_s}}}},
        // Bitirme anı (14 Ara 23:55) hiçbir katkının aralığında değil (bitiren oturumun okuma kaydı bu cihaza gelmemiş;
        // 15 Ara'nın katkısı 00:05'te başlıyor): gün hesaplayan cihazın diliminden, 14 Ara katkısız bitirme günüdür, süresiz
        // satır olur (I1).
        {u"katkisiz_bitirme_gunu"_s,
            {{u"2026-12-15"_s, {{A, k(20 * DK, an(2026, 12, 15, 0, 5), 32, an(2026, 12, 15, 0, 25), 32)}}}},
            {an(2026, 12, 14, 23, 55)},
            {{u"2026-12"_s, {u"14 Ara 2026 · Kitabı bitirdin"_s, u"15 Ara 2026 · 20 dk · 33. Söz"_s}}}},
        // A3-15. Gece yarısını aşan oturum: 14 Ara 23:50'de başlar, 23:55'te bitirir, 00:10'da kapanır; katkı oturum sonunun
        // gününe (15 Ara) yazılmıştır. Bitirme anı katkının aralığında: gün katkının günüdür, satır bölünmez.
        {u"bitirme_katki_araliginda"_s,
            {{u"2026-12-15"_s, {{A, k(20 * DK, an(2026, 12, 14, 23, 50), 32, an(2026, 12, 15, 0, 10), 32)}}}},
            {an(2026, 12, 14, 23, 55)}, {{u"2026-12"_s, {u"15 Ara 2026 · 20 dk · 33. Söz · Kitabı bitirdin"_s}}}},
        // A3-15. Aralığın iki ucu da dahil: bitirme tam basZaman'da (ilk) ve tam sonZaman'da (ikinci); bir ms dışarıdaki
        // (üçüncü: 16 Ara'nın katkısı 00:00:00.001'de başlıyor, bitirme 00:00:00.000) dilimden, yine 16 Ara.
        {u"bitirme_aralik_uclari"_s,
            {{u"2026-03-02"_s, {{A, k(20 * DK, an(2026, 3, 1, 23, 50), 32, an(2026, 3, 2, 0, 10), 32)}}},
                {u"2026-07-02"_s, {{A, k(20 * DK, an(2026, 7, 1, 23, 40), 32, an(2026, 7, 1, 23, 59), 32)}}},
                {u"2026-12-17"_s, {{A, k(20 * DK, an(2026, 12, 16, 0, 0) + 1, 32, an(2026, 12, 16, 0, 30), 32)}}}},
            {an(2026, 3, 1, 23, 50), an(2026, 7, 1, 23, 59), an(2026, 12, 16, 0, 0)},
            {{u"2026-03"_s, {u"2 Mar 2026 · 20 dk · 33. Söz · Kitabı bitirdin"_s}},
                {u"2026-07"_s, {u"2 Tem 2026 · 20 dk · 33. Söz · Kitabı bitirdin (2. okuma)"_s}},
                {u"2026-12"_s, {u"16 Ara 2026 · Kitabı bitirdin (3. okuma)"_s, u"17 Ara 2026 · 20 dk · 33. Söz"_s}}}},
        // A3-15. Bitirme iki katkının aralığında (iki cihaz aynı anda açık, gün anahtarları ayrı): en erken gün.
        {u"bitirme_iki_katkida_en_erken_gun"_s,
            {{u"2026-12-30"_s, {{A, k(30 * DK, an(2026, 12, 30, 23, 0), 31, an(2026, 12, 31, 0, 30), 32)}}},
                {u"2026-12-31"_s, {{B, k(40 * DK, an(2026, 12, 30, 23, 30), 32, an(2026, 12, 31, 1, 0), 32)}}}},
            {an(2026, 12, 31, 0, 15)},
            {{u"2026-12"_s, {u"30 Ara 2026 · 30 dk · 32. Söz → 33. Söz · Kitabı bitirdin"_s, u"31 Ara 2026 · 40 dk · 33. Söz"_s}}}},
        // A3-15. Başlangıcı bilinmeyen katkı (basZaman 0; eski kayıt) aralık vermez: [0, sonZaman] kendinden önceki her
        // bitirmeyi üstüne alırdı. Bitirme (9 Haz 12:00) dilimden kendi gününe düşer, 10 Haz'ın satırına değil.
        {u"bitirme_baslangici_bilinmeyen_katki"_s,
            {{u"2026-06-10"_s, {{A, k(20 * DK, 0, 32, an(2026, 6, 10, 9, 0), 32)}}}}, {an(2026, 6, 9, 12, 0)},
            {{u"2026-06"_s, {u"9 Haz 2026 · Kitabı bitirdin"_s, u"10 Haz 2026 · 20 dk · 33. Söz"_s}}}},
        // A3-15, iki saat dilimi. Bitirme 2026-12-31T22:30:00Z; telefon (İstanbul, 1 Oca 01:30) katkısını 2027-01-01'e yazmış.
        // Hesaplayan cihaz İstanbul'da da Amsterdam'da da (orada 31 Ara 23:30) aynı tek satırı yazar: gün katkının günü.
        {u"iki_dilim_istanbul"_s,
            {{u"2027-01-01"_s, {{B, k(10 * DK, 1'798'755'600'000, 32, 1'798'756'200'000, 32)}}}}, {1'798'756'200'000},
            {{u"2027-01"_s, {u"1 Oca 2027 · 10 dk · 33. Söz · Kitabı bitirdin"_s}}}},
        {u"iki_dilim_amsterdam"_s,
            {{u"2027-01-01"_s, {{B, k(10 * DK, 1'798'755'600'000, 32, 1'798'756'200'000, 32)}}}}, {1'798'756'200'000},
            {{u"2027-01"_s, {u"1 Oca 2027 · 10 dk · 33. Söz · Kitabı bitirdin"_s}}}, "Europe/Amsterdam"},
        // Yaz saati uygulayan dilim (Amsterdam), katkısız bitirmeler: 2026-03-29T22:30Z yaz saatinde (UTC+2) 30 Mar 00:30;
        // 2026-10-25T22:30Z kış saatinde (UTC+1) 25 Eki 23:30. Sabit ofsetle hesaplayan istemci birini kaçırır.
        {u"yaz_saati_dilimi"_s, {},
            {QDateTime(QDate(2026, 3, 29), QTime(22, 30), QTimeZone::UTC).toMSecsSinceEpoch(),
                QDateTime(QDate(2026, 10, 25), QTime(22, 30), QTimeZone::UTC).toMSecsSinceEpoch()},
            {{u"2026-03"_s, {u"30 Mar 2026 · Kitabı bitirdin"_s}}, {u"2026-10"_s, {u"25 Eki 2026 · Kitabı bitirdin (2. okuma)"_s}}},
            "Europe/Amsterdam"},
        // Aralık dışı ama eksi olmayan bölüm sırası (99; kitap 36 bölüm) "bilinen bölüm"dür: en erken başlayan A ucu alır, adı
        // yoktur; başlangıç B'nin bölümüne (5. Söz) düşmez. Bitiş en geç biten B'nin.
        {u"aralik_disi_bolum_ucu_alir"_s,
            {{u"2026-12-29"_s, {{A, k(10 * DK, an(2026, 12, 29, 9, 0), 99, an(2026, 12, 29, 9, 30), 2)},
                                  {B, k(10 * DK, an(2026, 12, 29, 10, 0), 4, an(2026, 12, 29, 11, 0), 5)}}}},
            {}, {{u"2026-12"_s, {u"29 Ara 2026 · 20 dk · 6. Söz"_s}}}},
        // Eşit basZaman ve eşit sonZaman: cihaz özeti sırasında ilki kazanır (B = 2c9f7264… < A = f482c751…); iki uçta da
        // B'nin bölümü (M2).
        {u"esit_zaman"_s,
            {{u"2026-12-27"_s, {{A, k(20 * DK, an(2026, 12, 27, 9, 0), 4, an(2026, 12, 27, 10, 0), 6)},
                                  {B, k(15 * DK, an(2026, 12, 27, 9, 0), 2, an(2026, 12, 27, 10, 0), 8)}}}},
            {}, {{u"2026-12"_s, {u"27 Ara 2026 · 35 dk · 3. Söz → 9. Söz"_s}}}},
        // Aynı güne iki bitirme (24 sa birleşmesinden geçmemiş girdi): sonuncunun okuma sırası yazılır (M2).
        {u"ayni_gune_iki_bitirme"_s,
            {{u"2026-12-28"_s, {{A, k(30 * DK, an(2026, 12, 28, 22, 0), 32, an(2026, 12, 28, 23, 30), 32)}}}},
            {an(2026, 12, 28, 0, 30), an(2026, 12, 28, 23, 30)},
            {{u"2026-12"_s, {u"28 Ara 2026 · 30 dk · 33. Söz · Kitabı bitirdin (2. okuma)"_s}}}},
    };
}

// Katkıların birleşmesi (A3-19, Ek §6): gün × cihaz katkısı iki yanda da varsa SÜRESİ BÜYÜK olan, eşitse yereldeki; yalnız
// birindeyse o. `yerel` cihazın okuma_kaydi'sindeki bütün cihazların satırlarıdır (öbür cihazınki bayat olabilir).
struct BirlesimOrnegi {
    QString ad;
    GunlukKatkilari yerel, kayitta, beklenen;
};

inline QList<BirlesimOrnegi> birlesimOrnekleri()
{
    constexpr qint64 DK = 60'000;
    const QString A = cihazOzeti(u"cihazA"_s), B = cihazOzeti(u"cihazB"_s);
    const auto an = [](int gun, int saat, int dakika) { return gunlukAni(2026, 12, gun, saat, dakika); };
    const auto k = [](qint64 sure, qint64 bas, int basBolum, qint64 son, int sonBolum) {
        return GunKatkisi{sure, bas, basBolum, son, sonBolum};
    };
    const QString G12 = u"2026-12-12"_s, G14 = u"2026-12-14"_s, G16 = u"2026-12-16"_s;
    const GunKatkisi kisa = k(10 * DK, an(14, 9, 0), 1, an(14, 9, 10), 1), uzun = k(50 * DK, an(14, 9, 0), 1, an(14, 9, 55), 2);
    const GunKatkisi esit = k(50 * DK, an(14, 9, 5), 1, an(14, 10, 0), 3);
    const GunKatkisi b14 = k(7 * DK, an(14, 21, 0), 2, an(14, 21, 7), 2), b14Uzun = k(20 * DK, an(14, 21, 0), 2, an(14, 21, 25), 3);
    const GunKatkisi b12 = k(3 * DK, an(12, 8, 0), 0, an(12, 8, 3), 0), a16 = k(5 * DK, an(16, 8, 0), 3, an(16, 8, 5), 3);
    return {
        // Öbür cihazın yereldeki bayat kopyası kayıttaki uzun süreyi ezmez.
        {u"birlesim_kayittaki_uzun"_s, {{G14, {{A, kisa}}}}, {{G14, {{A, uzun}}}}, {{G14, {{A, uzun}}}}},
        {u"birlesim_yereldeki_uzun"_s, {{G14, {{A, uzun}}}}, {{G14, {{A, kisa}}}}, {{G14, {{A, uzun}}}}},
        // Süre eşit, öbür alanlar farklı: yereldeki.
        {u"birlesim_esit_sure_yerel"_s, {{G14, {{A, esit}}}}, {{G14, {{A, uzun}}}}, {{G14, {{A, esit}}}}},
        // Yalnız bir yanda olan gün ve cihaz aynen girer.
        {u"birlesim_yalniz_birinde"_s, {{G14, {{A, uzun}}}, {G16, {{A, a16}}}}, {{G12, {{B, b12}}}, {G14, {{B, b14}}}},
            {{G12, {{B, b12}}}, {G14, {{A, uzun}, {B, b14}}}, {G16, {{A, a16}}}}},
        // Aynı günde cihaz cihaz: B'nin yerelinde A bayat, kendi günü kayıttakinden uzun.
        {u"birlesim_cihaz_cihaz"_s, {{G14, {{A, kisa}, {B, b14Uzun}}}}, {{G14, {{A, uzun}, {B, b14}}}},
            {{G14, {{A, uzun}, {B, b14Uzun}}}}},
        {u"birlesim_bos_yerel"_s, {}, {{G14, {{A, uzun}}}}, {{G14, {{A, uzun}}}}},
        {u"birlesim_bos_kayit"_s, {{G14, {{A, kisa}}}}, {}, {{G14, {{A, kisa}}}}},
    };
}

// gunluk.json biçimi: katkı alanları yapının adlarıyla, varsayılan değerli alan yazılmaz (sure 0, zaman 0, bölüm −1).
inline QJsonObject gunKatkisiJson(const GunKatkisi& g)
{
    QJsonObject o;
    if (g.sure != 0) o[u"sure"_s] = g.sure;
    if (g.basZaman != 0) o[u"basZaman"_s] = g.basZaman;
    if (g.basBolum != -1) o[u"basBolum"_s] = g.basBolum;
    if (g.sonZaman != 0) o[u"sonZaman"_s] = g.sonZaman;
    if (g.sonBolum != -1) o[u"sonBolum"_s] = g.sonBolum;
    return o;
}
inline QJsonObject gunlukKatkilariJson(const GunlukKatkilari& k)
{
    QJsonObject o;
    for (auto g = k.cbegin(); g != k.cend(); ++g) {
        QJsonObject c;
        for (auto it = g.value().cbegin(); it != g.value().cend(); ++it) c[it.key()] = gunKatkisiJson(it.value());
        o[g.key()] = c;
    }
    return o;
}
inline QJsonArray gunlukAylariJson(const QList<GunlukAyi>& aylar)
{
    QJsonArray a;
    for (const GunlukAyi& x : aylar)
        a << QJsonObject{{u"ay"_s, x.ay}, {u"satirlar"_s, QJsonArray::fromStringList(x.satirlar)}};
    return a;
}

// ================================================================================================= Aşama 3: kitap özellikleri

// ozellikler.json ve tst_anytype_ozellikler (Aşama 3 Görev 3; Ek §4.2, §4.3). Anlar UTC; bölüm uzunlukları Sözler'inkiler.
inline qint64 utcAni(int yil, int ay, int gun, int saat, int dakika)
{
    return QDateTime(QDate(yil, ay, gun), QTime(saat, dakika), QTimeZone::UTC).toMSecsSinceEpoch();
}

struct OzellikOrnegi {
    QString ad;
    OzellikGirdisi girdi;
    QJsonObject beklenen;               // kitapOzellikleri(girdi).ozellikler
    QList<Bitirme> beklenenBitirmeler;   // kitapOzellikleri(girdi).bitirmeler
};

inline QList<OzellikOrnegi> ozellikOrnekleri()
{
    constexpr qint64 DK = 60'000, SA = 60 * DK;
    const QList<int>& L = sozlerBolumUzunluklari();
    const auto an = utcAni;
    const auto rfc = [](qint64 ms) { return QJsonValue(kisa_tarih::rfc3339(ms)); };
    // Bölümler sırayla okunur: i. bölüm `bas + i saat`te (ilk = son); `atla`dakiler okunmamış.
    const auto sirayla = [&](qint64 bas, const QSet<int>& atla) {
        QList<OkunanBolumKaydi> l;
        for (int i = 0; i < L.size(); ++i)
            if (!atla.contains(i)) l << OkunanBolumKaydi{i, bas + i * SA, bas + i * SA};
        return l;
    };
    // Kayıttaki bitirmeler eski biçimde (yalnız an, bölüm −1); bölümlü bitirme örnekte ayrıca verilir.
    const auto girdi = [&](const QList<OkunanBolumKaydi>& okunan, const QList<qint64>& bitirmeler, double ilerleme,
                           qint64 sonOkuma) {
        OzellikGirdisi g;
        g.bolumUzunluklari = L;
        g.okunan = okunan;
        for (qint64 b : bitirmeler) g.bitirmeler << Bitirme{b, -1};
        g.kitap.kimlik = u"herkul:risale:sozler"_s;
        g.kitap.ilerleme = ilerleme;
        g.kitap.sonOkuma = sonOkuma;
        return g;
    };
    // Beklenen özellikler: varsayılanların üstüne `ek` (değeri QJsonValue::Undefined olan anahtar çıkarılır).
    const auto ozellik = [](std::initializer_list<std::pair<QString, QJsonValue>> ek) {
        QJsonObject o{{u"okur_ilerleme"_s, 0}, {u"okur_okuma_sayisi"_s, 0}, {u"okur_favori"_s, false},
            {u"okur_not_sayisi"_s, 0}, {u"okur_vurgu_sayisi"_s, 0}, {u"okur_yer_imi_sayisi"_s, 0},
            {u"okur_kelime_sayisi"_s, 0}, {u"okur_durum"_s, u"Okunuyor"_s}};
        for (const auto& [k, v] : ek) {
            if (v.isUndefined()) o.remove(k);
            else o[k] = v;
        }
        return o;
    };
    const QString A = cihazOzeti(u"cihazA"_s), B = cihazOzeti(u"cihazB"_s);
    QList<OzellikOrnegi> l;

    // %89,98 (13., 33., 34. bölüm okunmadı) bitirme değil; %90,19 (13. yerine 18.) bitirme. Bitirme anı sayılan
    // kayıtların en büyük `son`'u: en son okunan 35. bölüm değil, sonradan yeniden açılan 5. bölüm.
    {
        const qint64 bas = an(2026, 12, 1, 8, 0);
        l << OzellikOrnegi{u"yuzde_doksan_metin_bitirmedir_89"_s,
            girdi(sirayla(bas, {13, 33, 34}), {}, 0.9, an(2026, 12, 2, 19, 30)),
            ozellik({{u"okur_ilerleme"_s, 90}, {u"okur_baslama"_s, rfc(bas)},
                {u"okur_son_okuma"_s, rfc(an(2026, 12, 2, 19, 30))}}),
            {}};
        QList<OkunanBolumKaydi> okunan = sirayla(bas, {18, 33, 34});
        okunan[5].son = an(2026, 12, 3, 21, 15);
        l << OzellikOrnegi{u"yuzde_doksan_metin_bitirmedir_90"_s, girdi(okunan, {}, 0.97, an(2026, 12, 3, 21, 20)),
            ozellik({{u"okur_ilerleme"_s, 97}, {u"okur_baslama"_s, rfc(bas)},
                {u"okur_son_okuma"_s, rfc(an(2026, 12, 3, 21, 20))}, {u"okur_bitirme"_s, rfc(an(2026, 12, 3, 21, 15))},
                {u"okur_okuma_sayisi"_s, 1}, {u"okur_durum"_s, u"Bitti"_s}}),
            {{an(2026, 12, 3, 21, 15), 5}}};
    }
    // Yalnız son iki bölüm (%5,7): ilerleme 100 olsa da bitirme değil.
    l << OzellikOrnegi{u"sona_atlamak_bitirme_degil"_s,
        girdi({{34, an(2026, 12, 5, 10, 0), an(2026, 12, 5, 10, 0)}, {35, an(2026, 12, 5, 10, 5), an(2026, 12, 5, 10, 5)}},
            {}, 1.0, an(2026, 12, 5, 10, 6)),
        ozellik({{u"okur_ilerleme"_s, 100}, {u"okur_baslama"_s, rfc(an(2026, 12, 5, 10, 0))},
            {u"okur_son_okuma"_s, rfc(an(2026, 12, 5, 10, 6))}}),
        {}};
    // Son bölüm (%2,5) okunmadan %97,5: bitirme, anı 34. bölümün `son`'u.
    l << OzellikOrnegi{u"kucuk_son_bolum_okunmadan_bitirme"_s,
        girdi(sirayla(an(2026, 11, 1, 8, 0), {35}), {}, 0.98, an(2026, 11, 2, 18, 0)),
        ozellik({{u"okur_ilerleme"_s, 98}, {u"okur_baslama"_s, rfc(an(2026, 11, 1, 8, 0))},
            {u"okur_son_okuma"_s, rfc(an(2026, 11, 2, 18, 0))}, {u"okur_bitirme"_s, rfc(an(2026, 11, 2, 18, 0))},
            {u"okur_okuma_sayisi"_s, 1}, {u"okur_durum"_s, u"Bitti"_s}}),
        {{an(2026, 11, 2, 18, 0), 34}}};
    // İlk bitirme 10 Mar 2026; 35. bölüm dışındakilerin `son`'u 2 Oca 2027'de ilerledi (%97,5): ikinci bitirme.
    {
        QList<OkunanBolumKaydi> okunan;
        for (int i = 0; i < L.size(); ++i)
            okunan << OkunanBolumKaydi{i, an(2026, 2, 1, 8, 0) + i * SA,
                i == 35 ? an(2026, 3, 10, 22, 0) : an(2027, 1, 2, 8, 0) + i * 15 * DK};
        l << OzellikOrnegi{u"ikinci_okuma_ikinci_bitirme"_s,
            girdi(okunan, {an(2026, 3, 10, 22, 0)}, 0.99, an(2027, 1, 2, 16, 40)),
            ozellik({{u"okur_ilerleme"_s, 99}, {u"okur_baslama"_s, rfc(an(2026, 2, 1, 8, 0))},
                {u"okur_son_okuma"_s, rfc(an(2027, 1, 2, 16, 40))}, {u"okur_bitirme"_s, rfc(an(2027, 1, 2, 16, 30))},
                {u"okur_okuma_sayisi"_s, 2}, {u"okur_durum"_s, u"Bitti"_s}}),
            {{an(2026, 3, 10, 22, 0), -1}, {an(2027, 1, 2, 16, 30), 34}}};
    }
    // İki cihazın 5 saat arayla bulduğu aynı bitirme: erkeni kalır. Bitirmeden sonra yalnız son iki bölüm (%5,7)
    // ilerledi: yeni bitirme yok, Durum Bitti.
    {
        const qint64 b1 = an(2026, 12, 20, 10, 0);
        QList<OkunanBolumKaydi> okunan = sirayla(an(2026, 12, 19, 0, 0), {});
        okunan[34].son = b1 + 2 * SA;
        okunan[35].son = b1 + 3 * SA;
        l << OzellikOrnegi{u"yirmi_dort_saatte_tek_bitirme"_s, girdi(okunan, {b1 + 5 * SA, b1}, 1.0, b1 + 3 * SA),
            ozellik({{u"okur_ilerleme"_s, 100}, {u"okur_baslama"_s, rfc(an(2026, 12, 19, 0, 0))},
                {u"okur_son_okuma"_s, rfc(b1 + 3 * SA)}, {u"okur_bitirme"_s, rfc(b1)}, {u"okur_okuma_sayisi"_s, 1},
                {u"okur_durum"_s, u"Bitti"_s}}),
            {{b1, -1}}};
        // Bitirmeden 18,5 saat sonra yeniden %100: 24 saat içinde ikinci bitirme yok; bitirmeden sonraki oran ≥ %90
        // olduğundan Durum Bitti (A3-7).
        QList<OkunanBolumKaydi> yeniden;
        for (int i = 0; i < L.size(); ++i) yeniden << OkunanBolumKaydi{i, an(2026, 12, 1, 8, 0) + i * SA, b1 + SA + i * 30 * DK};
        l << OzellikOrnegi{u"yirmi_dort_saatte_tek_bitirme_yeniden"_s, girdi(yeniden, {b1}, 1.0, b1 + SA + 35 * 30 * DK),
            ozellik({{u"okur_ilerleme"_s, 100}, {u"okur_baslama"_s, rfc(an(2026, 12, 1, 8, 0))},
                {u"okur_son_okuma"_s, rfc(b1 + SA + 35 * 30 * DK)}, {u"okur_bitirme"_s, rfc(b1)},
                {u"okur_okuma_sayisi"_s, 1}, {u"okur_durum"_s, u"Bitti"_s}}),
            {{b1, -1}}};
    }
    // Bitirme kuyruğu (A3-6): Sözler sırayla okunur; bitirme Lemeât'ın (33.) ilk açılışında (%94,3) kayda girdi. Sonra
    // Lemeât'ın son'u ilerler, Konferans (34.) ve Fihrist (35.) ilk kez okunur: bitirmeden sonra son'u ilerleyenler
    // %10,9, ama ilk kez okunan kuyruk Durum'a girmez → %5,3, Bitti. Yeni bitirme yok (%10,9 < %90).
    {
        const qint64 bas = an(2026, 12, 1, 8, 0), b1 = bas + 33 * SA;
        QList<OkunanBolumKaydi> okunan = sirayla(bas, {});
        okunan[33].son = b1 + 3 * SA;
        okunan[34].ilk = okunan[34].son = b1 + 4 * SA;
        okunan[35].ilk = okunan[35].son = b1 + 5 * SA;
        l << OzellikOrnegi{u"durum_bitirme_kuyrugu"_s, girdi(okunan, {b1}, 1.0, b1 + 5 * SA),
            ozellik({{u"okur_ilerleme"_s, 100}, {u"okur_baslama"_s, rfc(bas)}, {u"okur_son_okuma"_s, rfc(b1 + 5 * SA)},
                {u"okur_bitirme"_s, rfc(b1)}, {u"okur_okuma_sayisi"_s, 1}, {u"okur_durum"_s, u"Bitti"_s}}),
            {{b1, -1}}};
    }
    // Eşiği geçen bölümün devamı (Görev 4; Görev 3 denetimi I1'in ikinci yarısı): Yirmi Beşinci Söz (24., tek başına
    // %13,6) dışındakiler okunmuş (%86,4). 24. açılınca %100: bitirme anı onun ilk açılışı, bölümü 24. Sonra 24.'nün son'u
    // beş gün ilerler: bitirmeden sonra ilerleyen %13,6 ≥ %10, ama eşiği geçen bölümün devamı yeniden okuma değil → Bitti.
    // Bitirmenin bölümü bilinmiyorsa (eski biçimli kayıt) aynı okuma Okunuyor kalır.
    {
        const qint64 bas = an(2026, 11, 1, 8, 0), b1 = an(2026, 11, 20, 20, 0), sonra = b1 + 5 * 24 * SA;
        QList<OkunanBolumKaydi> okunan = sirayla(bas, {24});
        okunan << OkunanBolumKaydi{24, b1, b1};
        l << OzellikOrnegi{u"esigi_gecen_bolum_bitirmeye_yazilir"_s, girdi(okunan, {}, 0.9, b1),
            ozellik({{u"okur_ilerleme"_s, 90}, {u"okur_baslama"_s, rfc(bas)}, {u"okur_son_okuma"_s, rfc(b1)},
                {u"okur_bitirme"_s, rfc(b1)}, {u"okur_okuma_sayisi"_s, 1}, {u"okur_durum"_s, u"Bitti"_s}}),
            {{b1, 24}}};
        okunan.last().son = sonra;
        OzellikGirdisi g = girdi(okunan, {}, 1.0, sonra);
        g.bitirmeler = {{b1, 24}};
        l << OzellikOrnegi{u"durum_esigi_gecen_bolumun_devami"_s, g,
            ozellik({{u"okur_ilerleme"_s, 100}, {u"okur_baslama"_s, rfc(bas)}, {u"okur_son_okuma"_s, rfc(sonra)},
                {u"okur_bitirme"_s, rfc(b1)}, {u"okur_okuma_sayisi"_s, 1}, {u"okur_durum"_s, u"Bitti"_s}}),
            {{b1, 24}}};
        l << OzellikOrnegi{u"durum_esigi_gecen_bolum_bilinmiyor"_s, girdi(okunan, {b1}, 1.0, sonra),
            ozellik({{u"okur_ilerleme"_s, 100}, {u"okur_baslama"_s, rfc(bas)}, {u"okur_son_okuma"_s, rfc(sonra)},
                {u"okur_bitirme"_s, rfc(b1)}, {u"okur_okuma_sayisi"_s, 1}}),
            {{b1, -1}}};
    }
    // Tam sınırlar (yapay uzunluklar; oranlar double'da kesin: 9/10 == 0,9, 1/10 == 0,1).
    {
        constexpr qint64 GUN = 24 * SA;
        const qint64 b1 = an(2026, 12, 20, 10, 0);
        // Aday son bitirmeden tam 24 saat sonra: yeni bitirme (birleşme yalnız 24 saatten azında).
        OzellikGirdisi g = girdi({{0, b1 - SA, b1 + SA}, {1, b1 - SA, b1 + GUN}}, {b1}, 1.0, b1 + GUN);
        g.bolumUzunluklari = {1, 1};
        l << OzellikOrnegi{u"yeni_bitirme_tam_24sa"_s, g,
            ozellik({{u"okur_ilerleme"_s, 100}, {u"okur_baslama"_s, rfc(b1 - SA)}, {u"okur_son_okuma"_s, rfc(b1 + GUN)},
                {u"okur_bitirme"_s, rfc(b1 + GUN)}, {u"okur_okuma_sayisi"_s, 2}, {u"okur_durum"_s, u"Bitti"_s}}),
            {{b1, -1}, {b1 + GUN, 1}}};
        // Tam %90: bitirme.
        g = girdi({{0, b1, b1}}, {}, 0.9, b1);
        g.bolumUzunluklari = {9, 1};
        l << OzellikOrnegi{u"bitirme_tam_yuzde_doksan"_s, g,
            ozellik({{u"okur_ilerleme"_s, 90}, {u"okur_baslama"_s, rfc(b1)}, {u"okur_son_okuma"_s, rfc(b1)},
                {u"okur_bitirme"_s, rfc(b1)}, {u"okur_okuma_sayisi"_s, 1}, {u"okur_durum"_s, u"Bitti"_s}}),
            {{b1, 0}}};
        // Bitirmeden sonra tam %10: Okunuyor (Bitti yalnız %10'un altında). Bölümün ilk'i tam bitirme anı: kuyruk değil
        // (kuyruk yalnız ilk > bitirme).
        g = girdi({{0, b1, b1 + SA}, {1, b1 - 3 * SA, b1 - 3 * SA}}, {b1}, 0.1, b1 + SA);
        g.bolumUzunluklari = {1, 9};
        l << OzellikOrnegi{u"durum_tam_yuzde_on"_s, g,
            ozellik({{u"okur_ilerleme"_s, 10}, {u"okur_baslama"_s, rfc(b1 - 3 * SA)}, {u"okur_son_okuma"_s, rfc(b1 + SA)},
                {u"okur_bitirme"_s, rfc(b1)}, {u"okur_okuma_sayisi"_s, 1}}),
            {{b1, -1}}};
    }
    // Bitirmeden (1 Eki) sonra `son`'u ilerleyen bölümler: 33. (%5,3) → Bitti; 7., 8., 24. (%15,4) → Okunuyor.
    {
        const qint64 b1 = an(2026, 10, 1, 20, 0);
        const auto sonra = [&](const QList<int>& bolumler) {
            QList<OkunanBolumKaydi> okunan = sirayla(an(2026, 9, 1, 8, 0), {});
            for (int k = 0; k < bolumler.size(); ++k) okunan[bolumler[k]].son = an(2026, 11, 5, 9, 0) + k * SA;
            return okunan;
        };
        l << OzellikOrnegi{u"durum_bitti_sonra_okunuyor_5"_s, girdi(sonra({33}), {b1}, 0.95, an(2026, 11, 5, 9, 30)),
            ozellik({{u"okur_ilerleme"_s, 95}, {u"okur_baslama"_s, rfc(an(2026, 9, 1, 8, 0))},
                {u"okur_son_okuma"_s, rfc(an(2026, 11, 5, 9, 30))}, {u"okur_bitirme"_s, rfc(b1)},
                {u"okur_okuma_sayisi"_s, 1}, {u"okur_durum"_s, u"Bitti"_s}}),
            {{b1, -1}}};
        l << OzellikOrnegi{u"durum_bitti_sonra_okunuyor_15"_s, girdi(sonra({7, 8, 24}), {b1}, 0.3, an(2026, 11, 5, 11, 30)),
            ozellik({{u"okur_ilerleme"_s, 30}, {u"okur_baslama"_s, rfc(an(2026, 9, 1, 8, 0))},
                {u"okur_son_okuma"_s, rfc(an(2026, 11, 5, 11, 30))}, {u"okur_bitirme"_s, rfc(b1)},
                {u"okur_okuma_sayisi"_s, 1}}),
            {{b1, -1}}};
    }
    // Kayıttaki Başlama (5 Oca) hesaplanandan (14 Ara) erken: o kalır. Son okuma kayıttakinden ileri: hesaplanan.
    {
        OzellikGirdisi g = girdi({{1, an(2026, 12, 14, 9, 5), an(2026, 12, 14, 9, 30)}}, {}, 0.05, an(2026, 12, 14, 9, 35));
        g.katkilar = {{u"2026-12-14"_s, {{A, GunKatkisi{35 * DK, an(2026, 12, 14, 9, 0), 1, an(2026, 12, 14, 9, 40), 2}}}}};
        g.oncekiDegerler = {{u"okur_baslama"_s, u"2026-01-05T08:00:00Z"_s}, {u"okur_son_okuma"_s, u"2026-01-20T08:00:00Z"_s}};
        l << OzellikOrnegi{u"baslama_geri_gitmez"_s, g,
            ozellik({{u"okur_ilerleme"_s, 5}, {u"okur_baslama"_s, u"2026-01-05T08:00:00Z"_s},
                {u"okur_son_okuma"_s, rfc(an(2026, 12, 14, 9, 40))}}),
            {}};
    }
    // Kayıttaki tarih motorun okuma biçiminde (milisaniyeli ISO): okunur, RFC 3339 saniyeli yazılır.
    {
        OzellikGirdisi g = girdi({{1, an(2026, 12, 14, 9, 5), an(2026, 12, 14, 9, 30)}}, {}, 0.05, an(2026, 12, 14, 9, 35));
        g.oncekiDegerler = {{u"okur_baslama"_s, u"2026-01-05T08:00:00.000Z"_s}, {u"okur_son_okuma"_s, u"2027-01-20T08:00:00.000Z"_s}};
        l << OzellikOrnegi{u"onceki_tarih_milisaniyeli"_s, g,
            ozellik({{u"okur_ilerleme"_s, 5}, {u"okur_baslama"_s, u"2026-01-05T08:00:00Z"_s},
                {u"okur_son_okuma"_s, u"2027-01-20T08:00:00Z"_s}}),
            {}};
    }
    // Hesaplanan Başlama (katkının basZaman'ı) kayıttakinden erken: hesaplanan.
    {
        OzellikGirdisi g = girdi({{1, an(2026, 12, 14, 9, 5), an(2026, 12, 14, 9, 30)}}, {}, 0.05, an(2026, 12, 14, 9, 35));
        g.katkilar = {{u"2026-12-14"_s, {{A, GunKatkisi{35 * DK, an(2026, 12, 14, 9, 0), 1, an(2026, 12, 14, 9, 40), 2}}}}};
        g.oncekiDegerler = {{u"okur_baslama"_s, u"2026-12-20T08:00:00Z"_s}};
        l << OzellikOrnegi{u"baslama_en_erken_kaynaktan"_s, g,
            ozellik({{u"okur_ilerleme"_s, 5}, {u"okur_baslama"_s, rfc(an(2026, 12, 14, 9, 0))},
                {u"okur_son_okuma"_s, rfc(an(2026, 12, 14, 9, 40))}}),
            {}};
    }
    // Kayıttaki Son okuma (1 Mar 2027) bu cihazın bildiklerinden ileri: geri gitmez. Başlama: bütün kaynakların en erkeni
    // (B'nin katkısı).
    {
        OzellikGirdisi g = girdi({{2, an(2026, 12, 15, 21, 10), an(2026, 12, 15, 21, 50)}}, {}, 0.1, an(2026, 12, 14, 9, 40));
        g.katkilar = {{u"2026-12-15"_s, {{B, GunKatkisi{50 * DK, an(2026, 12, 15, 21, 0), 2, an(2026, 12, 15, 22, 0), 2}}}}};
        g.oncekiDegerler = {{u"okur_son_okuma"_s, u"2027-03-01T12:00:00Z"_s}};
        l << OzellikOrnegi{u"son_okuma_ileri_gider"_s, g,
            ozellik({{u"okur_ilerleme"_s, 10}, {u"okur_baslama"_s, rfc(an(2026, 12, 15, 21, 0))},
                {u"okur_son_okuma"_s, u"2027-03-01T12:00:00Z"_s}}),
            {}};
    }
    // Süresiz katkı (sure 0; açılıp hemen kapanan kitap) Başlama'ya girmez: okunan kaydının ilk'i kalır.
    {
        OzellikGirdisi g = girdi({{3, an(2026, 12, 12, 9, 0), an(2026, 12, 12, 9, 20)}}, {}, 0.12, an(2026, 12, 12, 9, 20));
        g.katkilar = {{u"2026-12-10"_s, {{A, GunKatkisi{0, an(2026, 12, 10, 7, 0), 3, an(2026, 12, 10, 7, 0), 3}}}}};
        l << OzellikOrnegi{u"sure_sifir_katki_baslama_degil"_s, g,
            ozellik({{u"okur_ilerleme"_s, 12}, {u"okur_baslama"_s, rfc(an(2026, 12, 12, 9, 0))},
                {u"okur_son_okuma"_s, rfc(an(2026, 12, 12, 9, 20))}}),
            {}};
    }
    // Hiç kaynak yok (okunan, katkı, lastReadTime yok; kayıttaki değer okunamıyor): iki tarih de yazılmaz.
    {
        OzellikGirdisi g = girdi({}, {}, 0, 0);
        g.oncekiDegerler = {{u"okur_baslama"_s, u"bozuk"_s}};
        l << OzellikOrnegi{u"tarih_kaynagi_yoksa_yazilmaz"_s, g, ozellik({}), {}};
    }
    // İlerleme: 0,125 → 13 (yarım yukarı), 1,2 → 100, −0,5 → 0. Sayılar ve favori olduğu gibi.
    {
        OzellikGirdisi g = girdi({}, {}, 0.125, 0);
        g.kitap.favori = true;
        g.notSayisi = 3;
        g.vurguSayisi = 4;
        g.yerImiSayisi = 2;
        g.kelimeSayisi = 7;
        l << OzellikOrnegi{u"ilerleme_yuvarlanir_ve_sinirlanir_yarim"_s, g,
            ozellik({{u"okur_ilerleme"_s, 13}, {u"okur_favori"_s, true}, {u"okur_not_sayisi"_s, 3},
                {u"okur_vurgu_sayisi"_s, 4}, {u"okur_yer_imi_sayisi"_s, 2}, {u"okur_kelime_sayisi"_s, 7}}),
            {}};
        l << OzellikOrnegi{u"ilerleme_yuvarlanir_ve_sinirlanir_ust"_s, girdi({}, {}, 1.2, 0),
            ozellik({{u"okur_ilerleme"_s, 100}}), {}};
        l << OzellikOrnegi{u"ilerleme_yuvarlanir_ve_sinirlanir_alt"_s, girdi({}, {}, -0.5, 0), ozellik({}), {}};
    }
    // A3-14: oran yüzdeden önce 32 bit float'a iner (telefon Float saklar). 0,345 → float 0,34499999… → 34 (double ile 35);
    // 0,34495 → 34; 0,005 → float 0,00499999… → 0 (double ile 1); 0,015 → 1 (double ile 2).
    l << OzellikOrnegi{u"ilerleme_float_yarim_0345"_s, girdi({}, {}, 0.345, 0), ozellik({{u"okur_ilerleme"_s, 34}}), {}};
    l << OzellikOrnegi{u"ilerleme_float_034495"_s, girdi({}, {}, 0.34495, 0), ozellik({{u"okur_ilerleme"_s, 34}}), {}};
    l << OzellikOrnegi{u"ilerleme_float_yarim_0005"_s, girdi({}, {}, 0.005, 0), ozellik({{u"okur_ilerleme"_s, 0}}), {}};
    l << OzellikOrnegi{u"ilerleme_float_yarim_0015"_s, girdi({}, {}, 0.015, 0), ozellik({{u"okur_ilerleme"_s, 1}}), {}};
    // 0 ve altı an Başlama kaynağı değildir: süreli katkının basZaman'ı 0, okunan kayıtlarının ilk'i 0 ve eksi → Başlama yok.
    // Son okuma da yok (sonZaman 0, lastReadTime 0).
    {
        OzellikGirdisi g = girdi({{1, 0, 0}, {2, -5000, 0}}, {}, 0.05, 0);
        g.katkilar = {{u"2026-12-14"_s, {{A, GunKatkisi{35 * DK, 0, 1, 0, 2}}}}};
        l << OzellikOrnegi{u"sifir_ve_eksi_an_baslama_degil"_s, g, ozellik({{u"okur_ilerleme"_s, 5}}), {}};
    }
    // Aynı geçersiz kaynakların yanında geçerli bir katkı (B, 15 Ara 21:00): Başlama odur, 0 "en erken" sayılmaz.
    {
        OzellikGirdisi g = girdi({{1, 0, 0}, {2, -5000, 0}}, {}, 0.05, 0);
        g.katkilar = {{u"2026-12-14"_s, {{A, GunKatkisi{35 * DK, 0, 1, 0, 2}}}},
            {u"2026-12-15"_s, {{B, GunKatkisi{50 * DK, an(2026, 12, 15, 21, 0), 2, an(2026, 12, 15, 22, 0), 2}}}}};
        l << OzellikOrnegi{u"sifir_an_yaninda_gecerli_baslama"_s, g,
            ozellik({{u"okur_ilerleme"_s, 5}, {u"okur_baslama"_s, rfc(an(2026, 12, 15, 21, 0))},
                {u"okur_son_okuma"_s, rfc(an(2026, 12, 15, 22, 0))}}),
            {}};
    }
    // Sözlük okunamadı (K4, A2-25): kelime sayısı bu yazımda yazılmaz.
    {
        OzellikGirdisi g = girdi({}, {}, 0, 0);
        g.kelimeSayisi = 5;
        g.kelimeSayisiBilinmiyor = true;
        l << OzellikOrnegi{u"kelime_sayisi_bilinmiyorsa_yazilmaz"_s, g,
            ozellik({{u"okur_kelime_sayisi"_s, QJsonValue(QJsonValue::Undefined)}}), {}};
    }
    return l;
}

// bitirmeleriBirlestir örnekleri: an artan, eşit anda bölüm azalan sıraya dizilir (bilinen ve büyük bölüm önce; yeniBitirme'nin
// eşitlik kuralı), son kalandan 24 saatten AZ sonra olan düşer (tam 24 saat kalır); kalan bitirme bölümüyle kalır.
inline QList<std::pair<QString, QList<Bitirme>>> birlestirmeOrnekleri()
{
    constexpr qint64 SA = 3'600'000;
    const qint64 t = utcAni(2026, 12, 20, 10, 0);
    const auto eski = [](const QList<qint64>& l) {
        QList<Bitirme> r;
        for (qint64 x : l) r << Bitirme{x, -1};
        return r;
    };
    return {{u"bitirmeleri_birlestir_zincir"_s, eski({t + 40 * SA, t + 20 * SA, t, t + 64 * SA - 1})},
        {u"bitirmeleri_birlestir_tam_24sa"_s, eski({t + 24 * SA, t, t})},
        {u"bitirmeleri_birlestir_bolumlu"_s, {{t + 5 * SA, 7}, {t, 24}, {t, 3}, {t + 30 * SA, -1}, {t + 30 * SA, 9}}}};
}

// İş sürerken Anytype'ta değişen özellik (ozellik_degeri::isteDegiseniBirak; I2, m-1): kitap ve Kelime sayfası yazıcılarının
// ortak kuralı. Girdi: yazılacaklar, yeni kaydın değerleri, işten önceki kaydınkiler, işin başında ve sonunda okunanlar ve
// sonda okunan sayfanın kendi kaydındakiler. Beklenen: `yazilacak` ve `kayitli`nin sonraki hâli.
struct IsteDegisenOrnegi {
    QString ad;
    QJsonObject yazilacak, kayitli, eskiKayitli, ilk, geri, geriKayitli;
    QJsonObject beklenenYazilacak, beklenenKayitli;
};
inline QList<IsteDegisenOrnegi> isteDegisenOrnekleri()
{
    QList<IsteDegisenOrnegi> l;
    // Tek özellik, eskiden 42 yazılmış; Okur şimdi 100 yazacak. Yanındaki okur_not_sayisi hiç değişmez, hep yazılır.
    const auto ilerleme = [&](const QString& ad, const QJsonObject& eski, const QJsonObject& ilk, const QJsonObject& geri,
                              const QJsonObject& geriKayitli, bool yazilir) {
        const auto ek = [](QJsonObject o) {
            o.insert(u"okur_not_sayisi"_s, 1);
            return o;
        };
        const QJsonObject yeni = ek({{u"okur_ilerleme"_s, 100}});
        l << IsteDegisenOrnegi{ad, yeni, yeni, eski, ilk, geri, geriKayitli, yazilir ? yeni : ek({}), yazilir ? yeni : ek(eski)};
    };
    const QJsonObject kirkIki{{u"okur_ilerleme"_s, 42}}, yedi{{u"okur_ilerleme"_s, 7}}, yuz{{u"okur_ilerleme"_s, 100}},
        yetmisYedi{{u"okur_ilerleme"_s, 77}};
    ilerleme(u"iste_degismeyen_yazilir"_s, kirkIki, kirkIki, kirkIki, kirkIki, true);
    ilerleme(u"iste_elle_degisen_ezilmez"_s, kirkIki, kirkIki, yedi, kirkIki, false);
    ilerleme(u"iste_yazilacak_degere_gelen_yazilir"_s, kirkIki, kirkIki, yuz, kirkIki, true);
    ilerleme(u"iste_obur_okurun_yazdigi_yazilir"_s, kirkIki, kirkIki, yetmisYedi, yetmisYedi, true);
    ilerleme(u"iste_obur_okurdan_sonra_elle_degisen_ezilmez"_s, kirkIki, kirkIki, yedi, yetmisYedi, false);
    // Geri okunan kayıt çözülemedi (bozuk, daha yeni sürüm): boş verilir, üçüncü koşul uygulanmaz.
    ilerleme(u"iste_geri_okunan_kayit_yoksa_ezilmez"_s, kirkIki, kirkIki, yetmisYedi, {}, false);
    // Değer silinmiş: kayıtta özellik varsa ve değeri doluysa kullanıcınındır; kayıtta hiç yoksa üçüncü koşul uygulanmaz.
    ilerleme(u"iste_silinen_ezilmez"_s, kirkIki, kirkIki, {}, kirkIki, false);
    ilerleme(u"iste_silinen_kayitta_da_yoksa_ezilmez"_s, kirkIki, kirkIki, {}, {}, false);
    // Okur'un hiç yazmadığı özelliği kullanıcı iş sürerken doldurmuş: kayda girmez.
    ilerleme(u"iste_ilk_kez_elle_doldurulan_kayda_girmez"_s, {}, {}, yedi, {}, false);
    // Motor 0'ı vermeyebilir: yok ile 0 aynı değer.
    ilerleme(u"iste_sifir_ile_yok_ayni"_s, {{u"okur_ilerleme"_s, 0}}, {{u"okur_ilerleme"_s, 0}}, {}, {}, true);

    // Motorun okuma biçimleri (seçim ad dizisi, milisaniyeli tarih, verilmeyen false) değişiklik sayılmaz.
    const QJsonObject eski{{u"okur_durum"_s, u"Okunuyor"_s}, {u"okur_son_okuma"_s, u"2026-12-14T09:55:00Z"_s},
        {u"okur_favori"_s, false}};
    const QJsonObject yeni{{u"okur_durum"_s, u"Bitti"_s}, {u"okur_son_okuma"_s, u"2026-12-16T21:30:00Z"_s},
        {u"okur_favori"_s, true}};
    const QJsonObject okunan{{u"okur_durum"_s, QJsonArray{u"Okunuyor"_s}}, {u"okur_son_okuma"_s, u"2026-12-14T09:55:00.000Z"_s}};
    l << IsteDegisenOrnegi{u"iste_motor_bicimi_degisiklik_degil"_s, yeni, yeni, eski, eski, okunan, eski, yeni, yeni};
    // Özellikler sayfada hiç yokken öbür Okur üçünü de yazmış: sayfada motorun biçimiyle, kaydında Okur'un biçimiyle durur.
    const QJsonObject bu{{u"okur_durum"_s, u"Okunuyor"_s}, {u"okur_son_okuma"_s, u"2026-12-16T21:30:00Z"_s}, {u"okur_favori"_s, false}};
    l << IsteDegisenOrnegi{u"iste_obur_okur_motor_bicimiyle"_s, bu, bu, {}, {},
        {{u"okur_durum"_s, QJsonArray{u"Bitti"_s}}, {u"okur_son_okuma"_s, u"2026-12-15T08:00:00.000Z"_s}, {u"okur_favori"_s, true}},
        {{u"okur_durum"_s, u"Bitti"_s}, {u"okur_son_okuma"_s, u"2026-12-15T08:00:00Z"_s}, {u"okur_favori"_s, true}}, bu, bu};
    // Kullanıcı yalnız Durum'u değiştirmiş (seçimi boşaltmış): o kalır, öbürleri yazılır.
    QJsonObject kalan = yeni, kalanKayit = yeni;
    kalan.remove(u"okur_durum"_s);
    kalanKayit.insert(u"okur_durum"_s, u"Okunuyor"_s);
    l << IsteDegisenOrnegi{u"iste_yalniz_durum_elle"_s, yeni, yeni, eski, okunan,
        {{u"okur_durum"_s, QJsonArray{}}, {u"okur_son_okuma"_s, u"2026-12-14T09:55:00.000Z"_s}}, eski, kalan, kalanKayit};
    return l;
}

// Not ve vurgu sayımı örnekleri. Bölümler Sözler'in ilk üç bölümü (külliyattan; notSayfasi gerçek metinde).
struct SayimOrnegi {
    QString ad;
    QString islem;   // "notSayisi" | "vurguSayisi"
    QList<Isaret> isaretler;
    int beklenen = 0;
};
inline const QList<Bolum>& sozlerIlkBolumleri()
{
    kelam::sinama::kulliyatGerek();
    static const QList<Bolum> l = [] {
        QList<Bolum> r;
        const Kulliyat k(Kaynaklar::herkulKoku());
        if (const auto kitap = k.kitap(u"herkul:risale:sozler"_s))
            for (int i = 0; i < 3; ++i) r << k.bolum(*kitap, i);
        return r;
    }();
    return l;
}
inline QList<SayimOrnegi> sayimOrnekleri()
{
    const QList<Bolum>& b = sozlerIlkBolumleri();
    const NotSayfasi ilk = notSayfasi(b.value(1), 0);
    int n = 0;
    const auto isaret = [&](int bolum, int bas, int son, const QString& renk, const QString& tur, const QString& not_) {
        Isaret i;
        i.anahtar = u"00000000-0000-4000-8000-%1"_s.arg(++n, 12, 10, QChar(u'0'));
        i.kitap = u"herkul:risale:sozler"_s;
        i.bolum = bolum;
        i.bas = bas;
        i.son = son;
        i.renk = renk;
        i.tur = tur;
        i.notMetni = not_;
        i.olusturma = 1'765'000'000'000 + n * 1000;
        i.guncelleme = i.olusturma;
        return i;
    };
    const QString sari = renkBasvurusu(0, TUR_VURGU), mavi = renkBasvurusu(3, TUR_VURGU),
                  alt = renkBasvurusu(1, TUR_ALT_CIZGI);
    QList<SayimOrnegi> l;
    // 2. bölümün ilk sayfasında iki cihazın iki vurgusuz notu (NOT_RENGI ve eski adlı renk) tek not; aynı sayfada notlu
    // vurgu ayrı; sonraki sayfadaki vurgusuz not ayrı; notsuz vurgu ve notsuz "Not al" sayılmaz → 3.
    l << SayimOrnegi{u"not_sayisi_sayfa_basina_bir"_s, u"notSayisi"_s,
        {isaret(1, ilk.bas + 10, ilk.bas + 20, NOT_RENGI, TUR_VURGU, u"birinci cihazın notu"_s),
            isaret(1, ilk.bas + 40, ilk.bas + 60, u"sari"_s, TUR_VURGU, u"ikinci cihazın notu"_s),
            isaret(1, ilk.bas + 30, ilk.bas + 50, sari, TUR_VURGU, u"vurgu notu"_s),
            isaret(1, ilk.son + 10, ilk.son + 20, NOT_RENGI, TUR_VURGU, u"sonraki sayfa"_s),
            isaret(1, ilk.bas + 70, ilk.bas + 90, mavi, TUR_VURGU, {}),
            isaret(1, ilk.bas + 95, ilk.bas + 99, NOT_RENGI, TUR_VURGU, u"  "_s)},
        3};
    // Bölümü kitapta olmayan vurgusuz notlar (sayfası bilinmez) birer not sayılır.
    l << SayimOrnegi{u"not_sayisi_aralik_disi_bolum"_s, u"notSayisi"_s,
        {isaret(9, 0, 5, NOT_RENGI, TUR_VURGU, u"a"_s), isaret(9, 6, 9, NOT_RENGI, TUR_VURGU, u"b"_s),
            isaret(-1, 0, 5, NOT_RENGI, TUR_VURGU, u"c"_s)},
        3};
    // İki ayrı bölümün aynı ofsette başlayan sayfalarındaki vurgusuz notlar iki nottur (gruplama (bölüm, sayfa başı) çiftiyle;
    // yalnız sayfa başına bakan istemci bir sayar). 1. ve 2. bölümün ilk sayfaları 0 ofsetinde başlar.
    l << SayimOrnegi{u"not_sayisi_iki_bolum_ayni_ofset"_s, u"notSayisi"_s,
        {isaret(0, notSayfasi(b.value(0), 0).bas + 5, notSayfasi(b.value(0), 0).bas + 15, NOT_RENGI, TUR_VURGU, u"birinci bölüm"_s),
            isaret(1, ilk.bas + 5, ilk.bas + 15, NOT_RENGI, TUR_VURGU, u"ikinci bölüm"_s)},
        2};
    // Palet vurgusu (notlu dahil) ve altı çizili (rengi ne olursa olsun) sayılır; NOT_RENGI'li vurgu (büyük/küçük harf
    // duyarsız) ve bölüm notu sayılmaz.
    l << SayimOrnegi{u"vurgu_sayisi_not_rengini_saymaz"_s, u"vurguSayisi"_s,
        {isaret(1, 0, 10, sari, TUR_VURGU, {}), isaret(1, 20, 30, mavi, TUR_VURGU, u"notlu vurgu"_s),
            isaret(1, 40, 50, alt, TUR_ALT_CIZGI, {}), isaret(1, 100, 110, NOT_RENGI, TUR_ALT_CIZGI, {}),
            isaret(1, 60, 70, NOT_RENGI, TUR_VURGU, u"not"_s), isaret(1, 80, 90, NOT_RENGI.toLower(), TUR_VURGU, u"not"_s),
            isaret(1, 0, 0, BOLUM_NOTU_RENGI, TUR_BOLUM, u"bölüm notu"_s)},
        4};
    // Paletsiz eski renkler metni boyar: vurgu sayılır (K15).
    l << SayimOrnegi{u"eski_renkli_vurgu"_s, u"vurguSayisi"_s,
        {isaret(0, 0, 10, u"sari"_s, TUR_VURGU, {}), isaret(0, 20, 30, u"#FF0000"_s, TUR_VURGU, u"eski notlu"_s)}, 2};
    return l;
}

// rfc3339_utc: UTC, saniyeye kesilir (eksi anlar aşağı).
inline QList<std::pair<qint64, QString>> rfc3339Ornekleri()
{
    return {{0, u"1970-01-01T00:00:00Z"_s}, {1'765'704'600'999, u"2025-12-14T09:30:00Z"_s},
        {utcAni(2026, 12, 14, 9, 30), u"2026-12-14T09:30:00Z"_s}, {-1, u"1969-12-31T23:59:59Z"_s},
        {-1000, u"1969-12-31T23:59:59Z"_s}, {-1001, u"1969-12-31T23:59:58Z"_s}};
}

// ozellikler.json biçimleri: alanlar yapının adlarıyla. Bitirme: bölümü bilinmiyorsa (−1) yalnız an, değilse [an, bölüm].
inline QJsonArray bitirmelerJson(const QList<Bitirme>& l)
{
    QJsonArray a;
    for (const Bitirme& b : l) a << (b.bolum < 0 ? QJsonValue(b.an) : QJsonValue(QJsonArray{b.an, b.bolum}));
    return a;
}
inline QJsonObject ozellikGirdisiJson(const OzellikGirdisi& g)
{
    QJsonArray uzunluklar, okunan;
    for (int x : g.bolumUzunluklari) uzunluklar << x;
    for (const OkunanBolumKaydi& k : g.okunan) okunan << QJsonObject{{u"bolum"_s, k.bolum}, {u"ilk"_s, k.ilk}, {u"son"_s, k.son}};
    QJsonObject kitap;
    if (g.kitap.ilerleme != 0) kitap[u"ilerleme"_s] = g.kitap.ilerleme;
    if (g.kitap.sonOkuma != 0) kitap[u"sonOkuma"_s] = g.kitap.sonOkuma;
    if (g.kitap.favori) kitap[u"favori"_s] = true;
    QJsonObject o{{u"islem"_s, u"kitapOzellikleri"_s}, {u"bolumUzunluklari"_s, uzunluklar}, {u"okunan"_s, okunan},
        {u"bitirmeler"_s, bitirmelerJson(g.bitirmeler)}, {u"katkilar"_s, gunlukKatkilariJson(g.katkilar)}, {u"kitap"_s, kitap}};
    if (g.notSayisi != 0) o[u"notSayisi"_s] = g.notSayisi;
    if (g.vurguSayisi != 0) o[u"vurguSayisi"_s] = g.vurguSayisi;
    if (g.yerImiSayisi != 0) o[u"yerImiSayisi"_s] = g.yerImiSayisi;
    if (g.kelimeSayisi != 0) o[u"kelimeSayisi"_s] = g.kelimeSayisi;
    if (g.kelimeSayisiBilinmiyor) o[u"kelimeSayisiBilinmiyor"_s] = true;
    if (!g.oncekiDegerler.isEmpty()) o[u"oncekiDegerler"_s] = g.oncekiDegerler;
    return o;
}

}  // namespace kelam::anytype::ortak
