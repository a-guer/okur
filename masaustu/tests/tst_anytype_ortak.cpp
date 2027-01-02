// İki istemcinin ortak fikstürleri (Android planı Görev 3, karar D8; Aşama 2 Android planı Görev 1):
// masaustu/tests/veri/anytype-ortak/*.json.
//
// Bu ikili senaryo sınamalarını (Aşama 1: tst_anytype_cevirici, _plan, _sayfa, _not; Aşama 2: tst_anytype_kelime_plan, _cift,
// _lugat, _kelime, _kelime_not; kendi main'leri olmadan derlenir) kayıtçı açıkken koşar (Aşama 2 sınıflarından motor/HTTP
// gerektirenler hariç; SINIFLAR): kayitli:: sarmalayıcılarından, Kurulum'un yaz'ından ve Ortam'ın esitle'sinden geçen her çağrı bir örnek
// olur (yardimci/OrtakSenaryo.h). Külliyattan kurulanlar (kelime_anahtari, herkul_anlam) ve saf tablolar (özet, eşleme kaydı, not blokları, oturum, Defter'in yazım kararı) ve Defter
// senaryoları (AA14: gerçek DefterModeli, veri iş parçacığı ve geçici depo; defter-gruplama.json) buradan eklenir. Sonra:
//   - varsayılan: üretilen dosya metni depodakiyle bayt bayt aynı olmalı (değilse ilk farklı örnek ve yeri basılır);
//   - KELAM_ORTAK_YAZ=1: dosyalar yazılır (masaustu/araclar/anytype-ortak-uret.sh).
// Sürüm başlıklarının tarihi yerel saate bağlı olduğundan süreç UTC'de koşar (Android sınaması da UTC biçimler).

#include "arayuz/DefterModeli.h"
#include "arayuz/IsaretVekili.h"
#include "arayuz/VeriVekili.h"
#include "cekirdek/anytype/DefterKaydi.h"
#include "cekirdek/anytype/OzellikDegeri.h"
#include "cekirdek/anytype/SayfaAgaci.h"
#include "cekirdek/arama/Katlama.h"
#include "yardimci/OrtakSenaryo.h"
#include "yardimci/Varlik.h"

#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QMetaMethod>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include <cstdio>
#include <ctime>
#include <memory>

using namespace kelam;
using namespace kelam::anytype;
using namespace Qt::StringLiterals;
namespace o = kelam::anytype::ortak;

QObject* ortakSinamasiCevirici();
QObject* ortakSinamasiPlan();
QObject* ortakSinamasiSayfa();
QObject* ortakSinamasiNot();
QObject* ortakSinamasiKelimePlan();
QObject* ortakSinamasiCift();
QObject* ortakSinamasiLugat();
QObject* ortakSinamasiKelime();
QObject* ortakSinamasiKelimeNot();

namespace {

int senaryoHatasi = -1;   // senaryo sınamalarında düşen işlev sayısı (main doldurur)

const QStringList DOSYALAR{u"cevirici"_s, u"plan"_s, u"ozet"_s, u"kayit"_s, u"sayfa"_s, u"not_bloklari"_s,
    u"not_esitle"_s, u"oturum"_s, u"agac"_s, u"vurgu-sirasi"_s, u"defter-gruplama"_s,
    // Aşama 2 (Android Aşama 2 planı Görev 1)
    u"kelime_anahtari"_s, u"herkul_anlam"_s, u"kelime_dizini"_s, u"kelime_plani"_s, u"kelime_yazici"_s, u"kelime_not"_s,
    u"cift"_s, u"lugat"_s, u"kitap_kelime"_s,
    // Aşama 3 (Android Aşama 3 planı Görev 2)
    u"gunluk"_s, u"ozellikler"_s};

// KELAM_ORTAK_DIZIN yalnız "düşüşte yazılmaz" sınaması içindir (anytype_ortak_yazmaz): depodaki fikstürlere dokunmasın.
QString dizin()
{
    const QString d = qEnvironmentVariable("KELAM_ORTAK_DIZIN");
    return d.isEmpty() ? qEnvironmentVariable("KELAM_DEPO_KOKU") + u"/masaustu/tests/veri/anytype-ortak"_s : d;
}

// Görev 9b'nin fikstürü Android'in sınama kaynaklarında durur (Android Görev 13 aynı dosyayı okur; masaüstü üretir).
QString dosyaYolu(const QString& ad)
{
    if (ad == u"vurgu-sirasi"_s && qEnvironmentVariable("KELAM_ORTAK_DIZIN").isEmpty())
        return qEnvironmentVariable("KELAM_DEPO_KOKU") + u"/app/src/test/resources/anytype/vurgu-sirasi.json"_s;
    return dizin() + u'/' + ad + u".json"_s;
}

const QString SAYFA_KURALI =
    u" Sahte sayfa (masaustu/tests/yardimci/SahteSayfa.h): 'sayfa' durumu düz blok listesi ('indent' ağacı verir), özellikler, "
    "'sayac' (yeni blok kimliği 'b<sayac+1>'), 'surum' (etag 'e<surum>'; her başarılı yamada artar, eklemede artmaz), "
    "'degisme' (last_modified_date ms), 'arsiv'. 'kesinti' bu çağrının kendi sayacıyla (1'den): 'ekle' n. bloklariEkle "
    "düşer ('ekleTuru' dusur/yanitKayip/eksikKimlik/reddet), 'yama' n. yamala düşer, 'okuma' n. oku düşer, 'yanitKaybi' "
    "sonraki koşullu yamanın yanıtı gelmez, 'kosullu' {sira, tur: etag/yama/yanit} n. koşullu yamadan hemen önce. "
    "'cagrilar' SayfaHedefi çağrıları sırayla ({tur: oku | ekle (capa, bloklar) | yamala (islemler) | yamalaKosullu "
    "(etag, islemler)}; koşullu yamanın içindeki yamala ayrıca yazılmaz). 'defter' YerelDefter (ad → değer)."_s;

const QHash<QString, QString> ACIKLAMA{
    {u"cevirici"_s,
        u"AnyBlockCevirici (masaustu/src/cekirdek/anytype/AnyBlockCevirici.h). islem 'bolumBloklari': girdi bolum (ya da "
        "{kulliyat, sira}: app/src/main/assets/herkul külliyatından), girinti, vurgular [{bas, son, renk, altiCizili}], "
        "kelimeler (katlı anahtar → Kelime nesnesi; yoksa bağlantı yok) → çıktı bloklar ya da uzunsa ve külliyat "
        "bölümünde (metin depoya girmez) {blokSayisi, ozetler: blok başına sıkı JSON'un SHA-256'sı}. islem 'kacis' ve 'anytypeRengi' → sonuc. Bölüm alanları masaüstü "
        "modelinin (kulliyat/Modeller.h) adlarıyla; varsayılan değerli alan yazılmaz."_s},
    {u"plan"_s,
        u"KitapSayfasiPlani (KitapSayfasiPlani.h). islem 'planla': kitap, bolumler, okunan, isaretler, yerImleri → "
        "bolumler [{tur metin/okunmadi, bas [bölüm, ofset], son, notlar, baslik}], yerImleri (anahtar), vurguIsaretleri "
        "(anahtar), vurgular (bölüm → aralıklar). islem 'cumleSonu', 'notSayfasi' (ofset), 'notSayfasiIsaret', "
        "'notNoktasi', 'kesilmisAlinti'. Ofsetler UTF-16."_s},
    {u"ozet"_s,
        u"Özetler: sha256 (UTF-8 metnin tam SHA-256'sı), metin = EslemeKaydi::metinOzeti (8 hex), ozet16, duz = "
        "NotBloklari::duzOzet(metin) (8), uretim = EslemeKaydi::uretimOzeti(blok) (12), not = NotBloklari::ozet(bloklar) "
        "(16). Bloklar NotBloklari::bloklar(metin)."_s},
    {u"kayit"_s,
        u"EslemeKaydi (EslemeKaydi.h). 'json' → coz: kayit (tek JSON), yaz, parcalar (16 özellik), kimlikler, bozuk, "
        "yeniSurum. 'ozellikler' → parcalardan: yaz, bozuk, eksikParca, yeniSurum. 'mevcut' verilince degisenParcalar → "
        "set. 'Aşama 2' örnekleri (Ruling A2-1, A2-26): ta (tasinan: fazla sayfa → {blok: imza}) ya da kl (kelimeler: b "
        "başlık, l liste, o metinOzet, u uretimOzet, n nesneler; parçalı biçimde n parçaların 'kn'sinde) taşıyan kayıt s:2 "
        "yazılır; eski biçimler de okunur (dizi biçimli ta, baş parçada kl.n). 'Aşama 3' örnekleri (Ek §6, A3-1/C1, C7): 📖 "
        "günlüğü ya da bitirme taşıyan kayıt s:3 (yoksa öncekiyle bayt bayt aynı): baş parçada g {b başlık, u, o} (başlık "
        "yoksa yok) ve bt [[an ms, eşiği geçen bölüm ya da -1], …] (eski tek değerli öğe 'an' okunur, bölüm -1; başka biçim "
        "kaydı bozar); a {yyyy-MM: {i ay paragrafı, u, o, c {gg: {cihaz özeti: [süre, başZaman, başBölüm, sonZaman, "
        "sonBölüm]}}}} tek JSON'da üst düzeyde, parçalı biçimde ay 'g:yyyy-MM'nin özetinin parçasında (parcaNo; yalnız "
        "doluysa). Okunamayan ay girdisi (tür yanlış, dizi boyu 5 değil, tam sayı değil, geçersiz ay ya da gün; A3-8/K2) kaydı "
        "bozmaz, eksik parçalı da saymaz: JSON değeri olarak aynen saklanır ve her yazımda anahtarının parçasına ('g:<anahtar>') "
        "aynen geri yazılır (çıktıda gunlukEksik true; parçalardan örneğinde 'parcalar' girdideki parçalarla bayt bayt aynı, coz "
        "örneğinde 'yaz' girdiyle aynı); katkıları hesaba girmez, 'i'si dize ise bloğu kimliklerde kalır; kayıt s:3 yazılır. "
        "Nesne olmayan 'a' (parçada ya da tek JSON'da) eksikParca true (C7). gunlukEksik ve coz çıktısındaki eksikParca yalnız "
        "true iken yazılır. kimlikler ve çift birleştirmenin okurBloklari g.b ve ay paragraflarını içerir."_s},
    {u"sayfa"_s,
        u"SayfaYazici::sayfayiYaz (defterli). girdi: sayfa, kesinti, defter, kitap {kitap, bolumler, okunan, isaretler, "
        "yerImleri, icerik {notlar: anahtar → {bloklar, hlc}, ozellikler, simdi}}, butce (yoksa sınırsız), yazimIzni, "
        "yazilmisOkunur (true: plan okunan ∪ sayfada metni olan bölümlerle, D11; false: okunanlarla). çıktı: donus, hata, "
        "devamVar, yeniSurum, cagrilar, sayfa, defter. Aşama 3: kitap.okuma varsa (yoksa günlüğe ve okuma özelliklerine "
        "dokunulmaz) {yerelKatkilar (gunluk.json biçimi), okunanKayitlari [{bolum, ilk, son}], ilerleme, sonOkuma, favori, "
        "kelimeSayisi, durumYazilir, dilim (IANA)}: yazıcı sayfanın kaydına göre kitapOkumasi'nı kurar — katkilar = "
        "katkilariBirlestir(yerelKatkilar, kayıttakiler); ozellikler = kitapOzellikleri({bolumUzunluklari = bölüm metni "
        "uzunlukları, okunan = okunanKayitlari, bitirmeler = kayıttaki bt, katkilar, kitap {ilerleme, sonOkuma, favori}, "
        "notSayisi(isaretler, bolumler), vurguSayisi(isaretler), yerImiSayisi, kelimeSayisi, kelimeSayisiBilinmiyor = "
        "kelime.yok (kitap_kelime.json; sayfa.json'da false), oncekiDegerler = kayıttaki p}); durumYazilir false ise "
        "okur_durum çıkar; aylar = gunlukAylari(katkilar, bolumler, bitirme anları, dilim). Özellikler icerik.ozellikler'e "
        "katılır. sayfa.motorBicimi true ise sahte sayfa özellikleri motorun biçiminde okutur (heart v0.51.15'te ölçüldü, "
        "brief'in varsayımına üstündür): seçim (okur_durum) tek öğeli AD DİZİSİ okunur (\"Okunuyor\" yazılır, "
        "[\"Okunuyor\"] okunur; boşsa []; {id,name} nesnesi değil), tarih milisaniyesizdir (…:00.000Z yazılırsa …:00Z "
        "okunur), 0 ve false olduğu gibi döner; özelliğin tutmadığı seçenek adını taşıyan set_properties yamasının bütünü "
        "reddedilir. Özellik karşılaştırması ozellik_degeri::ayniDeger: yok/null ↔ 0, ad ↔ [ad], tarihler an olarak "
        "(milisaniyeli ya da saniye sayısı da), boşlar (yok, null, false, \"\", []) aynı. Kayıtta olmayan ve sayfada hiç "
        "bulunmayan özellik 0/false değeriyle de bir kez yazılır. A3-17 (gunluk_onarim): eksik parçalı kaydın yazımı günlüğü, "
        "okunabilen ay girdilerini ve bitirmeleri aynen taşır; sonraki yazımda kaydında bloğu olmayan ay için, üst düzeyde "
        "bir günlük bloğunu izleyen (araya başka Okur bloğu ya da not bloğu girmemiş) sahipsiz paragraf, metni ayın bugünkü "
        "metnine ya da satırlarının baştan bir kısmına (\\n sınırında) birebir eşitse benimsenir (ikincisinde güncellenir); "
        "değilse dokunulmaz, ay yeni blokla yazılır. Kesilen eklemeden niyetle bulunan (izde şüpheli, gunluk_kesinti) günlük "
        "bloğu istenen blokla birebirse Okur'undur; ay bloğu, izdeki üretim özetiyle (Okur'un eklediği blok; ayın metni o "
        "günden beri değişmiş olabilir) birebirse de Okur'undur ve güncellenir; ikisi de tutmuyorsa kullanıcınındır. "
        "Özelliklerin yazımı (Görev 5 denetimi I1, 'ozellik_kesinti' örnekleri): yürütücü, hesabın set_properties işlemini blok "
        "yamalarıyla göndermez; değerleri eşleme kaydının değişen parçalarıyla AYNI yamalanın tek set_properties'ine katar "
        "(cagrilar'da son yamala; kayıt değişmediyse yalnız özellikler). Böylece kaydın yazımı düşen iş sayfada kayıtsız "
        "özellik değeri bırakmaz. 'Elle değişti' kuralı: özellik, sayfadaki değeri istenen değere eşit DEĞİLSE ve (kayıtta "
        "varsa kayıttaki değere eşit değilse; kayıtta yoksa boş değilse) kullanıcınındır: elle listesine girer, kayıttaki "
        "değeri düşer, bir daha yazılmaz. Sayfadaki değer istenene eşitse (kayıt eski olsa da) elle sayılmaz, yazılmaz, "
        "kayda girer. Seçeneği silinmiş Durum ('secenek_silinmis' örnekleri; sayfa.secimler {özellik: [seçenek adları]}, yoksa "
        "{okur_durum: [Okunuyor, Bitti]}; yalnız motorBicimi iken): özellikleri taşıyan son yamala kesin reddedilirse "
        "(AnytypeIstemcisi::uygulanmadigiKesin; ileti çıktıdaki 'hata' ile birebir) ve yamada özellik varsa, yalnız kaydın "
        "değişen parçaları (özelliksiz; kaydın p ve el alanları yazımdan önceki hâliyle) ikinci bir yamala ile yazılır. O "
        "yazım geçerse yerel izler (yetim, duzen) silinir; iş her durumda düşer (donus false), iletisi ilk retinkidir. İki yama "
        "arasında yazma kapısı kapanırsa ikinci yama gönderilmez ve ileti 'Anytype'a yazım şu an kapalı' diye başlar (örneği yok). "
        "Belirsiz hatada ikinci yama gönderilmez. A3-19 örnekleri: öbür cihazın yereldeki bayat katkısı kayıttaki uzun süreyi kısaltmaz "
        "(gunluk.json 'katkilariBirlestir')."_s + SAYFA_KURALI},
    {u"not_bloklari"_s,
        u"NotBloklari (NotBloklari.h). islem 'duzenleme' (düzenleme metni) ve 'bloklar' → bloklar, metin (null: "
        "gösterilemez, salt okunur), duz, gorunen, html. 'okur zemini' örnekleri ayrıca ozet ve okurZemini verir: "
        "Okur'un vurgu zemini (background_color = paletin altı yuvasının Anytype rengi: yellow, red, lime, ice, orange, "
        "grey) renk sayılmaz, özete girmez; başka zemin renk sayılır (salt okunur). islem 'duzMetin' (a, b) → duzMetinden, duzdenMetin, duzOzet, "
        "ayniMetin, kapsar. islem 'icerir'. islem 'ekleriBirlestir', 'uzakEkiniEkle', 'yerelEkiniEkle' → sonuc (null: "
        "birleşmez)."_s},
    {u"not_esitle"_s,
        u"NotEsitleyici::esitle. girdi: sayfa, kesinti, defter, notlar (Okur'daki not kayıtları: anahtar → {hlc, silindi, "
        "belge}), hlcSon (Hlc'nin son konumu), cihaz, cihazAdi, saat (ms; sürüm başlığının tarihi UTC, 'dd MMM yyyy HH:mm' "
        "Türkçe), yazimIzni, duzenleme {anahtar, metin (null: bilinmiyor), oncekiler} (yoksa tarama). Okur'a yazım "
        "IsaretYazici gibi: kaydın HLC'si beklenen değilse yazılmaz; yeni HLC = gozlem(kaydın hlc'si) sonra damga(saat); "
        "silmede vurgulu kayıtta yalnız 'note' boşalır. çıktı: donus, hata, cagrilar, sayfa, defter, notlar, hlcSon, "
        "anytypeYazdi, sonuc {degisen, sayfaYaz, devamVar, sayfadaYok, yeniSurum, oncekilerEklendi, silinenler, metinler, "
        "surumler, sayfadakiler}. Adın başındaki etiket kuralı anar (P14–P20, yarım ekleme, bayat iş, rastgele). 'yerel kip' "
        "örnekleri (A2-37, yazma kapısı kapalıyken çekme ve ardından kapının açılması): girdide yerelSurer (yerelSurebilir), "
        "çıktıda oncekiSakla [{anahtar, ad, zaman, bloklar}] ve sonuc.kayitBekliyor vardır; öbür örneklerde ikisi de yoktur "
        "(yerelSurer false)."_s
            + SAYFA_KURALI},
    {u"agac"_s,
        u"SayfaAgaci (SayfaAgaci.h). islem 'tarihOzelligi': nesne (okunan nesnenin gövdesi; 'properties' nesne ya da "
        "[{key, date|value}] dizisi), ad → sonuc (ms; null: yok ya da okunamadı). Dize Qt::ISODateWithMs ile okunur; "
        "dilimsiz dize ve yalnız tarih yerel saattir, süreç UTC'de koşar (Android sınaması UTC verir). islem 'surumBloklari' "
        "(NotEsitleyici::surumBloklari, eski boş): baslik, cihazAdi, zaman (ms) → bloklar; başlığın tarihi Türkçe kısa ay "
        "adlıdır (QLocale 'MMM'), UTC."_s},
    {u"vurgu-sirasi"_s,
        u"Kendiliğinden vurgu rengi ve sayfanın not sırası (tasarım §7.10, karar P29; masaüstü Görev 9b, Android Görev 13). "
        "islem 'siradakiRenkYuvasi' (IsaretRenkleri.h): isaretler (vurgunun başladığı sayfanınkiler) → yuva: kullanılmayan "
        "ilk yuva 0–5; altısı da doluysa en son oluşturulanın (olusturma, eşitse anahtar) yuvası + 1 (mod 6). Yalnız rengi "
        "palette olan 'highlight' sayılır: altı çizgi, 'section', renk tam NOT_RENGI ('#40D6C58D', 'Not al') ve palette "
        "olmayan renk sayılmaz; renk yuva başvurusu ('@highlight-slot:<n>:<alfa>') ya da RGB'si paletteki bir yuvanınki "
        "olan hex. islem 'vurguRenkYuvasi' (KitapSayfasiPlani.h): bolum, isaretler (o bölümün), bas (yeni vurgunun başı) → "
        "yuva ve sayfa [bas, son): bas'ın not sayfasında (plan.json 'notSayfasi') başlayan işaretlerle siradakiRenkYuvasi; "
        "araya sayfa girince yuva 0'dan. islem 'sayfaNotSirasi' (IsaretPlani.h): isaretler → sira (anahtarlar): yalnız not "
        "taşıyan ya da 'section' işaretler; önce vurgusuzlar (section, NOT_RENGI ya da palette olmayan renk) olusturma "
        "sırasıyla, sonra vurgu notları (bolum, bas, son) sırasıyla; eşitlikte anahtar. Notu boş (Kotlin isBlank) vurgu "
        "listede yok. Planın 'notlar'ı (plan.json) aynı sıradadır. İşaret alanları plan.json'daki gibi; ofsetler UTF-16."_s},
    {u"defter-gruplama"_s,
        u"Defter'de sayfa notlarının gruplanması ve yazma kuralı (AA14; masaüstü DefterModeli ve VeriServisi::defterNotuYaz, "
        "Android DefterModeli ve defterYazimKarari). islem 'satirlar': girdi kitap, bolumler, okunan, isaretler, yerImleri "
        "(plan.json biçimi), buCihaz, cihazlar {kimlik: ad}, yazanCihaz {not: kimlik} (kaydın HLC'sinin cihazı), bicimli "
        "{not: {m: düzenleme metni, s: salt okunur}}, guncelleme {not: ms} (kaydın HLC zamanı; yoksa olusturma), anytypeYazdi "
        "{not: ms} (kaydı bu cihazın damgasıyla Anytype yazdı), oncekiler {not: [{a, z, m}]}, surumler {not: [{b, m}]}, simdi "
        "(ms; yeni kayıtların zamanı, Defter'in saati), saat dilimi UTC; isteğe bağlı acik [[bolum, ofset]…] (açılan bölüm "
        "satırlarının bas'ı), yazimlar [{anahtar: not anahtarı ya da 'devam:<n>' (n. grubun boş devam satırı, 1'den), metin}] "
        "(sırayla yazılır, her birinden sonra erteleme biter ve yazım yerleşir). çıktı satirlar (yazımlardan sonraki hâl; "
        "bölüm metni satırları yazılmaz): {tur: yerimi_baslik, acik} | {tur: yerimi, anahtar, baslik, tarih} | {tur: bolum, "
        "baslik, bas [bolum, ofset], son, acik} | {tur: okunmadi, baslik} | {tur: not, anahtar (devam satırında boş), metin, "
        "saltOkunur, grup ('g1', 'g2'… ilk görünüş sırasıyla; renkli vurgunun notunda boş), grupBasi, grupSonu, devam, isaret "
        "('<cihaz> · gg Aaa yyyy SS:dd', Türkçe), oncekiler [[başlık, metin]], renk (vurgusuzda null)}; kayitlar: yazıcıya "
        "giden her istek {anahtar (devam satırının yeni kaydında boş), yeni (kayıt ekleniyor), metin, taban}. Modelin ürettiği "
        "yeni anahtarlar 'fikstur-<n>' olarak yazılır (ilk görünüş sırasıyla, devam satırları dahil). islem 'yazimKarari' "
        "(§7.9, anytype::yazimKarari): simdikiDuz (kaydın düz metni; null: kayıt yok), bicimli ({m, s} ya da null), taban, "
        "metin, otekiAd, otekiZaman → metin (yazılacak; öteki hâl yalnız satır eklemişse birleşik), onceki ({a, z, m} ya da "
        "null)."_s},
    {u"kelime_anahtari"_s,
        u"Katlanmış anahtar (cekirdek/arama/Katlama.h katliAnahtar; Android foldedLookupKey). 'Sözler <n>' örnekleri: girdi "
        "yazilislar (Sözler'in 36 bölümünün sayfalarındaki blok ve dipnotlarda anlam'ı boş olmayan, metni kırpılınca boş olmayan "
        "parçaların metni olduğu gibi; tekil, UTF-16 birim sırasıyla, 1000'lik dilimler) → anahtarlar (aynı sırayla). 'kenar: …' "
        "örnekleri: girdi yazilis → anahtar. Sözleşme (Karar A2A-5, değişmez): katliAnahtar Python folded_lookup_key ve "
        "Android foldedLookupKey ile bayt bayt aynıdır (paketli sözlük veritabanının anahtarları). Yumuşak tireyi (U+00AD) "
        "çağıran önceden siler (dokunuş, seçim, boyama, arama dizini); 'yumuşak tire' örneği silinmemiş girdinin sonucudur, "
        "anahtar olarak kullanılmaz. Küçük i'den sonra gelen birleşen nokta (U+0307), hemze (ʾ) ve ayn (ʿ) korunur. "
        "Külliyattaki anlamlı parçaların hiçbirinde bu karakterler yoktur."_s},
    {u"herkul_anlam"_s,
        u"HerkulAnlamlari::kur (HerkulAnlamlari.h) app/src/main/assets/herkul külliyatından. girdi yalniz [[kitap, bölüm]…] "
        "(verildiği gibi: çift ve bilinmeyen kitap/bölüm yok sayılır; null: bütün külliyat) → kelimeSayisi, parcaSayisi, "
        "atlananBolum, ozet (dizinin tamamı: anahtar sırasıyla 'anahtar\\tanlam\\tsayi\\n' satırları, sonra "
        "'anahtar\\tkitap:bolum\\n' satırları; UTF-8, SHA-256 onaltılı), anahtarlar {anahtar: {anlamSayisi, anlamOzeti ([{anlam, "
        "sayi}] dizisinin sıkı JSON'unun SHA-256'sı; sayı azalan, eşitlikte UTF-16 sırası; külliyat metni depoya girmez), "
        "gectigiBolumler [[kitap, bölüm]]}} seçili anahtarlar için: en sık 20 (toplam sayı "
        "azalan, eşitlikte anahtar), eşit sayılı anlamı olan ilk 10, dipnotta geçen ilk 10 ve bilinmeyen bir anahtar (boş)."_s},
    {u"kelime_dizini"_s,
        u"KelimeDizini::kur (KelimeDizini.h). girdi sozluk: SozlukOzeti eşitleme belgeleriyle (SozlukBelgeleri.h): sozcuk "
        "(anahtar 'tdvId|kubbealtiId' → belge), sozcuk_bakis ve sozcuk_notu (anahtar → belge), madde_acilis ('site:maddeId' → "
        "bütün payların toplamı), tdv_gizli (slug'lar); notHlc: not anahtarı → kaydın HLC'si (null: işlev yok, notların hlc'si "
        "boş). çıktı anahtarlar (sırayla), girdiler {anahtar: {anahtar, gorunen, sozcukler [sözcük anahtarları, sırayla], "
        "bakislar [bakış anahtarları, sırayla], notlar [{anahtar, hlc}], yazilislar (sıralı), tdvListesinde, favori, ilkBakis, "
        "sonBakis, bakisSayisi}}, sayfaAnahtari {yazılış: anahtar (yoksa boş)} (girdilerin yazılışları, bakışların "
        "katliYazilis'i ve sözcüklerin katliAnahtar'ı), kitaptakiler {kitap: [anahtar]} (bakışların kitapları), tdvListesi "
        "(SozlukOzeti::tdvListesi satırlarının tdvId'leri, sıralı), ozetler {anahtar: ozet(anahtar, 'parmak-izi-1')}."_s},
    {u"kelime_plani"_s,
        u"Kelime sayfası planı (KelimeSayfasiPlani.h). islem 'planla' (kelimePlani): kelime (girdi: kelime_dizini girdileri "
        "gibi, ama sozcukler ve bakislar [{anahtar, belge}], notlar [{anahtar, belge, hlc}]), anlamlar {yazılış: [{anlam, sayi}]} "
        "(anlam kaynağının yanıtı; listede olmayan yazılışın anlamı yok; null: kaynak yok), kubbealti {kubbealtiId: {baslik, "
        "arapca (yoksa yazılmaz), anlamlar [{sira, metin}]}}, yerler {bakış anahtarı: yer etiketi işlevinin döndürdüğü} → ad, k "
        "(Okur bloklarının anahtarları, sırayla), bloklar ({type, text}, k ile aynı sırada), notlar, ozellikler, korunacakOnekler "
        "(sıralı). islem 'yerEtiketi': kitapAdi, bolumBasligi, basiliSayfa (null: yok), cevreMetin, tarih (ms), dilim (UTC'den "
        "saniye) → metin. islem 'kisaTarih' (KisaTarih.h): tur (gun | dakika), zaman (ms), dilim → metin. Adında 'dilim' geçen "
        "örnekler aynı anı iki saat diliminde (gece yarısı çevresi) biçimler. islem 'kubbealtiJson' (Kubbealtı önbellek "
        "biçimi): ozet {id, baslik, arapca?, gramer?, giris?, anlamlar [{sira, metin}], emin} → json. islem "
        "'kubbealtiJsondan': json → kayit (kubbealti biçimi; null: geçersiz)."_s},
    {u"kelime_yazici"_s,
        u"KelimeYazici (KelimeYazici.h). islem 'hesapla': plan (kelime_plani çıktısının biçimi), kayit {json: KelimeEslemesi::yaz, "
        "bozuk, yeniSurum}, bloklar (sayfanın düz blok listesi), ozellikler → islemler, yeniKayit {json, bozuk, yeniSurum}, "
        "silinenNotlar. islem 'sayfayiYaz' (KelimeYazici::sayfayiYaz; yazım izni açık, yerel defter sahte sayfanınki): sayfa, "
        "kesinti, defter, plan, yazilislar, lugat (yalnız lugataEkle verildiyse: çağrıların sırayla döndürdükleri), fazlaYasiyor "
        "(yalnız verildiyse: fazla → yanıt) → donus, hata, cagrilar, sayfa, defter, sonuc {nesne, baglantiDegisti, guncelle, "
        "arsivde, lugatta, silinenNotlar, notlar}. islem 'tekrarAnahtari' (KelimeYazici::tekrarAnahtari, nesneOlustur'un "
        "Idempotency-Key'i): anahtar, eskiKimlik (boş: yok) → tekrarAnahtari."_s + SAYFA_KURALI +
        u" 'sayfa.kanonik' [ad…] varsa sahte motor yazılan (eklenen ya da güncellenen) her metni bu kurallarla, verilen "
        "sırayla değiştirerek saklar: 'kalin' `**x**` → `<b>x</b>` (x boş olmayan en kısa eşleşme, satır sonu içermez), "
        "'gri888' `<font color=\"grey\">` → `<font color=\"#888\">`."_s},
    {u"kelime_not"_s,
        u"Kelime notlarının iki yönlü eşitlenmesi (KelimeYazici). islem 'notlariEsitle' (kelime_cek): sayfa, kesinti, defter, "
        "sira (Okur'daki notlar, olusturma sırasıyla), okur → donus, hata, cagrilar, sayfa, defter, okur (sonraki hâli), yazimlar "
        "[[not, beklenen, metin]] ve silmeler [[not, beklenen]] (bu çağrınınkiler), sonuc {degisen, sayfaYaz, saltOkunurDegisti, "
        "kayitBekliyor}. islem 'sayfayiYaz' (kelime_sayfasi, notlar da): kelime_yazici.json'daki gibi, ayrıca okur, yazimlar, "
        "silmeler. okur: bellekteki Okur {notlar {anahtar: {metin, hlc, silindi}}, durum (anytype_durum; boş değer yazımı "
        "siler), defter (Okur'un yerel defteri: notyazim), reddet, izin (yazimIzni), yerelSurer (yerelSurebilir, A2-37), sayac, "
        "ms}. Sahte Okur'un kuralları: damga() = ms ← ms + 1, HLC Hlc::bicim(ms, (++sayac) mod 9999, 'bucihaz'); yaz(not, "
        "beklenen, metin) çağrısı yazimlar'a girer; reddet, kayıt yok, silinmiş, hlc ≠ beklenen ya da kırpılmış metin boşsa "
        "null; kırpılmış metin kayıttakiyle aynıysa kaydın hlc'si; değilse kayıt {kırpılmış metin, damga(), false} olur, yeni "
        "hlc döner. sil(not, beklenen) silmeler'e girer; aynı koşullarla false, değilse kayıt {'', damga(), true}, true. saat "
        "o anki ms (çağrı içinde damgayla ilerler); cihaz 'bucihaz', cihazAdi 'Masaüstü'. Adlarda onceki_surum (iki taraf da "
        "değişti), yanki, mezar geçer."_s + SAYFA_KURALI},
    {u"cift"_s,
        u"Çift sayfa birleştirme (CiftBirlestirici.h). islem 'sec': adaylar [[created_date ms (null: tarihsiz), kimlik]] → "
        "kalan, fazlalar. islem 'tasima': kalan ve fazla TasimaGirdisi {okurBloklari, notlar (kayıt biçimi: EslemeKaydi 'n'), "
        "tasinan {fazla: {blok: imza}}, surumImzalari {not: [imza]}, silinmis, bozuk, eksikParca, yeniSurum}, fazlaBelge "
        "(fazlanın okunuşu: blocks düz, indent'li), simdi (ms), dilim (UTC'den saniye) → partiler [{capa, bloklar, "
        "fazlaBloklari, fazlaImzalari, not, surum}], birlestirilemez, neden. islem 'tara' (CiftBirlestirici::tara, .engel "
        "taraması): durumlar [[anahtar, değer]] (anytype.cift.* ve anytype.lugat.engel kayıtları, verildiği sırayla), simdi "
        "(ms) → isler, silinecek, uyarilar [{tur (kitap | kelime | lugat), ad, neden}]."_s},
    {u"lugat"_s,
        u"Lügat koleksiyonunun saf işlemleri (LugatKoleksiyonu.h). islem 'kurulumIslemleri': gorunum (varsayılan görünümün "
        "okunuşu), lugatIsareti → islemler (PATCH ops), tdvIslemi (insert_view'un indisi). islem 'uyelikIslemleri': tur "
        "(add_items | remove_items), nesneler → islemler (500'lük). islem 'kullaniciGorunumleri': koleksiyon (nesneOku gövdesi) "
        "→ gorunumler. islem 'birlesimGerekli': engel (anytype.lugat.engel değeri), fazlalar, simdi → sonuc. islem 'uyeler', "
        "'gorunumler', 'kurulu' (koleksiyonun okunuşu): koleksiyon → uyeler (collection_items) | gorunumler (dataview "
        "views) | sonuc (okur_lugat_kurulum >= 1)."_s},
    {u"kitap_kelime"_s,
        u"Kitap sayfasında kelime bağlantıları ve 🔤 listesi (SayfaYazici, Aşama 2 Görev 6). islem 'yaz' (sayfa.json'daki yazım "
        "gibi, yazilmisOkunur false): sayfa, kesinti, defter, kitap (sayfa.json biçimi), kelime {nesneler (katlı yazılış → "
        "nesne; null: kelimeNesnesi verilmedi; listede olmayan yazılışın nesnesi boş), liste [{anahtar, gorunen, nesne}] "
        "(bakilanKelimeler, sırayla), tam (kelimeDizinTam), yok (kelimeVerisiYok), bilinmeyen (A2-41; yalnız doluysa: sayfası "
        "bilinmeyen anahtar ya da katlı yazılışlar; dizin tamken de bunların kayıttaki bağlantısı ve 🔤 öğesi kalır)}, butce (yoksa sınırsız) → donus, hata, "
        "devamVar, yeniSurum, cagrilar, sayfa, defter. islem 'hesapla' (SayfaYazici::hesapla; kayıt sayfanın özelliklerinden "
        "parcalardan): sayfa, kitap, kelime → islemler, yeniKayit (EslemeKaydi::yaz), eksik, etiketler, silinenNotlar. islem "
        "'yayilim' (SayfaYazici::kelimeYayilimi, K19): yazilislar, gectigiBolumler {yazılış: [[kitap, bölüm]]}, bakisKitaplari, "
        "kitaplar {kitap: {sayfa (anytype.sayfa.<kitap>; null: yok), okunan, sayfadakiler}} → kitaplar."_s + SAYFA_KURALI},
    {u"gunluk"_s,
        u"Okuma günlüğü (OkumaGunlugu.h; Aşama 3 Ek §4.1). islem 'gunlukAylari': katkilar (gün yyyy-MM-dd → cihaz özeti → "
        "{sure, basZaman, basBolum, sonZaman, sonBolum}; ms, bölüm 0 tabanlı sıra; varsayılan değerli alan yazılmaz: 0, "
        "bölüm −1), basliklar (bölüm başlıkları sırayla; ad = bolumAraligi(i, i), aralık dışı sıra adsız), bitirmeler "
        "(sıralı ms; i. bitirmenin okuma sırası i + 1; günü: an bir katkının [basZaman, sonZaman] aralığındaysa (uçlar dahil) o "
        "katkının gün anahtarı, birden çoksa en erken gün, geçersiz gün anahtarı ve basZaman <= 0 katkı sayılmaz; hiçbirinde "
        "değilse dilimdeki tarih — "
        "A3-15), dilim (hesaplayan cihazın IANA dilimi; yaz saati kurallarıyla, sabit ofset değil) → aylar [{ay yyyy-MM, "
        "satirlar}]. Satır '<g Aaa yyyy> · <süre> · <baş> → <son>[ · Kitabı bitirdin[ (N. okuma)]]'; süre (ms + 30 sn) / "
        "1 dk'ya yuvarlanır, 0 → parça yok; gün eşiği ham toplam < 60 000 ms (bitirme günü hariç; katkısız bitirme günü "
        "süresiz satır). Uçlar: baş = basZaman'ı en küçük ve basBolum ≥ 0 olan katkı, son = sonZaman'ı en büyük ve sonBolum "
        "≥ 0 olan; eşitlikte cihaz özeti sırasında (artan) ilki. Aynı güne iki bitirme düşerse sonuncunun sırası. islem 'bolumAdlari': "
        "kitap, basliklar → adlar (bolumAraligi(i, i); Android kendi külliyatıyla karşılaştırır). islem 'katkilariBirlestir' "
        "(A3-19, Ek §6): yerel (cihazın okuma_kaydi'sindeki bütün cihazların katkıları; öbür cihazınki bayat olabilir), "
        "kayitta (sayfanın eşleme kaydındaki katkılar) → katkilar: gün × cihaz katkısı iki yanda da varsa sure'si BÜYÜK olan "
        "bütünüyle alınır (alan alan karıştırılmaz), sure eşitse yereldeki; yalnız bir yanda olan aynen girer. Sayfa yazıcı "
        "günlüğü ve kayda yazılacak katkıları bu birleşimden kurar (sayfa.json 'A3-19' örnekleri)."_s},
    {u"ozellikler"_s,
        u"Kitap özellikleri, bitirme ve Durum (KitapOzellikleri.h; Aşama 3 Ek §4.2, §4.3). islem 'kitapOzellikleri': "
        "bolumUzunluklari (Bolum::metin.size(), UTF-16), okunan [{bolum, ilk, son}] (ms), bitirmeler (kayıttaki), katkilar "
        "(gunluk.json biçimi), kitap {ilerleme, sonOkuma, favori}, notSayisi, vurguSayisi, yerImiSayisi, kelimeSayisi, "
        "kelimeSayisiBilinmiyor, oncekiDegerler (kayıttaki 'p'); varsayılan değerli sayı/bool alanı yazılmaz → ozellikler, "
        "bitirmeler. Bitirme öğesi bu dosyada girdide de çıktıda da (islem 'bitirmeleriBirlestir' dahil) aynı biçimde: "
        "bölümü bilinmiyorsa (-1) yalın an (ms), biliniyorsa [an, eşiği geçen bölüm]; JSON türü ikisini ayırır. Bu, "
        "kayit.json'daki eşleme kaydının 'bt'sinden farklıdır: kayıt öğeyi hep [an, bölüm] yazar (bilinmiyorsa [an,-1]) ve "
        "eski yalın an öğesini okur; ikisi aynı Bitirme {an, bölüm} değerini taşır (yalın an == [an,-1]). Bu okuma = son'u son bitirmeden büyük okunan kayıtları (bitirme yoksa hepsi); oran = bu okumadaki "
        "bölümlerin (aralık içi, her bölüm bir kez) uzunluğu / bütün uzunluk (toplam 0 → 0). Önce kayıttaki bitirmeler "
        "birleşir; oran ≥ 0.9 ise yeni bitirme = sayılan kayıtların en büyük son'u, bölümü o kaydın bölümü (eşit son'da büyük "
        "sıra), son bitirmeden 86 400 000 ms'den az sonraysa yok. Birleştirme: an artan, eşit anda bölüm azalan sıraya "
        "dizilir (yeni bitirmeyle aynı eşitlik kuralı: büyük, bilinen bölüm -1'den önce), son kalandan 86 400 000 ms'den az "
        "sonra olan düşer (erken, bölümüyle kalır). okur_ilerleme "
        "= round(float(ilerleme) × 100) (oran önce 32 bit float'a indirilir, A3-14; yarım yukarı) 0–100 (sayı değilse 0); "
        "okur_baslama = en erken (sure > 0 katkının basZaman'ı, "
        "okunan.ilk, oncekiDegerler.okur_baslama); okur_son_okuma = en geç (kitap.sonOkuma, katkıların sonZaman'ı, "
        "oncekiDegerler.okur_son_okuma); 0 ve altı an kaynak değildir, kaynak yoksa anahtar yok; okur_bitirme = son bitirme "
        "(yoksa yok); okur_okuma_sayisi = bitirme sayısı; okur_kelime_sayisi kelimeSayisiBilinmiyor iken yok; okur_durum "
        "'Bitti' ya da 'Okunuyor': son bitirme B varsa ve (B'den sonraki oran ≥ 0.9 — 24 saat birleşmesiyle düşmüş tam "
        "okuma — ya da B'den sonra son'u ilerleyip ilk'i B'den büyük olmayan ve bölümü B'nin bölümü olmayan kayıtların oranı "
        "< 0.1; ilk kez B'den sonra okunan bitirme kuyruğu da eşiği geçen bölümün devamı da sayılmaz) 'Bitti'. Tarihler RFC 3339 UTC, saniyeye kesilmiş "
        "(yyyy-MM-dd'T'HH:mm:ss'Z'); kayıttaki tarih ISO (milisaniyeli de) okunur. islem 'bitirmeleriBirlestir': bitirmeler "
        "→ bitirmeler. islem 'notSayisi': bolumler (plan.json biçimi), isaretler → sayi (notlu işaretler: vurgusuzlar — bölüm "
        "notu, NOT_RENGI, paletsiz renk — (bölüm, notSayfasi.bas) başına bir, bölümü aralık dışındaki vurgusuz not tek başına "
        "bir; notlu palet vurgusu ve altı çizgi birer). islem 'vurguSayisi': isaretler → sayi (altı çizili ya da metni boyayan "
        "vurgu: tür bölüm notu değil ve renk büyük/küçük harf duyarsız NOT_RENGI değil; notlu dahil). islem 'rfc3339': ms "
        "dizisi → metinler. islem 'bolumUzunluklari': kitap → uzunluklar (Android kendi külliyatıyla karşılaştırır). "
        "islem 'isteDegiseniBirak' (OzellikDegeri.h; iki yazıcının iş sonu geri okuması): yazilacak, kayitli (yeni kaydın "
        "değerleri), eskiKayitli (işten önceki kaydınkiler), ilk ve geri (işin başında ve sonunda sayfada okunan), geriKayitli "
        "(sonda okunan sayfanın kendi kaydı; çözülemediyse boş) → yazilacak, kayitli: yazılacak özelliğin geri okunan değeri "
        "ilk'tekine, yazılacak olana ya da — geriKayitli'da o ad varsa — oradakine ayniDeger ile eşitse yazılır; hiçbirine "
        "eşit değilse kullanıcınındır: yazilacak'tan çıkar, kayitli'da eskiKayitli'daki değere döner (orada yoksa silinir)."_s},
    {u"oturum"_s,
        u"OturumKilidi (OturumKilidi.h). islem 'karar': kayit (OturumKaydi JSON'u), cihaz, acilis, simdi, agVar, "
        "sahibiydik, kaydediyordu, canliGozlemi? → karar, yanitYok. islem 'yanitYok'. islem 'jsondan' (metin) → kayit, "
        "bos, json, karar (A, 100, 5000, ağ var). islem 'nabiz': aynı NabizIzleyici'yle sırayla gözlenen adımlar → canli."_s},
};

// ---------------------------------------------------------------------------------------------- saf tablolar

QJsonValue ya(const std::optional<QString>& s) { return s ? QJsonValue(*s) : QJsonValue(); }

void ozetOrnekleri()
{
    int i = 0;
    for (const auto& [ad, m] : o::ozetMetinleri()) {
        QJsonObject blok{{u"type"_s, i % 2 ? u"toggle"_s : u"paragraph"_s}, {u"text"_s, m}};
        if (i % 3 == 2) blok[u"align"_s] = u"center"_s;
        ++i;
        const QJsonArray bloklar = NotBloklari::bloklar(m);
        o::kaydet(u"ozet"_s, {{u"metin"_s, m}, {u"blok"_s, blok}, {u"bloklar"_s, bloklar}},
            {{u"sha256"_s, QString::fromLatin1(QCryptographicHash::hash(m.toUtf8(), QCryptographicHash::Sha256).toHex())},
                {u"metin"_s, EslemeKaydi::metinOzeti(m)}, {u"ozet16"_s, ozet16(m)}, {u"duz"_s, NotBloklari::duzOzet(m)},
                {u"uretim"_s, EslemeKaydi::uretimOzeti(blok)}, {u"not"_s, NotBloklari::ozet(bloklar)}},
            u"özet: "_s + ad);
    }
}

QJsonObject cozCiktisi(const EslemeKaydi& c)
{
    QStringList kimlikler(c.kimlikler().begin(), c.kimlikler().end());
    QJsonObject o{{u"kayit"_s, o::kayitJson(c)}, {u"yaz"_s, c.yaz()}, {u"parcalar"_s, o::parcalarJsonu(c.parcalar())},
        {u"kimlikler"_s, o::siraliDizi(kimlikler)}, {u"bozuk"_s, c.bozuk}, {u"yeniSurum"_s, c.yeniSurum}};
    if (c.gunlukEksik()) o[u"gunlukEksik"_s] = true;   // A3-8; yoksa yazılmaz
    if (c.eksikParca) o[u"eksikParca"_s] = true;       // tek JSON'da yalnız nesne olmayan "a" (C7); yoksa yazılmaz
    return o;
}
QJsonObject parcalardanCiktisi(const EslemeKaydi& c)
{
    QJsonObject o{{u"yaz"_s, c.yaz()}, {u"bozuk"_s, c.bozuk}, {u"eksikParca"_s, c.eksikParca}, {u"yeniSurum"_s, c.yeniSurum}};
    // A3-8: okunamayan ay girdisi varsa (yoksa alanlar yazılmaz) bayrak ve geri yazılan parçalar (girdiyle bayt bayt aynı).
    if (c.gunlukEksik()) {
        o[u"gunlukEksik"_s] = true;
        o[u"parcalar"_s] = o::parcalarJsonu(c.parcalar());
    }
    return o;
}

void kayitOrnekleri()
{
    const EslemeKaydi ornek = o::ornekKayit(), buyuk = o::buyukKayit();
    const auto coz = [](const QString& ad, const QString& json) {
        o::kaydet(u"kayit"_s, {{u"json"_s, json}}, cozCiktisi(EslemeKaydi::coz(json)), u"coz: "_s + ad);
    };
    coz(u"bütün alanlar"_s, ornek.yaz());
    coz(u"parçalı büyük kayıt"_s, buyuk.yaz());
    coz(u"boş metin (sayfa yazılmamış)"_s, QString());
    for (const QString& m : o::bozukKayitMetinleri()) coz(u"bozuk "_s + m, m);
    coz(u"yeni sürüm (s:4)"_s, u"{\"s\":4,\"b\":\"başka biçim\"}"_s);

    QJsonObject tam = o::parcalarJsonu(buyuk.parcalar());
    tam[u"okur_kitap_kimligi"_s] = u"herkul:risale:sozler"_s;   // kayda ait olmayan özellik
    const auto parcalardan = [](const QString& ad, const QJsonObject& oz) {
        o::kaydet(u"kayit"_s, {{u"ozellikler"_s, oz}}, parcalardanCiktisi(EslemeKaydi::parcalardan(oz)),
            u"parçalardan: "_s + ad);
    };
    parcalardan(u"tam"_s, tam);
    QJsonObject eksik = tam;
    for (int i = 1; i < EslemeKaydi::PARCA_SAYISI; ++i)
        if (!eksik.value(EslemeKaydi::parcaAnahtari(i)).toString().isEmpty()) {
            eksik.remove(EslemeKaydi::parcaAnahtari(i));
            break;
        }
    parcalardan(u"eksik parça"_s, eksik);
    QJsonObject bozukParca = tam;
    for (int i = 1; i < EslemeKaydi::PARCA_SAYISI; ++i)
        if (!bozukParca.value(EslemeKaydi::parcaAnahtari(i)).toString().isEmpty()) {
            bozukParca[EslemeKaydi::parcaAnahtari(i)] = u"{bozuk"_s;
            break;
        }
    parcalardan(u"parça bozuk"_s, bozukParca);
    QJsonObject basBozuk = tam;
    basBozuk[EslemeKaydi::parcaAnahtari(0)] = u"[1"_s;
    parcalardan(u"baş bozuk"_s, basBozuk);
    QJsonObject yeni = tam;
    yeni[EslemeKaydi::parcaAnahtari(0)] = u"{\"s\":4,\"q\":16}"_s;
    parcalardan(u"yeni sürüm"_s, yeni);
    parcalardan(u"hepsi boş"_s, QJsonObject{{EslemeKaydi::parcaAnahtari(0), QString()}});
    parcalardan(u"tek parça kayıt"_s, o::parcalarJsonu(ornek.parcalar()));

    o::kaydet(u"kayit"_s, {{u"json"_s, buyuk.yaz()}, {u"mevcut"_s, o::parcalarJsonu(ornek.parcalar())}},
        {{u"set"_s, buyuk.degisenParcalar(o::parcalarJsonu(ornek.parcalar()))}}, u"değişen parçalar: küçükten büyüğe"_s);
    o::kaydet(u"kayit"_s, {{u"json"_s, buyuk.yaz()}, {u"mevcut"_s, o::parcalarJsonu(buyuk.parcalar())}},
        {{u"set"_s, buyuk.degisenParcalar(o::parcalarJsonu(buyuk.parcalar()))}}, u"değişen parçalar: aynı kayıt"_s);

    // Aşama 2 (A2-1, A2-26): süren birleştirme (ta) ve kelime bağlantıları (kl; nesneler "kn" parçalarında) → kayıt sürümü 2.
    const EslemeKaydi ta = o::tasinanliKayit(), kl = o::kelimeliKayit(), kn = o::cokNesneliKayit();
    EslemeKaydi ikisi = kl;
    ikisi.tasinan = ta.tasinan;
    coz(u"Aşama 2: süren birleştirme (ta)"_s, ta.yaz());
    coz(u"Aşama 2: kelime bağlantıları (kl)"_s, kl.yaz());
    coz(u"Aşama 2: ta ve kl"_s, ikisi.yaz());
    coz(u"Aşama 2: dizi biçimli eski imleç"_s, QString(ta.yaz()).replace(
        u"\"ta\":{\"F\":{\"b1\":\"0123456789ab\",\"b2\":\"ba9876543210\"}}"_s, u"\"ta\":{\"F\":[\"b1\"]}"_s));
    parcalardan(u"Aşama 2: süren birleştirme (ta)"_s, o::parcalarJsonu(ta.parcalar()));
    parcalardan(u"Aşama 2: ta ve kl"_s, o::parcalarJsonu(ikisi.parcalar()));
    parcalardan(u"Aşama 2: kelime nesneleri parçalarda (kn)"_s, o::parcalarJsonu(kn.parcalar()));
    parcalardan(u"Aşama 2: eski biçim (kl.n baş parçada)"_s, o::eskiBicim(kl));
    o::kaydet(u"kayit"_s, {{u"json"_s, ta.yaz()}, {u"mevcut"_s, o::parcalarJsonu(ornek.parcalar())}},
        {{u"set"_s, ta.degisenParcalar(o::parcalarJsonu(ornek.parcalar()))}}, u"değişen parçalar: imleç eklenince"_s);
    EslemeKaydi kn2 = kn;
    kn2.kelimeler.nesneler.insert(u"yeni"_s, u"n-yeni"_s);
    o::kaydet(u"kayit"_s, {{u"json"_s, kn2.yaz()}, {u"mevcut"_s, o::parcalarJsonu(kn.parcalar())}},
        {{u"set"_s, kn2.degisenParcalar(o::parcalarJsonu(kn.parcalar()))}}, u"değişen parçalar: yeni kelime bağlantısı"_s);

    // Aşama 3 (Ek §6, A3-1/C1, C7): 📖 günlüğü ("g", ay girdileri "a" parçalarda) ve bitirmeler ("bt") → kayıt sürümü 3.
    const EslemeKaydi gk = o::gunlukluKayit();
    coz(u"Aşama 3: günlük ve bitirmeler"_s, gk.yaz());
    const QString bt = QJsonDocument(QJsonObject{{u"bt"_s, QJsonDocument::fromJson(gk.yaz().toUtf8()).object().value(u"bt"_s)}})
                           .toJson(QJsonDocument::Compact).mid(1).chopped(1);
    const qint64 b1 = gk.bitirmeler.constFirst().an, b2 = gk.bitirmeler.constLast().an;
    coz(u"Aşama 3: eski tek değerli bitirme"_s, QString(gk.yaz()).replace(bt, u"\"bt\":[%1,[%2,-1]]"_s.arg(b1).arg(b2)));
    coz(u"Aşama 3: bozuk bitirme"_s, QString(gk.yaz()).replace(bt, u"\"bt\":[[1,2,3]]"_s));
    EslemeKaydi yb = o::ornekKayit();
    yb.bitirmeler = {gk.bitirmeler.constFirst()};
    coz(u"Aşama 3: yalnız bitirme"_s, yb.yaz());
    parcalardan(u"Aşama 3: günlük parçalarda"_s, o::parcalarJsonu(gk.parcalar()));
    {
        // Ay girdisinin katkı dizisi 4 öğeli: o ay okunmaz, girdi aynen saklanır (A3-8: gunlukEksik; eksik parça değil).
        QJsonObject oz = o::parcalarJsonu(gk.parcalar());
        for (int i = 1; i < EslemeKaydi::PARCA_SAYISI; ++i) {
            const QString anahtar = EslemeKaydi::parcaAnahtari(i);
            QJsonObject parca = QJsonDocument::fromJson(oz.value(anahtar).toString().toUtf8()).object();
            QJsonObject a = parca.value(u"a"_s).toObject();
            if (!a.contains(u"2026-12"_s)) continue;
            QJsonObject ay = a.value(u"2026-12"_s).toObject(), c = ay.value(u"c"_s).toObject(), gun = c.value(u"01"_s).toObject();
            gun[gun.keys().constFirst()] = QJsonArray{1, 2, 3, 4};
            c[u"01"_s] = gun;
            ay[u"c"_s] = c;
            a[u"2026-12"_s] = ay;
            parca[u"a"_s] = a;
            oz[anahtar] = QString::fromUtf8(QJsonDocument(parca).toJson(QJsonDocument::Compact));
        }
        parcalardan(u"Aşama 3: bozuk ay girdisi"_s, oz);
    }
    {
        // Tek JSON'da okunamayan ay girdileri (dize; "i"si olan ama katkısı bozuk nesne; geçersiz ay anahtarı): aynen
        // saklanır, yaz girdiyle aynı; "i"si dize olan girdinin bloğu kimliklerde. "a" nesne değilse eksik parça (C7).
        QJsonObject j = QJsonDocument::fromJson(gk.yaz().toUtf8()).object();
        QJsonObject a = j.value(u"a"_s).toObject();
        a[u"2026-10"_s] = u"bozuk"_s;
        QJsonObject kasim = a.value(u"2026-11"_s).toObject();
        kasim[u"c"_s] = QJsonObject{{u"30"_s, 5}};
        a[u"2026-11"_s] = kasim;
        a[u"2026-13"_s] = QJsonObject{{u"i"_s, u"g13"_s}, {u"c"_s, QJsonObject{}}};
        j[u"a"_s] = a;
        coz(u"Aşama 3: okunamayan ay girdileri aynen"_s, QString::fromUtf8(QJsonDocument(j).toJson(QJsonDocument::Compact)));
        j[u"a"_s] = QJsonArray{};
        coz(u"Aşama 3: a nesne değil"_s, QString::fromUtf8(QJsonDocument(j).toJson(QJsonDocument::Compact)));
    }
    EslemeKaydi bugun = gk;
    bugun.gunluk.aylar[u"2026-12"_s].katkilar[u"14"_s][cihazOzeti(u"cihazA"_s)] =
        GunKatkisi{180'000, b2 + 43'200'000, 24, b2 + 43'380'000, 24};
    o::kaydet(u"kayit"_s, {{u"json"_s, bugun.yaz()}, {u"mevcut"_s, o::parcalarJsonu(gk.parcalar())}},
        {{u"set"_s, bugun.degisenParcalar(o::parcalarJsonu(gk.parcalar()))}}, u"değişen parçalar: bugün okununca"_s);
    EslemeKaydi yeniAy = gk;
    yeniAy.gunluk.aylar[u"2027-01"_s].blok = u"g01"_s;
    o::kaydet(u"kayit"_s, {{u"json"_s, yeniAy.yaz()}, {u"mevcut"_s, o::parcalarJsonu(gk.parcalar())}},
        {{u"set"_s, yeniAy.degisenParcalar(o::parcalarJsonu(gk.parcalar()))}}, u"değişen parçalar: yeni ay"_s);
}

// ---------------------------------------------------------------------------------------------- Aşama 2: külliyattan

const QString SOZLER = u"herkul:risale:sozler"_s;

// Sözler'in bütün anlamlı parçalarının yazılışları ve kenar durumları (kelime_anahtari.json).
void kelimeAnahtariOrnekleri()
{
    const Kulliyat k(Kaynaklar::herkulKoku());
    const auto kitap = k.kitap(SOZLER);
    QVERIFY(kitap);
    QSet<QString> yazilislar;
    const int n = int(k.bolumler(*kitap).size());
    QCOMPARE(n, 36);
    for (int b = 0; b < n; ++b) {
        const Bolum bolum = k.bolum(*kitap, b);
        for (const Sayfa& sayfa : bolum.sayfalar)
            for (const QList<Blok>* liste : {&sayfa.bloklar, &sayfa.dipnotlar})
                for (const Blok& bl : *liste)
                    for (const Parca& p : bl.parcalar)
                        if (!p.anlam.isEmpty() && !p.metin.trimmed().isEmpty()) yazilislar.insert(p.metin);
    }
    QStringList l(yazilislar.begin(), yazilislar.end());
    std::sort(l.begin(), l.end());
    for (qsizetype i = 0; i < l.size(); i += 1000) {
        const QStringList dilim = l.mid(i, 1000);
        QStringList anahtarlar;
        for (const QString& y : dilim) anahtarlar << katliAnahtar(y);
        o::kaydet(u"kelime_anahtari"_s, {{u"yazilislar"_s, QJsonArray::fromStringList(dilim)}},
            {{u"anahtarlar"_s, QJsonArray::fromStringList(anahtarlar)}}, u"Sözler %1"_s.arg(i / 1000 + 1, 2, 10, QChar(u'0')));
    }
    for (const auto& [ad, y] : o::kelimeAnahtariSatirlari())
        o::kaydet(u"kelime_anahtari"_s, {{u"yazilis"_s, y}}, {{u"anahtar"_s, katliAnahtar(y)}}, u"kenar: "_s + QString::fromUtf8(ad));
}

// Herkul anlam dizini: Sözler, seçili bölümler, boş küme ve bütün külliyat (herkul_anlam.json).
void herkulOrnekleri()
{
    const Kulliyat k(Kaynaklar::herkulKoku());
    const auto kitap = k.kitap(SOZLER);
    QVERIFY(kitap);
    const auto kos = [&k](const QString& ad, const QList<KitapBolumu>* yalniz,
                         const std::function<QStringList(const HerkulAnlamlari&)>& secici) {
        const auto h = HerkulAnlamlari::kur(k, yalniz);
        QVERIFY2(h, qPrintable(ad));
        QStringList secili = secici(*h);
        secili << u"yok-boyle-bir-kelime"_s;
        QJsonObject anahtarlar;
        for (const QString& a : std::as_const(secili))
            anahtarlar[a] = QJsonObject{{u"anlamSayisi"_s, h->anlamlar(a).size()},
                {u"anlamOzeti"_s, QString::fromLatin1(QCryptographicHash::hash(
                    o::sikiJson(o::anlamlarJson(h->anlamlar(a))), QCryptographicHash::Sha256).toHex())},
                {u"gectigiBolumler"_s, o::kitapBolumleriJson(h->gectigiBolumler(a))}};
        o::kaydet(u"herkul_anlam"_s, {{u"yalniz"_s, yalniz ? QJsonValue(o::kitapBolumleriJson(*yalniz)) : QJsonValue()}},
            {{u"kelimeSayisi"_s, h->kelimeSayisi()}, {u"parcaSayisi"_s, h->parcaSayisi()}, {u"atlananBolum"_s, h->atlananBolum()},
                {u"ozet"_s, QString::fromLatin1(o::herkulOzeti(*h))}, {u"anahtarlar"_s, anahtarlar}},
            ad);
    };
    // En sık 20 (toplam sayı azalan, eşitlikte anahtar), eşit sayılı anlamı olan ilk 10, dipnotta geçen ilk 10.
    const auto enSik = [](const HerkulAnlamlari& h) {
        QList<std::pair<int, QString>> l;
        for (const QString& a : h.anahtarlar()) {
            int n = 0;
            for (const AnlamSayisi& x : h.anlamlar(a)) n += x.sayi;
            l << std::pair{-n, a};
        }
        std::sort(l.begin(), l.end());
        QStringList r;
        for (qsizetype i = 0; i < std::min<qsizetype>(20, l.size()); ++i) r << l[i].second;
        return r;
    };
    QSet<QString> dipnotta;
    const int n = int(k.bolumler(*kitap).size());
    for (int b = 0; b < n; ++b)
        for (const Sayfa& sayfa : k.bolum(*kitap, b).sayfalar)
            for (const Blok& bl : sayfa.dipnotlar)
                for (const Parca& p : bl.parcalar)
                    if (!p.anlam.isEmpty() && !katliAnahtar(p.metin).isEmpty()) dipnotta.insert(katliAnahtar(p.metin));
    const auto sozlerSecimi = [&](const HerkulAnlamlari& h) {
        QStringList r = enSik(h);
        int esit = 0, dip = 0;
        for (const QString& a : h.anahtarlar()) {
            const QList<AnlamSayisi> l = h.anlamlar(a);
            bool e = false;
            for (qsizetype i = 1; i < l.size(); ++i) e = e || l[i - 1].sayi == l[i].sayi;
            if (e && esit < 10 && !r.contains(a)) {
                r << a;
                ++esit;
            }
        }
        QStringList d(dipnotta.begin(), dipnotta.end());
        std::sort(d.begin(), d.end());
        for (const QString& a : std::as_const(d))
            if (dip < 10 && !r.contains(a)) {
                r << a;
                ++dip;
            }
        return r;
    };
    QList<KitapBolumu> sozler;
    for (int b = 0; b < n; ++b) sozler << KitapBolumu{SOZLER, b};
    kos(u"Sözler (36 bölüm)"_s, &sozler, sozlerSecimi);
    const QList<KitapBolumu> yalniz{{SOZLER, 2}, {SOZLER, 0}, {SOZLER, 0}, {u"yok:boyle:kitap"_s, 1}, {SOZLER, 999}};
    kos(u"yalnız bölümler (çift, bilinmeyen kitap ve bölüm yok sayılır)"_s, &yalniz, enSik);
    const QList<KitapBolumu> bos;
    kos(u"boş küme"_s, &bos, enSik);
    kos(u"bütün külliyat"_s, nullptr, enSik);
}

// Okuma günlüğü (gunluk.json): ortak örnekler (OrtakSenaryo.h; tst_anytype_gunluk beklenenleri denetler) ve Sözler'in
// bölüm adları.
void gunlukFiksturu()
{
    const QStringList basliklar = o::sozlerBasliklari();
    QCOMPARE(basliklar.size(), 36);
    const QList<Bolum> bolumler = o::basliklardanBolumler(basliklar);
    for (const o::GunlukOrnegi& g : o::gunlukOrnekleri()) {
        const QTimeZone dilim = g.dilim();
        QVERIFY2(dilim.isValid(), qPrintable(g.ad));
        const QList<GunlukAyi> aylar = gunlukAylari(g.katkilar, bolumler, g.bitirmeler, dilim);
        QVERIFY2(aylar == g.beklenen, qPrintable(g.ad));   // yanlış davranış fikstüre yazılmasın
        QJsonArray bitirmeler;
        for (qint64 b : g.bitirmeler) bitirmeler << b;
        o::kaydet(u"gunluk"_s,
            {{u"islem"_s, u"gunlukAylari"_s}, {u"katkilar"_s, o::gunlukKatkilariJson(g.katkilar)},
                {u"basliklar"_s, QJsonArray::fromStringList(basliklar)}, {u"bitirmeler"_s, bitirmeler},
                {u"dilim"_s, QString::fromLatin1(dilim.id())}},
            {{u"aylar"_s, o::gunlukAylariJson(aylar)}}, g.ad);
    }
    for (const o::BirlesimOrnegi& b : o::birlesimOrnekleri()) {
        const GunlukKatkilari birlesik = katkilariBirlestir(b.yerel, b.kayitta);
        QVERIFY2(birlesik == b.beklenen, qPrintable(b.ad));   // yanlış davranış fikstüre yazılmasın
        o::kaydet(u"gunluk"_s,
            {{u"islem"_s, u"katkilariBirlestir"_s}, {u"yerel"_s, o::gunlukKatkilariJson(b.yerel)},
                {u"kayitta"_s, o::gunlukKatkilariJson(b.kayitta)}},
            {{u"katkilar"_s, o::gunlukKatkilariJson(birlesik)}}, b.ad);
    }
    QStringList adlar;
    for (int i = 0; i < bolumler.size(); ++i) adlar << bolumAraligi(bolumler, i, i);
    o::kaydet(u"gunluk"_s,
        {{u"islem"_s, u"bolumAdlari"_s}, {u"kitap"_s, u"herkul:risale:sozler"_s},
            {u"basliklar"_s, QJsonArray::fromStringList(basliklar)}},
        {{u"adlar"_s, QJsonArray::fromStringList(adlar)}}, u"sozler_bolum_adlari"_s);
}

// Kitap özellikleri (ozellikler.json): ortak örnekler (OrtakSenaryo.h; tst_anytype_ozellikler beklenenleri denetler),
// sayımlar, rfc3339 ve Sözler'in bölüm uzunlukları.
void ozellikFiksturu()
{
    for (const o::OzellikOrnegi& x : o::ozellikOrnekleri()) {
        const KitapOzellikSonucu s = kitapOzellikleri(x.girdi);
        QVERIFY2(s.ozellikler == x.beklenen && s.bitirmeler == x.beklenenBitirmeler, qPrintable(x.ad));   // yanlış davranış fikstüre yazılmasın
        o::kaydet(u"ozellikler"_s, o::ozellikGirdisiJson(x.girdi),
            {{u"ozellikler"_s, s.ozellikler}, {u"bitirmeler"_s, o::bitirmelerJson(s.bitirmeler)}}, x.ad);
    }
    for (const auto& [ad, bitirmeler] : o::birlestirmeOrnekleri())
        o::kaydet(u"ozellikler"_s, {{u"islem"_s, u"bitirmeleriBirlestir"_s}, {u"bitirmeler"_s, o::bitirmelerJson(bitirmeler)}},
            {{u"bitirmeler"_s, o::bitirmelerJson(bitirmeleriBirlestir(bitirmeler))}}, ad);
    for (const o::IsteDegisenOrnegi& x : o::isteDegisenOrnekleri()) {
        QJsonObject yazilacak = x.yazilacak, kayitli = x.kayitli;
        ozellik_degeri::isteDegiseniBirak(&yazilacak, &kayitli, x.eskiKayitli, x.ilk, x.geri, x.geriKayitli);
        QVERIFY2(yazilacak == x.beklenenYazilacak && kayitli == x.beklenenKayitli, qPrintable(x.ad));   // yanlış davranış fikstüre yazılmasın
        o::kaydet(u"ozellikler"_s,
            {{u"islem"_s, u"isteDegiseniBirak"_s}, {u"yazilacak"_s, x.yazilacak}, {u"kayitli"_s, x.kayitli},
                {u"eskiKayitli"_s, x.eskiKayitli}, {u"ilk"_s, x.ilk}, {u"geri"_s, x.geri}, {u"geriKayitli"_s, x.geriKayitli}},
            {{u"yazilacak"_s, yazilacak}, {u"kayitli"_s, kayitli}}, x.ad);
    }
    const QList<Bolum>& bolumler = o::sozlerIlkBolumleri();
    for (const o::SayimOrnegi& x : o::sayimOrnekleri()) {
        const bool notMu = x.islem == u"notSayisi"_s;
        const int sayi = notMu ? notSayisi(x.isaretler, bolumler) : vurguSayisi(x.isaretler);
        QVERIFY2(sayi == x.beklenen, qPrintable(x.ad));
        QJsonObject girdi{{u"islem"_s, x.islem}, {u"isaretler"_s, o::isaretlerJson(x.isaretler)}};
        if (notMu) girdi[u"bolumler"_s] = o::bolumlerJson(bolumler);
        o::kaydet(u"ozellikler"_s, girdi, {{u"sayi"_s, sayi}}, x.ad);
    }
    QJsonArray ms, metinler;
    for (const auto& [m, metin] : o::rfc3339Ornekleri()) {
        QCOMPARE(kisa_tarih::rfc3339(m), metin);
        ms << m;
        metinler << metin;
    }
    o::kaydet(u"ozellikler"_s, {{u"islem"_s, u"rfc3339"_s}, {u"ms"_s, ms}}, {{u"metinler"_s, metinler}}, u"rfc3339_utc"_s);
    const QList<int>& uzunluklar = o::sozlerBolumUzunluklari();
    QCOMPARE(uzunluklar.size(), 36);
    QJsonArray u;
    for (int x : uzunluklar) u << x;
    o::kaydet(u"ozellikler"_s, {{u"islem"_s, u"bolumUzunluklari"_s}, {u"kitap"_s, u"herkul:risale:sozler"_s}},
        {{u"uzunluklar"_s, u}}, u"sozler_bolum_uzunluklari"_s);
}

QJsonObject notBloklariCiktisi(const QJsonArray& b)
{
    return {{u"bloklar"_s, b}, {u"metin"_s, ya(NotBloklari::metin(b))}, {u"duz"_s, NotBloklari::duzMetin(b)},
        {u"gorunen"_s, NotBloklari::gorunenMetin(b)}, {u"html"_s, NotBloklari::html(b)}};
}

void notBloklariOrnekleri()
{
    const auto duzenleme = [](const QString& ad, const QString& m) {
        o::kaydet(u"not_bloklari"_s, {{u"islem"_s, u"duzenleme"_s}, {u"duzenleme"_s, m}},
            notBloklariCiktisi(NotBloklari::bloklar(m)), u"düzenleme: "_s + ad);
    };
    for (const o::GidisDonus& g : o::gidisDonusSatirlari()) duzenleme(QString::fromUtf8(g.ad), g.metin);
    duzenleme(u"çok satır"_s, o::COK_SATIRLI_NOT);
    duzenleme(u"html"_s, o::HTML_NOTU);
    for (const auto& [ad, b] : o::temsilEdilemeyenSatirlar())
        o::kaydet(u"not_bloklari"_s, {{u"islem"_s, u"bloklar"_s}, {u"bloklar"_s, b}}, notBloklariCiktisi(b),
            u"gösterilemez: "_s + QString::fromUtf8(ad));
    // Görev 9b (§7.10, m4): Okur'un vurgu zemini (paletin altı yuvasının Anytype karşılığı) notu salt okunur yapmaz; metin,
    // özet, düz ve görünen metin zeminsiz hâliyle aynı. "okurZemini" çıktısı: zemin Okur'un mu.
    for (int y = 0; y < 6; ++y) {
        const QString z = anytypeRengi(renkBasvurusu(y, TUR_VURGU));
        const QJsonArray b = NotBloklari::zeminli(NotBloklari::bloklar(u"# Baş\n- bir **iki**\ndört"_s), z);
        QJsonObject c = notBloklariCiktisi(b);
        c.insert(u"ozet"_s, NotBloklari::ozet(b));
        c.insert(u"okurZemini"_s, NotBloklari::okurZemini(z));
        o::kaydet(u"not_bloklari"_s, {{u"islem"_s, u"bloklar"_s}, {u"bloklar"_s, b}}, c,
            u"okur zemini: yuva %1 (%2)"_s.arg(y).arg(z));
    }
    const QJsonArray isaretli{o::par(u"bir <font color=\"red\">**iki**</font> <u>üç</u> [dört](https://a.b/c_(d)) `beş*` ~~altı~~ a\\_b \\<u>"_s),
        QJsonObject{{u"type"_s, u"image"_s}}, o::blok(u"checkbox"_s, u"x"_s, {{u"checked"_s, true}})};
    o::kaydet(u"not_bloklari"_s, {{u"islem"_s, u"bloklar"_s}, {u"bloklar"_s, isaretli}}, notBloklariCiktisi(isaretli),
        u"gösterilemez: işaretler ve resim düz metinde"_s);
    for (const auto& [ad, a, b] : o::duzMetinSatirlari())
        o::kaydet(u"not_bloklari"_s, {{u"islem"_s, u"duzMetin"_s}, {u"a"_s, a}, {u"b"_s, b}},
            {{u"duzMetinden"_s, NotBloklari::duzMetinden(a)}, {u"duzdenMetin"_s, NotBloklari::duzdenMetin(a)},
                {u"duzOzet"_s, NotBloklari::duzOzet(a)}, {u"ayniMetin"_s, NotBloklari::ayniMetin(a, b)},
                {u"kapsar"_s, NotBloklari::kapsar(a, b)}},
            u"düz metin: "_s + QString::fromUtf8(ad));
    for (const auto& [ad, l, p] : QList<std::tuple<QString, QStringList, QStringList>>{
             {u"art arda"_s, {u"a"_s, u"b"_s, u"c"_s}, {u"b"_s, u"c"_s}},
             {u"aralıklı"_s, {u"a"_s, u"b"_s, u"c"_s}, {u"a"_s, u"c"_s}},
             {u"boş parça"_s, {u"a"_s}, {}},
             {u"uzun parça"_s, {u"a"_s}, {u"a"_s, u"b"_s}}})
        o::kaydet(u"not_bloklari"_s,
            {{u"islem"_s, u"icerir"_s}, {u"l"_s, QJsonArray::fromStringList(l)}, {u"parca"_s, QJsonArray::fromStringList(p)}},
            {{u"sonuc"_s, NotBloklari::icerir(l, p)}}, u"içerir: "_s + ad);
    const auto ek = [](const QString& islem, const QString& a1, const QString& a2, const QList<o::EkSatiri>& satirlar,
                        auto islev) {
        for (const o::EkSatiri& e : satirlar)
            o::kaydet(u"not_bloklari"_s, {{u"islem"_s, islem}, {u"taban"_s, e.taban}, {a1, e.a}, {a2, e.b}},
                {{u"sonuc"_s, ya(islev(e.taban, e.a, e.b))}}, islem + u": "_s + QString::fromUtf8(e.ad));
    };
    ek(u"ekleriBirlestir"_s, u"oteki"_s, u"yeni"_s, o::ekleriBirlestirSatirlari(), &NotBloklari::ekleriBirlestir);
    ek(u"uzakEkiniEkle"_s, u"yerel"_s, u"uzak"_s, o::uzakEkiniEkleSatirlari(), &NotBloklari::uzakEkiniEkle);
    ek(u"yerelEkiniEkle"_s, u"yerel"_s, u"uzak"_s, o::yerelEkiniEkleSatirlari(), &NotBloklari::yerelEkiniEkle);
}

// Görev 5 denetimi M2: tarih özelliğinin her biçimi (Qt::ISODateWithMs'in kabul ettiği ve etmediği), iki istemci aynı okusun.
void agacOrnekleri()
{
    const auto tarih = [](const QString& ad, const QJsonValue& v) {
        const QJsonObject nesne{{u"properties"_s, QJsonObject{{u"created_date"_s, v}}}};
        const auto t = tarihOzelligi(nesne, u"created_date"_s);
        o::kaydet(u"agac"_s, {{u"islem"_s, u"tarihOzelligi"_s}, {u"nesne"_s, nesne}, {u"ad"_s, u"created_date"_s}},
            {{u"sonuc"_s, t ? QJsonValue(double(*t)) : QJsonValue()}}, u"tarih: "_s + ad);
    };
    const QList<std::pair<QString, QString>> dizeler{
        {u"tam zaman Z"_s, u"2025-12-06T05:46:40Z"_s},
        {u"küçük z ve t"_s, u"2025-12-06t05:46:40z"_s},
        {u"ms Z"_s, u"2025-12-06T05:46:40.123Z"_s},
        {u"tek basamak kesir"_s, u"2025-12-06T05:46:40.5Z"_s},
        {u"dokuz basamak kesir"_s, u"2025-12-06T05:46:40.123456789Z"_s},
        {u"kesir yuvarlanır"_s, u"2025-12-06T05:46:40.9996Z"_s},
        {u"virgüllü kesir"_s, u"2025-12-06T05:46:40,25Z"_s},
        {u"iki nokta"_s, u"2025-12-06T05:46:40.1.2Z"_s},
        {u"boş kesir"_s, u"2025-12-06T05:46:40.Z"_s},
        {u"ofset +03:00"_s, u"2025-12-06T05:46:40+03:00"_s},
        {u"ofset -02:30"_s, u"2025-12-06T05:46:40-02:30"_s},
        {u"ofset +0300"_s, u"2025-12-06T05:46:40+0300"_s},
        {u"ofset +03"_s, u"2025-12-06T05:46:40+03"_s},
        {u"ofset +3"_s, u"2025-12-06T05:46:40+3"_s},
        {u"ofset +03:3"_s, u"2025-12-06T05:46:40+03:3"_s},
        {u"ofset +24:00"_s, u"2025-12-06T05:46:40+24:00"_s},
        // Görev 11 denetimi M2: Qt'nin kabul ettiği ofset sınırı (QTimeZone ±16 sa?) ile java.time'ınki (±18 sa) ayrışır mı.
        {u"ofset +16:00"_s, u"2025-12-06T05:46:40+16:00"_s},
        {u"ofset +16:01"_s, u"2025-12-06T05:46:40+16:01"_s},
        {u"ofset +17:00"_s, u"2025-12-06T05:46:40+17:00"_s},
        {u"ofset -16:30"_s, u"2025-12-06T05:46:40-16:30"_s},
        {u"ofset +18:00"_s, u"2025-12-06T05:46:40+18:00"_s},
        {u"ofset +03:60"_s, u"2025-12-06T05:46:40+03:60"_s},
        {u"ofset çok uzun"_s, u"2025-12-06T05:46:40+03:00:00"_s},
        {u"ms ve ofset"_s, u"2025-12-06T05:46:40.250+01:00"_s},
        {u"dilimsiz (yerel)"_s, u"2025-12-06T05:46:40"_s},
        {u"saniyesiz"_s, u"2025-12-06T05:46"_s},
        {u"saniyesiz Z"_s, u"2025-12-06T05:46Z"_s},
        {u"yalnız saat"_s, u"2025-12-06T05Z"_s},
        {u"saat kesri"_s, u"2025-12-06T05.5Z"_s},
        {u"dakika kesri"_s, u"2025-12-06T05:46.5Z"_s},
        {u"boşlukla ayrılmış"_s, u"2025-12-06 05:46:40Z"_s},
        {u"yalnız tarih (yerel gece yarısı)"_s, u"2025-12-06"_s},
        {u"başka ayraçlı tarih"_s, u"2025/12/06T05:46:40Z"_s},
        {u"24:00 ertesi gün"_s, u"2025-12-06T24:00:00Z"_s},
        {u"24:01 geçersiz"_s, u"2025-12-06T24:01:00Z"_s},
        {u"25 saat"_s, u"2025-12-06T25:00:00Z"_s},
        {u"60 saniye"_s, u"2025-12-06T05:46:60Z"_s},
        {u"geçersiz gün"_s, u"2025-02-30T00:00:00Z"_s},
        {u"13. ay"_s, u"2025-13-01"_s},
        {u"tarihten sonra rakam"_s, u"2025-12-061"_s},
        {u"ayraçsız saat"_s, u"2025-12-06T054640Z"_s},
        {u"T'den sonra boş"_s, u"2025-12-06T"_s},
        {u"yalnız Z"_s, u"2025-12-06TZ"_s},
        {u"başta boşluk"_s, u" 2025-12-06T05:46:40Z"_s},
        {u"sonda boşluk"_s, u"2025-12-06T05:46:40Z "_s},
        {u"kısa yıl"_s, u"25-12-06"_s},
        {u"sayı dizesi"_s, u"1765000000"_s},
        {u"boş dize"_s, QString()},
        {u"metin"_s, u"dün"_s},
    };
    for (const auto& [ad, d] : dizeler) tarih(ad, d);
    tarih(u"sayı saniye"_s, 1765000000.0);
    tarih(u"sayı saniye kesirli"_s, 1765000000.75);
    tarih(u"sayı ms"_s, 1765000000123.0);
    tarih(u"sayı sınırda"_s, 99999999999.0);
    tarih(u"sayı sıfır"_s, 0.0);
    tarih(u"mantık"_s, true);
    tarih(u"boş değer"_s, QJsonValue());
    const auto yapi = [](const QString& ad, const QJsonObject& nesne) {
        const auto t = tarihOzelligi(nesne, u"created_date"_s);
        o::kaydet(u"agac"_s, {{u"islem"_s, u"tarihOzelligi"_s}, {u"nesne"_s, nesne}, {u"ad"_s, u"created_date"_s}},
            {{u"sonuc"_s, t ? QJsonValue(double(*t)) : QJsonValue()}}, u"tarih: "_s + ad);
    };
    yapi(u"özellik yok"_s, {{u"properties"_s, QJsonObject{{u"name"_s, u"x"_s}}}});
    yapi(u"properties yok"_s, {});
    yapi(u"dizi date"_s, {{u"properties"_s, QJsonArray{QJsonObject{{u"key"_s, u"name"_s}, {u"text"_s, u"x"_s}},
                                               QJsonObject{{u"key"_s, u"created_date"_s}, {u"date"_s, u"2025-12-06T05:46:40Z"_s}}}}});
    yapi(u"dizi value"_s, {{u"properties"_s, QJsonArray{QJsonObject{{u"key"_s, u"created_date"_s}, {u"value"_s, 1765000000}}}}});
    yapi(u"dizi date öncelikli"_s, {{u"properties"_s, QJsonArray{QJsonObject{{u"key"_s, u"created_date"_s},
                                                       {u"date"_s, u"geçersiz"_s}, {u"value"_s, 1765000000}}}}});
    yapi(u"dizide ilk eşleşen"_s, {{u"properties"_s, QJsonArray{QJsonObject{{u"key"_s, u"created_date"_s}, {u"value"_s, 1}},
                                                      QJsonObject{{u"key"_s, u"created_date"_s}, {u"value"_s, 2}}}}});
    yapi(u"properties dize"_s, {{u"properties"_s, u"2025-12-06"_s}});
    // Görev 11 denetimi M3: "Önceki sürüm" başlığının Türkçe kısa ay adları (QLocale "MMM"), her ay; süreç UTC'de.
    const QStringList aylar{u"Ocak"_s, u"Şubat"_s, u"Mart"_s, u"Nisan"_s, u"Mayıs"_s, u"Haziran"_s, u"Temmuz"_s, u"Ağustos"_s,
                            u"Eylül"_s, u"Ekim"_s, u"Kasım"_s, u"Aralık"_s};
    for (int ay = 1; ay <= 12; ++ay) {
        const qint64 zaman = QDateTime(QDate(2025, ay, 9), QTime(7, 5), QTimeZone::UTC).toMSecsSinceEpoch();
        o::kaydet(u"agac"_s, {{u"islem"_s, u"surumBloklari"_s}, {u"baslik"_s, u"Önceki sürüm"_s}, {u"cihazAdi"_s, u"Masaüstü"_s},
                              {u"zaman"_s, double(zaman)}},
            {{u"bloklar"_s, NotEsitleyici::surumBloklari(u"Önceki sürüm"_s, u"Masaüstü"_s, zaman, {})}},
            u"sürüm başlığı: "_s + aylar[ay - 1]);
    }
}

void oturumOrnekleri()
{
    namespace K = OturumKilidi;
    for (const o::OturumKararSatiri& r : o::oturumKararTablosu()) {
        QJsonObject g{{u"islem"_s, u"karar"_s}, {u"kayit"_s, o::oturumKaydiJson(r.kayit)}, {u"cihaz"_s, r.cihaz},
            {u"acilis"_s, r.acilis}, {u"simdi"_s, r.simdi}, {u"agVar"_s, r.agVar}, {u"sahibiydik"_s, r.sahibiydik},
            {u"kaydediyordu"_s, r.kaydediyordu}};
        if (r.canliGozlemi) g[u"canliGozlemi"_s] = *r.canliGozlemi;
        o::kaydet(u"oturum"_s, g,
            {{u"karar"_s, o::kararAdi(K::karar(r.kayit, r.cihaz, r.acilis, r.simdi, r.agVar, r.sahibiydik, r.kaydediyordu,
                  r.canliGozlemi))},
                {u"yanitYok"_s, K::yanitYok(r.kayit, r.cihaz, r.simdi, r.canliGozlemi)}},
            u"karar: "_s + QString::fromUtf8(r.ad));
    }
    for (const o::YanitYokSatiri& r : o::yanitYokTablosu()) {
        QJsonObject g{{u"islem"_s, u"yanitYok"_s}, {u"kayit"_s, o::oturumKaydiJson(r.kayit)}, {u"cihaz"_s, u"A"_s},
            {u"simdi"_s, r.simdi}};
        if (r.canliGozlemi) g[u"canliGozlemi"_s] = *r.canliGozlemi;
        o::kaydet(u"oturum"_s, g, {{u"yanitYok"_s, K::yanitYok(r.kayit, u"A"_s, r.simdi, r.canliGozlemi)}},
            u"yanıt yok: "_s + QString::fromUtf8(r.ad));
    }
    QList<QByteArray> metinler = o::bozukOturumMetinleri();
    metinler << o::tamOturumKaydi().jsona() << OturumKaydi{}.jsona();
    for (const QByteArray& m : metinler) {
        const OturumKaydi k = OturumKaydi::jsondan(m);
        o::kaydet(u"oturum"_s, {{u"islem"_s, u"jsondan"_s}, {u"metin"_s, QString::fromUtf8(m)}},
            {{u"kayit"_s, o::oturumKaydiJson(k)}, {u"bos"_s, k.bos()}, {u"json"_s, QString::fromUtf8(k.jsona())},
                {u"karar"_s, o::kararAdi(K::karar(k, u"A"_s, 100, 5000, true))}},
            u"jsondan: "_s + QString::fromUtf8(m));
    }
    for (const auto& [ad, adimlar] : o::nabizSenaryolari()) {
        NabizIzleyici iz;
        QJsonArray g, c;
        for (const o::NabizAdimi& a : adimlar) {
            g << QJsonObject{{u"kayit"_s, o::oturumKaydiJson(a.kayit)}, {u"an"_s, a.an}};
            c << iz.gozle(a.kayit, a.an);
        }
        o::kaydet(u"oturum"_s, {{u"islem"_s, u"nabiz"_s}, {u"adimlar"_s, g}}, {{u"canli"_s, c}},
            u"nabız: "_s + QString::fromUtf8(ad));
    }
}

// ---------------------------------------------------------------------------------------------- defter (AA14)

// Defter'in sınama kitabı: geçici dizinde kurulan küçük bir Kitaplarım paketi. İki istemci de girdideki bölümleri okur; paket
// yalnız masaüstü modelinin kitabı (Kulliyat'tan) açabilmesi içindir. Bölüm 0: sayfa 1–2, bölüm 1: sayfa 3 (okunmamış),
// bölüm 2: sayfa 4.
const QString DEFTER_KITABI = u"u-0000000000000000000000000000aa14"_s;
const QString BU_CIHAZ = u"bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb"_s;
const QString TELEFON = u"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"_s;
const QString OFIS = u"cccccccccccccccccccccccccccccccc"_s;
// 2100-01-01 00:00 UTC: duvar saatinden ileride; HLC'nin son konumu bu olunca yeni kayıtların HLC'si (ve işaretin zamanı)
// tam bu ms'dir, fikstür her koşuda aynı çıkar.
const qint64 DEFTER_SIMDI = 4102444800000;

struct DefterPaketi {
    QTemporaryDir dizin;
    std::shared_ptr<const Kulliyat> kulliyat;
    KitapBilgisi kitap;
    QList<Bolum> bolumler;
};

const DefterPaketi& defterPaketi()
{
    static const std::unique_ptr<DefterPaketi> p = [] {
        auto p = std::make_unique<DefterPaketi>();
        // Kitaplarım sayfasının numarası yoktur: Defter'in sayfası (notSayfasi) ~1500 harflik parçadır. Bölüm 0'ın ilk dört
        // paragrafı (paket sayfası 1) bir not sayfası, son ikisi (paket sayfası 2) öteki.
        const QStringList cumleler{u"Kitap sakin bir sesle açılır ve okur satırların arasında yavaşça ilerler."_s,
            u"Her cümle bir öncekinin bıraktığı yerden başlar, düşünce adım adım büyür."_s,
            u"Not alınacak yerler burada durur; okur kalemini kâğıdın kenarına koyar."_s,
            u"Sayfa dolarken ses değişmez, yalnız konu biraz daha derinleşir."_s,
            u"Şimdi ğ, ş, ı, İ, ö, ü ve ç harfleri de metinde yer alır."_s,
            u"Sonunda paragraf kapanır ve yeni bir düşünceye yer açılır."_s};
        const auto paragraf = [&](const QString& bas) {
            QString m = bas;
            for (int i = 0; m.size() < 400; ++i)
                m += u' ' + cumleler[(bas.size() + i) % cumleler.size()];
            return m;
        };
        const QList<QStringList> sayfalar{
            {paragraf(u"Birinci paragraf: okumanın başı burada."_s), paragraf(u"İkinci paragraf biraz daha uzun sürer."_s),
                paragraf(u"Üçüncü paragraf aynı sayfada devam eder."_s), paragraf(u"Dördüncü paragraf ilk not sayfasını bitirir."_s)},
            {paragraf(u"Beşinci paragraf başka bir düşünceyle başlar."_s), paragraf(u"Altıncı paragraf bölümü kapatır."_s)},
            {u"İkinci bölüm henüz okunmadı; Defter onu okunmadı satırıyla gösterir."_s},
            {u"Üçüncü bölümün tek sayfası: kısa bir giriş ve ardından gelen açıklama."_s,
                u"Bu bölüm okunmuş sayılır ama notu yoktur."_s},
        };
        QJsonArray parca, sayfaDizini;
        for (int i = 0; i < sayfalar.size(); ++i) {
            QJsonArray bloklar;
            for (int k = 0; k < sayfalar[i].size(); ++k)
                bloklar << QJsonObject{{u"id"_s, u"b_%1_%2"_s.arg(i + 1).arg(k)}, {u"type"_s, u"paragraph"_s},
                    {u"alignment"_s, u"justify"_s},
                    {u"content"_s, QJsonArray{QJsonObject{{u"type"_s, u"text"_s}, {u"text"_s, sayfalar[i][k]}}}}};
            parca << QJsonObject{{u"pageNumber"_s, i + 1}, {u"blocks"_s, bloklar}, {u"footnotes"_s, QJsonArray()}};
            sayfaDizini << QJsonObject{{u"pageNumber"_s, i + 1}, {u"path"_s, u"chunks/1-4.json"_s}};
        }
        const auto toc = [](int n, const QString& ad, int sayfa) {
            return QJsonObject{{u"id"_s, u"t%1"_s.arg(n)}, {u"title"_s, ad}, {u"pageNumber"_s, sayfa}, {u"depth"_s, 1},
                {u"children"_s, QJsonArray()}};
        };
        const QJsonObject kitap{
            {u"meta"_s, QJsonObject{{u"title"_s, u"Defter örneği"_s}, {u"author"_s, QString()}, {u"bookId"_s, DEFTER_KITABI},
                            {u"slug"_s, DEFTER_KITABI}, {u"kaynakBicimi"_s, u"txt"_s}, {u"donusturucuSurumu"_s, u"2"_s},
                            {u"bicimSurumu"_s, 2}, {u"dil"_s, u"tr"_s}, {u"pageCount"_s, 4}, {u"startPage"_s, 1},
                            {u"endPage"_s, 4}, {u"durum"_s, u"hazir"_s}, {u"denetim"_s, QJsonObject()},
                            {u"metinOzetleri"_s, QJsonArray()}, {u"kapak"_s, QJsonValue()}}},
            {u"toc"_s, QJsonArray{toc(1, u"Birinci Bölüm"_s, 1), toc(2, u"İkinci Bölüm"_s, 3), toc(3, u"Üçüncü Bölüm"_s, 4)}},
            {u"pagesIndex"_s, sayfaDizini},
            {u"chunksIndex"_s, QJsonArray{QJsonObject{{u"firstPage"_s, 1}, {u"lastPage"_s, 4}, {u"pageCount"_s, 4},
                                   {u"path"_s, u"chunks/1-4.json"_s}}}},
        };
        const QString kok = p->dizin.filePath(DEFTER_KITABI);
        QDir().mkpath(kok + u"/chunks"_s);
        const auto yaz = [](const QString& yol, const QByteArray& b) {
            QFile f(yol);
            return f.open(QIODevice::WriteOnly) && f.write(b) == b.size();
        };
        if (!yaz(kok + u"/book.json"_s, QJsonDocument(kitap).toJson())
            || !yaz(kok + u"/chunks/1-4.json"_s, QJsonDocument(parca).toJson()))
            qFatal("Defter örneğinin paketi yazılamadı");
        p->kulliyat = std::make_shared<const Kulliyat>(Kaynaklar::herkulKoku(), p->dizin.path());
        p->kitap = *p->kulliyat->kitap(DEFTER_KITABI);
        for (int i = 0; i < p->kulliyat->bolumler(p->kitap).size(); ++i)
            p->bolumler << p->kulliyat->bolum(p->kitap, i);
        return p;
    }();
    return *p;
}

// Bölümün `sayfa`. sayfasının (0'dan) ilk bloğunun başından `ileri` harf sonra.
int defterOfseti(int bolum, int sayfa, int ileri)
{
    return defterPaketi().bolumler.at(bolum).sayfalar.at(sayfa).bloklar.first().bas() + ileri;
}

// Bölüm notu ("Not al"ın sayfadaki notu gibi vurgusuz): yeri tek nokta.
QJsonObject defterNotu(const QString& anahtar, int bolum, int ofset, const QString& not_, qint64 olusturma)
{
    return {{u"anahtar"_s, anahtar}, {u"kitap"_s, DEFTER_KITABI}, {u"bolum"_s, bolum}, {u"bas"_s, ofset}, {u"son"_s, ofset},
        {u"secili"_s, QString()}, {u"not"_s, not_}, {u"renk"_s, BOLUM_NOTU_RENGI}, {u"tur"_s, TUR_BOLUM},
        {u"olusturma"_s, double(olusturma)}};
}

QJsonObject vurguNotu(const QString& anahtar, int bolum, int bas, int son, const QString& not_, const QString& renk,
    qint64 olusturma)
{
    return {{u"anahtar"_s, anahtar}, {u"kitap"_s, DEFTER_KITABI}, {u"bolum"_s, bolum}, {u"bas"_s, bas}, {u"son"_s, son},
        {u"secili"_s, defterPaketi().bolumler.at(bolum).metin.mid(bas, son - bas)}, {u"not"_s, not_}, {u"renk"_s, renk},
        {u"tur"_s, TUR_VURGU}, {u"olusturma"_s, double(olusturma)}};
}

// "satirlar" girdisi: bölüm 0 ve 2 okunmuş (1 okunmadı); `ek` alanları üstüne yazar.
QJsonObject defterGirdisi(const QJsonArray& isaretler, const QJsonObject& ek = {})
{
    const DefterPaketi& p = defterPaketi();
    QJsonObject g{{u"islem"_s, u"satirlar"_s}, {u"kitap"_s, o::kitapJson(p.kitap)}, {u"bolumler"_s, o::bolumlerJson(p.bolumler)},
        {u"okunan"_s, QJsonArray{0, 2}}, {u"isaretler"_s, isaretler}, {u"yerImleri"_s, QJsonArray()}, {u"buCihaz"_s, BU_CIHAZ},
        {u"cihazlar"_s, QJsonObject{{BU_CIHAZ, u"Masaüstü"_s}, {TELEFON, u"Telefon"_s}, {OFIS, u"Ofis Mac"_s}}},
        {u"yazanCihaz"_s, QJsonObject()}, {u"bicimli"_s, QJsonObject()}, {u"guncelleme"_s, QJsonObject()},
        {u"anytypeYazdi"_s, QJsonObject()}, {u"oncekiler"_s, QJsonObject()}, {u"surumler"_s, QJsonObject()},
        {u"simdi"_s, double(DEFTER_SIMDI)}};
    for (auto it = ek.begin(); it != ek.end(); ++it)
        g[it.key()] = it.value();
    return g;
}

// Masaüstü modelini girdiyle kurar, yazımları yapar, son hâli çıktıya yazar. Okur verisi gerçek veri iş parçacığında
// (VeriVekili, geçici depo) durur: girdi depoya yazılır (kayıtlar girdideki HLC'lerle), model kitabı paketten açar.
bool defterKos(const QJsonObject& g, QJsonObject& cikti, QString& hata)
{
    namespace dk = anytype::defter_kaydi;
    const DefterPaketi& p = defterPaketi();
    const QString kitap = g.value(u"kitap"_s).toObject().value(u"kimlik"_s).toString();
    const QString bu = g.value(u"buCihaz"_s).toString();
    const qint64 simdi = qint64(g.value(u"simdi"_s).toDouble());
    if (kitap != DEFTER_KITABI || !g.value(u"yerImleri"_s).toArray().isEmpty() || g.contains(u"yazilabilir"_s)) {
        hata = u"masaüstü üreticisi bu girdiyi kuramaz (yalnız paket kitabı; yer imi ve kaydetmeyen kip yok)"_s;
        return false;
    }
    QTemporaryDir dizin;
    QSet<QString> ilk;
    {
        Depo depo(dizin.filePath(u"kelam.sqlite"_s));
        if (!depo.ac()) {
            hata = u"geçici depo açılamadı"_s;
            return false;
        }
        depo.durumYaz(u"cihaz.kurulum"_s, bu);
        depo.durumYaz(u"hlc.son"_s, Hlc::bicim(simdi, 0, bu));
        const QJsonObject yazan = g.value(u"yazanCihaz"_s).toObject(), guncelleme = g.value(u"guncelleme"_s).toObject();
        QHash<QString, QString> hlcler;
        for (const QJsonValue& v : g.value(u"isaretler"_s).toArray()) {
            const QJsonObject j = v.toObject();
            Isaret i;
            i.anahtar = j.value(u"anahtar"_s).toString();
            i.kitap = j.value(u"kitap"_s).toString();
            i.bolum = j.value(u"bolum"_s).toInt();
            i.bas = j.value(u"bas"_s).toInt();
            i.son = j.value(u"son"_s).toInt();
            i.secili = j.value(u"secili"_s).toString();
            i.notMetni = j.value(u"not"_s).toString();
            i.renk = j.value(u"renk"_s).toString();
            i.tur = j.value(u"tur"_s).toString();
            i.olusturma = qint64(j.value(u"olusturma"_s).toDouble());
            i.guncelleme = guncelleme.contains(i.anahtar) ? qint64(guncelleme.value(i.anahtar).toDouble()) : i.olusturma;
            const QString hlc = Hlc::bicim(i.guncelleme, 0, yazan.value(i.anahtar).toString(bu));
            depo.yerelYaz(isaret_ns::NOT, i.anahtar, i.belge(), hlc);
            hlcler.insert(i.anahtar, hlc);
            ilk.insert(i.anahtar);
        }
        QMap<QString, QString> adlar;
        const QJsonObject cihazlar = g.value(u"cihazlar"_s).toObject();
        for (auto it = cihazlar.begin(); it != cihazlar.end(); ++it)
            adlar.insert(it.key(), it.value().toString());
        dk::cihazlariYaz(depo, adlar);
        QSet<int> okunan;
        for (const QJsonValue& v : g.value(u"okunan"_s).toArray())
            okunan.insert(v.toInt());
        dk::sayfadakileriYaz(depo, kitap, okunan);
        const QJsonObject bicimli = g.value(u"bicimli"_s).toObject();
        for (auto it = bicimli.begin(); it != bicimli.end(); ++it)
            dk::notYaz(depo, it.key(), {it->toObject().value(u"m"_s).toString(), it->toObject().value(u"s"_s).toBool(), false});
        const QJsonObject anytypeYazdi = g.value(u"anytypeYazdi"_s).toObject();
        for (auto it = anytypeYazdi.begin(); it != anytypeYazdi.end(); ++it)
            dk::yazanYaz(depo, it.key(), hlcler.value(it.key()), qint64(it->toDouble()));
        const QJsonObject oncekiler = g.value(u"oncekiler"_s).toObject();
        for (auto it = oncekiler.begin(); it != oncekiler.end(); ++it)
            for (const QJsonValue& v : it->toArray()) {
                const QJsonObject j = v.toObject();
                dk::oncekiYaz(depo, it.key(), {QString(), j.value(u"a"_s).toString(), qint64(j.value(u"z"_s).toDouble()),
                                                  j.value(u"m"_s).toString()});
            }
        const QJsonObject surumler = g.value(u"surumler"_s).toObject();
        for (auto it = surumler.begin(); it != surumler.end(); ++it) {
            QList<anytype::SurumNotu> l;
            for (const QJsonValue& v : it->toArray())
                l << anytype::SurumNotu{v.toObject().value(u"b"_s).toString(), v.toObject().value(u"m"_s).toString()};
            dk::surumlerYaz(depo, it.key(), l);
        }
    }

    VeriVekili* veri = VeriVekili::ornek();
    IsaretVekili* isaretler = IsaretVekili::ornek();
    QList<anytype::DefterYazimi> istenen;
    const QMetaObject::Connection bag = QObject::connect(isaretler, &IsaretVekili::defterNotuIstendi, isaretler,
        [&istenen](const anytype::DefterYazimi& d) { istenen << d; });
    std::unique_ptr<DefterModeli> m;
    const auto kapat = qScopeGuard([&] {
        m.reset();
        QObject::disconnect(bag);
        veri->durdur();
    });
    veri->baslat(dizin.path());
    const qsizetype isaretSayisi = g.value(u"isaretler"_s).toArray().size();
    if (!QTest::qWaitFor([&] { return veri->hazir() && isaretler->kitapIsaretleri(kitap).size() == isaretSayisi; }, 10000)) {
        hata = u"veri iş parçacığı ya da işaret özeti hazır olmadı"_s;
        return false;
    }
    m = std::make_unique<DefterModeli>(veri, isaretler, nullptr, p.kulliyat);
    m->saatAyarla([simdi] { return simdi; });
    m->kitapAyarla(kitap);
    if (!QTest::qWaitFor([&] { return m->hazir(); }, 20000)) {
        hata = u"Defter hazır olmadı: "_s + m->hata();
        return false;
    }
    const auto rol = [&](int satir, int r) { return m->data(m->index(satir), r); };
    const auto ham = [&] {
        QByteArray b;
        for (int i = 0; i < m->rowCount(); ++i)
            for (int r = DefterModeli::TurRolu; r <= DefterModeli::AralikRolu; ++r)
                b += QJsonDocument::fromVariant(QVariantList{rol(i, r)}).toJson(QJsonDocument::Compact);
        return b;
    };
    // Modelin ürettiği anahtarlar (devam satırları, yeni kayıtlar) ilk görünüş sırasıyla "fikstur-<n>".
    QHash<QString, QString> yeniAdlar;
    const auto adlariTopla = [&] {
        for (int i = 0; i < m->rowCount(); ++i)
            if (const QString n = rol(i, DefterModeli::NotAnahtariRolu).toString(); !n.isEmpty() && !ilk.contains(n)
                && !yeniAdlar.contains(n))
                yeniAdlar.insert(n, u"fikstur-%1"_s.arg(yeniAdlar.size() + 1));
    };
    const auto ad = [&](const QString& n) {
        if (ilk.contains(n))
            return n;
        if (!yeniAdlar.contains(n))
            yeniAdlar.insert(n, u"fikstur-%1"_s.arg(yeniAdlar.size() + 1));
        return yeniAdlar.value(n);
    };
    // Yazımlar veri iş parçacığında işlenir, Defter verisi yeniden okunur, satırlar durulur.
    const auto yerles = [&]() -> bool {
        // Bekleyen kalmadı: her yazımın anlık görüntüsü geldi (yazım sayacı oturumlar boyu sürer, sonYazim oturumundur).
        if (!QTest::qWaitFor([&] { return isaretler->bekleyenYazimSayisi() == 0; }, 10000))
            return false;
        QSignalSpy veriGeldi(veri, &VeriVekili::defterVerisi);
        m->kitapAyarla(kitap);   // aynı kitap: Defter verisi yeniden istenir
        if (!veriGeldi.wait(10000))
            return false;
        QByteArray once = ham();
        for (int i = 0, ayni = 0; i < 400; ++i) {
            QTest::qWait(25);
            const QByteArray b = ham();
            ayni = b == once ? ayni + 1 : 0;
            once = b;
            if (ayni >= 6) {
                adlariTopla();
                return true;
            }
        }
        return false;
    };
    if (!yerles()) {
        hata = u"Defter durulmadı"_s;
        return false;
    }
    for (const QJsonValue& v : g.value(u"acik"_s).toArray()) {
        const QJsonArray a = v.toArray();
        for (int i = 0; i < m->rowCount(); ++i) {
            const QVariantList r = rol(i, DefterModeli::AralikRolu).toList();
            if (rol(i, DefterModeli::TurRolu).toString() == u"bolum"_s && r.size() == 4 && r[0].toInt() == a[0].toInt()
                && r[1].toInt() == a[1].toInt()) {
                m->acKapa(i);
                break;
            }
        }
        if (!yerles()) {
            hata = u"bölüm açılınca Defter durulmadı"_s;
            return false;
        }
    }
    for (const QJsonValue& v : g.value(u"yazimlar"_s).toArray()) {
        QString n = v.toObject().value(u"anahtar"_s).toString();
        if (n.startsWith(u"fikstur-"_s))
            n = yeniAdlar.key(n);   // girdide modelin ürettiği anahtar çıktıdaki adıyla anılır
        if (n.startsWith(u"devam:"_s)) {
            const int sira = n.mid(6).toInt();
            QStringList gruplar;
            for (int i = 0; i < m->rowCount(); ++i)
                if (const QString gr = rol(i, DefterModeli::GrupRolu).toString();
                    rol(i, DefterModeli::TurRolu).toString() == u"not"_s && !gr.isEmpty() && !gruplar.contains(gr))
                    gruplar << gr;
            n.clear();
            for (int i = 0; i < m->rowCount() && sira >= 1 && sira <= gruplar.size(); ++i)
                if (rol(i, DefterModeli::GrupRolu).toString() == gruplar[sira - 1] && rol(i, DefterModeli::DevamRolu).toBool())
                    n = rol(i, DefterModeli::NotAnahtariRolu).toString();
            if (n.isEmpty()) {
                hata = u"devam satırı yok: "_s + v.toObject().value(u"anahtar"_s).toString();
                return false;
            }
        }
        m->notYaz(n, v.toObject().value(u"metin"_s).toString());
        m->yazimlariBosalt();
        if (!yerles()) {
            hata = u"yazımdan sonra Defter durulmadı"_s;
            return false;
        }
    }

    QJsonArray satirlar;
    QHash<QString, QString> gruplar;
    for (int i = 0; i < m->rowCount(); ++i) {
        const QString tur = rol(i, DefterModeli::TurRolu).toString();
        const QVariantList a = rol(i, DefterModeli::AralikRolu).toList();
        if (tur == u"metin"_s)
            continue;
        if (tur == u"yerimi_baslik"_s) {
            satirlar << QJsonObject{{u"tur"_s, tur}, {u"acik"_s, rol(i, DefterModeli::AcikRolu).toBool()}};
        } else if (tur == u"bolum"_s) {
            satirlar << QJsonObject{{u"tur"_s, tur}, {u"baslik"_s, rol(i, DefterModeli::BaslikRolu).toString()},
                {u"bas"_s, QJsonArray{a.value(0).toInt(), a.value(1).toInt()}},
                {u"son"_s, QJsonArray{a.value(2).toInt(), a.value(3).toInt()}},
                {u"acik"_s, rol(i, DefterModeli::AcikRolu).toBool()}};
        } else if (tur == u"okunmadi"_s) {
            satirlar << QJsonObject{{u"tur"_s, tur}, {u"baslik"_s, rol(i, DefterModeli::BaslikRolu).toString()}};
        } else if (tur == u"not"_s) {
            const QString n = rol(i, DefterModeli::NotAnahtariRolu).toString();
            const bool devam = rol(i, DefterModeli::DevamRolu).toBool();
            const QString grup = rol(i, DefterModeli::GrupRolu).toString();
            QJsonArray oncekiler;
            for (const QVariant& o : rol(i, DefterModeli::OncekilerRolu).toList())
                oncekiler << QJsonArray{o.toMap().value(u"baslik"_s).toString(), o.toMap().value(u"metin"_s).toString()};
            const auto isaret = isaretler->ozet().isaret(n);
            satirlar << QJsonObject{{u"tur"_s, tur}, {u"anahtar"_s, devam ? QString() : ad(n)},
                {u"metin"_s, rol(i, DefterModeli::DuzenlemeMetniRolu).toString()},
                {u"saltOkunur"_s, rol(i, DefterModeli::SaltOkunurRolu).toBool()},
                {u"grup"_s, grup.isEmpty() ? QString() : gruplar.contains(grup) ? gruplar.value(grup)
                                                        : *gruplar.insert(grup, u"g%1"_s.arg(gruplar.size() + 1))},
                {u"grupBasi"_s, rol(i, DefterModeli::GrupBasiRolu).toBool()},
                {u"grupSonu"_s, rol(i, DefterModeli::GrupSonuRolu).toBool()}, {u"devam"_s, devam},
                {u"isaret"_s, rol(i, DefterModeli::IsaretMetniRolu).toString()}, {u"oncekiler"_s, oncekiler},
                {u"renk"_s, isaret && !vurgusuz(*isaret) ? QJsonValue(isaret->renk) : QJsonValue()}};
        } else {
            hata = u"üreticinin bilmediği satır türü: "_s + tur;
            return false;
        }
    }
    QJsonArray kayitlar;
    for (const anytype::DefterYazimi& d : std::as_const(istenen)) {
        const bool yeni = std::any_of(d.plan.eklenen.cbegin(), d.plan.eklenen.cend(),
            [&](const Isaret& i) { return i.anahtar == d.anahtar; });
        kayitlar << QJsonObject{{u"anahtar"_s, yeni && !ilk.contains(d.anahtar) ? QString() : ad(d.anahtar)},
            {u"yeni"_s, yeni}, {u"metin"_s, d.metin}, {u"taban"_s, d.taban}};
    }
    cikti = {{u"satirlar"_s, satirlar}, {u"kayitlar"_s, kayitlar}};
    return true;
}

QJsonValue bicimliJson(const std::optional<anytype::DefterNotu>& b)
{
    return b ? QJsonValue(QJsonObject{{u"m"_s, b->metin}, {u"s"_s, b->saltOkunur}}) : QJsonValue();
}

void yazimKarariOrnekleri()
{
    struct Satir {
        const char* ad;
        std::optional<QString> simdikiDuz;
        std::optional<anytype::DefterNotu> bicimli;
        QString taban, metin;
    };
    const QList<Satir> satirlar{
        {"kayıt değişmemiş", u"eski"_s, std::nullopt, u"eski"_s, u"eski **yeni**"_s},
        {"kayıt yok (silinmiş)", std::nullopt, std::nullopt, u"eski"_s, u"yeni"_s},
        {"kayıt boş", u"  "_s, std::nullopt, u"eski"_s, u"yeni"_s},
        {"kayıt yazılanla aynı", u"yeni"_s, std::nullopt, u"eski"_s, u"- **yeni**"_s},
        {"öteki yalnız satır eklemiş: birleşir", u"bir\niki"_s, std::nullopt, u"bir"_s, u"bir\nüç"_s},
        {"öteki biçimli satır eklemiş: birleşir", u"bir\niki"_s, anytype::DefterNotu{u"bir\n- **iki**"_s, false, false},
            u"bir"_s, u"bir\nüç"_s},
        {"çakışma: öteki düz", u"başka"_s, std::nullopt, u"eski"_s, u"yeni"_s},
        {"çakışma: öteki biçimli", u"başka"_s, anytype::DefterNotu{u"**başka**"_s, false, false}, u"eski"_s, u"yeni"_s},
        {"çakışma: biçimli hâl bayat", u"başka"_s, anytype::DefterNotu{u"**eski**"_s, false, true}, u"eski"_s, u"yeni"_s},
        {"çakışma: biçimli hâl salt okunur", u"başka"_s, anytype::DefterNotu{u"başka"_s, true, false}, u"eski"_s,
            u"yeni"_s},
        {"çakışma: satır silinmiş", u"bir"_s, std::nullopt, u"bir\niki"_s, u"bir\niki\nüç"_s},
    };
    for (const Satir& s : satirlar) {
        const anytype::YazimKarari k =
            yazimKarari(s.simdikiDuz, s.bicimli, s.taban, s.metin, u"Ofis Mac"_s, 1765000000000);
        o::kaydet(u"defter-gruplama"_s,
            {{u"islem"_s, u"yazimKarari"_s}, {u"simdikiDuz"_s, ya(s.simdikiDuz)}, {u"bicimli"_s, bicimliJson(s.bicimli)},
                {u"taban"_s, s.taban}, {u"metin"_s, s.metin}, {u"otekiAd"_s, u"Ofis Mac"_s},
                {u"otekiZaman"_s, 1765000000000.0}},
            {{u"metin"_s, k.metin},
                {u"onceki"_s, k.onceki ? QJsonValue(QJsonObject{{u"a"_s, k.onceki->ad}, {u"z"_s, double(k.onceki->zaman)},
                                                       {u"m"_s, k.onceki->metin}})
                                       : QJsonValue()}},
            u"yazım kararı: "_s + QString::fromUtf8(s.ad));
    }
}

void defterOrnekleri()
{
    const qint64 t0 = 1765000000000;   // 2025-12-06 05:46:40 UTC
    const int s1 = defterOfseti(0, 0, 40), s1b = defterOfseti(0, 0, 70), s2 = defterOfseti(0, 1, 30);
    const QString telefon = u"telefondan bir not"_s;
    const auto kos = [](const QString& ad, const QJsonObject& g) {
        QJsonObject c;
        QString hata;
        QVERIFY2(defterKos(g, c, hata), qPrintable(ad + u": "_s + hata));
        o::kaydet(u"defter-gruplama"_s, g, c, u"satırlar: "_s + ad);
    };
    // Tek cihaz: iki sayfanın notları iki grup; okunmamış bölüm "okunmadı"; hiç devam satırı yok.
    kos(u"tek cihaz"_s,
        defterGirdisi({defterNotu(u"a"_s, 0, s1, u"ilk sayfaya not"_s, t0), defterNotu(u"b"_s, 0, s1b, u"aynı sayfaya ikinci"_s, t0 + 60000),
                          defterNotu(u"c"_s, 0, s2, u"telefondan gelen *yeni* hâl"_s, t0 + 120000)},
            {{u"guncelleme"_s, QJsonObject{{u"a"_s, double(t0)}, {u"b"_s, double(t0 + 60000)}, {u"c"_s, double(t0 + 180000)}}},
                // b'nin biçimli hâli geçerli (düz hâli kayıtla aynı); c'ninki bayat: kaydın düz metni (kaçışlı) görünür.
                {u"bicimli"_s, QJsonObject{{u"b"_s, QJsonObject{{u"m"_s, u"- aynı sayfaya **ikinci**"_s}, {u"s"_s, false}}},
                                   {u"c"_s, QJsonObject{{u"m"_s, u"eski **hâl**"_s}, {u"s"_s, false}}}}}}));
    // Aynı sayfada iki cihaz: son parça telefonun, ardından boş devam satırı (bölüm açık).
    const QJsonArray ikiCihaz{defterNotu(u"a"_s, 0, s1, u"masada yazılan"_s, t0), defterNotu(u"b"_s, 0, s1b, telefon, t0 + 60000)};
    const QJsonObject ikiCihazEk{{u"yazanCihaz"_s, QJsonObject{{u"a"_s, BU_CIHAZ}, {u"b"_s, TELEFON}}},
        {u"guncelleme"_s, QJsonObject{{u"a"_s, double(t0)}, {u"b"_s, double(t0 + 60000)}}}};
    QJsonObject ek = ikiCihazEk;
    ek[u"acik"_s] = QJsonArray{QJsonArray{0, 0}};
    kos(u"aynı sayfada iki cihaz (devam satırı)"_s, defterGirdisi(ikiCihaz, ek));
    // Devama yazma: yeni kayıt olur (taban boş), telefonun kaydı değişmez; yazmayı sürdürmek aynı yeni kaydı uzatır.
    ek = ikiCihazEk;
    ek[u"yazimlar"_s] = QJsonArray{QJsonObject{{u"anahtar"_s, u"devam:1"_s}, {u"metin"_s, u"masadan devam"_s}},
        QJsonObject{{u"anahtar"_s, u"fikstur-1"_s}, {u"metin"_s, u"masadan devam\n- ve **ek**"_s}}};
    kos(u"devama yazma (yeni kayıt, eski kayıt değişmez)"_s, defterGirdisi(ikiCihaz, ek));
    // Salt okunur son parça: bu cihazın olsa da ardından devam satırı gelir.
    kos(u"salt okunur son parça (devam)"_s,
        defterGirdisi({defterNotu(u"a"_s, 0, s1, u"Anytype'ta tablolu not"_s, t0)},
            {{u"bicimli"_s, QJsonObject{{u"a"_s, QJsonObject{{u"m"_s, u"Anytype'ta tablolu not"_s}, {u"s"_s, true}}}}}}));
    // Renkli vurgunun notu: grubu yok, vurgusuzların altında; rengini taşır. Vurgusuz "Not al" (NOT_RENGI) gruptadır.
    const int v = defterOfseti(0, 0, 0);
    kos(u"renkli vurgu notu (grup yok, vurgusuzların altında)"_s,
        defterGirdisi({vurguNotu(u"v"_s, 0, v + 9, v + 25, u"vurgunun notu"_s, renkBasvurusu(2, TUR_VURGU), t0),
                          vurguNotu(u"n"_s, 0, v + 30, v + 45, u"Not al ile"_s, NOT_RENGI, t0 + 60000),
                          defterNotu(u"a"_s, 0, s1b, u"bölüm notu"_s, t0 + 120000)}));
    // Kendi notunu iki kez yazmak: ikinci yazımın tabanı ilk yazılan (I1); işaret Anytype yazdıysa "Anytype ·"; saklanan ve
    // sayfadaki sürümler.
    kos(u"kendi notunu art arda yazmak (taban ilk yazılan)"_s,
        defterGirdisi({defterNotu(u"a"_s, 0, s1, u"tek satır"_s, t0), defterNotu(u"c"_s, 0, s2, u"Anytype'ta düzenlendi"_s, t0)},
            {{u"anytypeYazdi"_s, QJsonObject{{u"c"_s, double(t0 + 300000)}}},
                {u"oncekiler"_s, QJsonObject{{u"c"_s, QJsonArray{QJsonObject{{u"a"_s, u"Telefon"_s}, {u"z"_s, double(t0 + 1000)},
                                                         {u"m"_s, u"telefondaki hâl"_s}}}}}},
                {u"surumler"_s, QJsonObject{{u"c"_s, QJsonArray{QJsonObject{{u"b"_s, u"Okur'daki sürüm"_s},
                                                         {u"m"_s, u"- eski **hâl**"_s}}}}}},
                {u"yazimlar"_s, QJsonArray{QJsonObject{{u"anahtar"_s, u"a"_s}, {u"metin"_s, u"tek satır uzadı"_s}},
                                   QJsonObject{{u"anahtar"_s, u"a"_s}, {u"metin"_s, u"tek satır uzadı\ndaha"_s}}}}}));
}

// ---------------------------------------------------------------------------------------------- dosya

// Okunur fark için her örnek bir satırda; `ozet` örnek dizisinin sıkı yazımının SHA-256'sı (Android de aynısını hesaplar).
QByteArray dosyaMetni(const QString& ad, const QJsonArray& ornekler)
{
    QByteArray aciklama = o::sikiJson(QJsonArray{ACIKLAMA.value(ad)});
    aciklama = aciklama.mid(1, aciklama.size() - 2);
    QByteArray m = "{\"aciklama\":" + aciklama + ",\"bicim\":1,\"ozet\":\""
        + QCryptographicHash::hash(o::sikiJson(ornekler), QCryptographicHash::Sha256).toHex() + "\",\"ornekler\":[\n";
    for (qsizetype i = 0; i < ornekler.size(); ++i)
        m += o::sikiJson(ornekler[i].toObject()) + (i + 1 < ornekler.size() ? ",\n" : "\n");
    return m + "]}\n";
}

QString kisa(const QJsonValue& v)
{
    QString s = v.isUndefined() ? u"(yok)"_s : QString::fromUtf8(o::sikiJson(QJsonArray{v})).mid(1).chopped(1);
    return s.size() <= 160 ? s : s.left(157) + u"…"_s;
}
QString farkYeri(const QJsonValue& a, const QJsonValue& b, const QString& yol)
{
    if (a == b) return {};
    if (a.isObject() && b.isObject()) {
        QStringList anahtarlar = a.toObject().keys() + b.toObject().keys();
        anahtarlar.sort();
        anahtarlar.removeDuplicates();
        for (const QString& k : anahtarlar)
            if (QString f = farkYeri(a.toObject().value(k), b.toObject().value(k), yol + u'.' + k); !f.isEmpty()) return f;
        return {};
    }
    if (a.isArray() && b.isArray()) {
        const QJsonArray x = a.toArray(), y = b.toArray();
        for (qsizetype i = 0; i < std::min(x.size(), y.size()); ++i)
            if (QString f = farkYeri(x[i], y[i], u"%1[%2]"_s.arg(yol).arg(i)); !f.isEmpty()) return f;
        return u"%1: beklenen %2 öge ≠ üretilen %3 öge"_s.arg(yol).arg(x.size()).arg(y.size());
    }
    return u"%1: dosyada %2 ≠ üretilen %3"_s.arg(yol, kisa(a), kisa(b));
}

// Dosyadaki ile üretilen arasındaki ilk fark: örnek adı ve yeri.
QString ilkFark(const QByteArray& dosyada, const QByteArray& uretilen)
{
    const QJsonArray a = QJsonDocument::fromJson(dosyada).object().value(u"ornekler"_s).toArray();
    const QJsonArray b = QJsonDocument::fromJson(uretilen).object().value(u"ornekler"_s).toArray();
    for (qsizetype i = 0; i < std::min(a.size(), b.size()); ++i)
        if (a[i] != b[i]) {
            const QString ad = b[i].toObject().value(u"ad"_s).toString();
            return ad + u": "_s + farkYeri(a[i].toObject(), b[i].toObject(), u"ornek"_s);
        }
    if (a.size() != b.size()) return u"örnek sayısı: dosyada %1 ≠ üretilen %2"_s.arg(a.size()).arg(b.size());
    return u"örnekler aynı, dosyanın başı (açıklama/özet/biçim) farklı"_s;
}

// Senaryo sınıfları. Aşama 2 sınıflarından motor, sahte HTTP ya da servis iş parçacığı gerektiren işlevler koşulmaz (örnekleri
// yok; kendi ikililerinde koşarlar); yalniz verilirse yalnız onlar.
struct Sinif {
    const char* ad;
    QObject* (*uret)();
    QStringList disari, yalniz;
};
const QList<Sinif> SINIFLAR{
    {"cevirici", &ortakSinamasiCevirici, {}, {}},
    {"plan", &ortakSinamasiPlan, {}, {}},
    {"sayfa", &ortakSinamasiSayfa, {}, {}},
    {"not", &ortakSinamasiNot, {}, {}},
    {"kelime_plan", &ortakSinamasiKelimePlan, {}, {}},
    {"cift", &ortakSinamasiCift, {u"test_sec_tarihsiz_aramada_okur"_s}, {}},
    {"lugat", &ortakSinamasiLugat, {},
        {u"test_gorunum_islemleri"_s, u"test_koleksiyon_okunusu"_s, u"test_kullanici_gorunumleri"_s,
            u"test_birlesim_gerekli"_s}},
    {"kelime", &ortakSinamasiKelime,
        {u"test_arama_gecikmesi_arsiv_sayilmaz"_s, u"test_arsivliyse_yeni_anahtarla_olusur"_s,
            u"test_yazim_izni_yokken_olusturma_yok"_s, u"test_lugat_bayragi"_s, u"test_cift_sayfa_kaydedilir"_s,
            u"test_bayat_arsiv_yeniden_acmaz"_s, u"test_servis_kelime_isi"_s, u"test_servis_lugatsiz_sayfa_sonra_eklenir"_s,
            u"test_servis_lugatsiz_isaretleri_dongu_kurmaz"_s},
        {}},
    {"kelime_not", &ortakSinamasiKelimeNot,
        {u"test_disaridan_yazim_hlc_gozlenir"_s, u"test_veri_servisi_hlc_son_kucultmez"_s, u"test_servis_kelime_cek"_s}, {}},
};

// Koşulacak işlevler: Aşama 1 sınıflarında hepsi (boş liste); öbürlerinde test_ işlevleri (veri işlevleri kendiliğinden).
QStringList islevler(const QObject& s, const Sinif& c)
{
    if (c.disari.isEmpty() && c.yalniz.isEmpty()) return {};
    QStringList l;
    const QMetaObject* m = s.metaObject();
    for (int i = m->methodOffset(); i < m->methodCount(); ++i) {
        const QMetaMethod f = m->method(i);
        const QString ad = QString::fromLatin1(f.name());
        if (f.methodType() != QMetaMethod::Slot || !ad.startsWith(u"test_"_s) || ad.endsWith(u"_data"_s)) continue;
        if (c.disari.contains(ad) || (!c.yalniz.isEmpty() && !c.yalniz.contains(ad))) continue;
        l << ad;
    }
    for (const QString& y : c.yalniz)
        if (!l.contains(y)) qFatal("tst_anytype_ortak: %s sınıfında %s yok", c.ad, qPrintable(y));
    return l;
}

}  // namespace

class TstAnytypeOrtak : public QObject {
    Q_OBJECT

private slots:
    void test_senaryolar_gecer()
    {
        QVERIFY2(senaryoHatasi == 0, "senaryo sınamalarından biri düştü (yukarıdaki FAIL satırları)");
    }

    void test_fiksturler_guncel()
    {
        QVERIFY(o::kayitci);
        const bool yaz = qEnvironmentVariableIntValue("KELAM_ORTAK_YAZ") == 1;
        // Düşen senaryonun kaydı hatalı davranışı ya da yarım çağrı dizisini taşır: masaüstü esas olduğundan Android'e
        // doğru diye geçerdi. Yazma kipinde hiçbir dosyaya dokunulmaz (Görev 3 denetimi M1).
        if (yaz && senaryoHatasi != 0)
            QFAIL("senaryolar düştü: fikstür yazılmadı (davranış bilerek mi değişti? değilse çekirdeği düzelt)");
        // Külliyatsız makinede senaryoların bir kısmı atlanır: fikstür eksik üretilir, ne karşılaştırılır ne yazılır.
        QVERIFY2(!yaz || sinama::kulliyatVar(), "külliyat yok: fikstür yazılmadı");
        sinama::kulliyatGerek();
        ozetOrnekleri();
        kayitOrnekleri();
        gunlukFiksturu();
        ozellikFiksturu();
        notBloklariOrnekleri();
        oturumOrnekleri();
        agacOrnekleri();
        yazimKarariOrnekleri();
        defterOrnekleri();
        kelimeAnahtariOrnekleri();
        herkulOrnekleri();
        if (QTest::currentTestFailed())
            return;
        if (yaz) QVERIFY(QDir().mkpath(dizin()));
        QStringList farklar;
        for (const QString& ad : DOSYALAR) {
            const QJsonArray l = o::kayitci->ornekler.value(ad);
            qInfo().noquote() << ad << ":" << l.size() << "örnek," << o::kayitci->atlanan.value(ad) << "atlandı";
            QVERIFY2(!l.isEmpty(), qPrintable(ad + u": örnek yok"_s));
            QSet<QString> adlar;
            for (const QJsonValue& v : l) {
                const QString a = v.toObject().value(u"ad"_s).toString();
                QVERIFY2(!adlar.contains(a), qPrintable(ad + u": aynı adlı iki örnek: "_s + a));
                adlar.insert(a);
            }
            const QByteArray uretilen = dosyaMetni(ad, l);
            QFile f(dosyaYolu(ad));
            if (yaz) {
                QVERIFY2(f.open(QIODevice::WriteOnly | QIODevice::Truncate), qPrintable(f.fileName()));
                QVERIFY2(f.write(uretilen) == uretilen.size() && f.flush(), qPrintable(f.fileName() + u": yarım yazıldı"_s));
                continue;
            }
            if (!f.open(QIODevice::ReadOnly)) {
                farklar << f.fileName() + u": dosya yok (masaustu/araclar/anytype-ortak-uret.sh üretir)"_s;
                continue;
            }
            const QByteArray dosyada = f.readAll();
            if (dosyada != uretilen) farklar << ad + u".json · "_s + ilkFark(dosyada, uretilen);
        }
        QVERIFY2(farklar.isEmpty(), qPrintable(u"ortak fikstürler güncel değil (davranış bilerek değiştiyse anytype-ortak-uret.sh; değilse çekirdeği düzelt):\n"_s + farklar.join(u'\n')));
    }
};

int main(int argc, char** argv)
{
    qputenv("TZ", "UTC");
    tzset();
    QGuiApplication app(argc, argv);   // tst_anytype_plan QTEST_MAIN'dir
    o::Kayitci kayitci;
    o::kayitci = &kayitci;
    senaryoHatasi = 0;
    for (const Sinif& c : SINIFLAR) {
        const std::unique_ptr<QObject> s(c.uret());
        kayitci.sinif = QString::fromLatin1(c.ad);
        senaryoHatasi += QTest::qExec(s.get(), QStringList{QCoreApplication::arguments().value(0), u"-silent"_s} + islevler(*s, c));
    }
    // Sınama kancası (anytype_ortak_yazmaz): bir senaryo düşmüş gibi davran.
    if (qEnvironmentVariableIntValue("KELAM_ORTAK_SAHTE_DUSUS") == 1) ++senaryoHatasi;
    TstAnytypeOrtak t;
    const int sonuc = QTest::qExec(&t, argc, argv);
    // Dosya başına örnek ve atlanan (taşınamaz ya da çok büyük) sayısı: qInfo senaryoların -silent'ı yüzünden görünmez.
    for (const QString& ad : DOSYALAR)
        std::fprintf(stderr, "ortak %s: %lld örnek, %d atlandı\n", qPrintable(ad), qlonglong(kayitci.ornekler.value(ad).size()),
            kayitci.atlanan.value(ad));
    o::kayitci = nullptr;
    return sonuc;
}

#include "tst_anytype_ortak.moc"
