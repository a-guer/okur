#pragma once

// Bağlan akışının, onayların ve Çıkış'ın metinleri, birebir. Kaynaklar:
//  - veri paylaşım onayı: yapı ve ton Android activation_strings.xml `forest_consent_*` ile aynı (başlık, gövde,
//    maddeler, ne zaman, gerekli, düğmeler); içerik masaüstünün gerçekten gönderdiği (Ruling 12a). Başlık, gerekli
//    cümlesi ve düğmeler Android'le ortak (tst_hesap `onay_metinleri_masaustune_ozgu` xml'den okuyup karşılaştırır);
//    gövde, maddeler ve ne zaman masaüstüne özgü ve sınamada sabit;
//  - ağ hatası: aynı dosyadaki `forest_network_error`;
//  - Bağlan ekranı ve Çıkış: Android hesap/BaglanMetinleri.kt (BaglanMetinleri, CikisMetinleri: "word for word as on
//    the desktop app");
//  - eşitleme onayı: Global Constraints ve Android esitleme/arayuz/EsitlemeMetinleri.kt (ONAY_*).
// Bütün arayüz metinleri Türkçe.

#include <QString>

namespace kelam {

namespace PaylasimOnayiMetinleri {
inline const QString BASLIK = QStringLiteral("Okuma verilerinin paylaşımı");
// Ruling 12a (masaüstü Orman Task 13–14 ile güncellendi): eşitleme açıkken (ve ilk tam çekme bittikten sonra) masaüstü
// de Takip'e telefonla aynı raporu gönderir (OrmanRaporu: orman_gunu, plan_gunu_ozeti, okuma_kaydi toplamları, kitap
// adları; "Notlarımı sorumlumla paylaş" açıksa yönetici anahtarına mühürlü not kutusu: kitap notları, vurgular,
// kelime notları, favoriler; canlı paylaşım açıksa okuma_araligi'ler). Canlı paylaşım açıksa (eşitlemeden bağımsız)
// okunan kitap, açılışı ve etkin süresi canlı durumla gider (OrmanRaporcu). Bağlanırken kayıt bilgisi gider,
// eşitleme açıkken bu bilgisayarın okuma verileri (EsitlemeMotoru: kitap, okuma_kaydi,
// okuma_araligi, okunan_bolum, sözlük ad alanları — sozcuk, sozcuk_bakis (cevreMetin dahil), sozcuk_notu, madde_acilis, tdv_gizli
// ("Listeden çıkar"), kelime_rengi ("Rengi kaldır": yalnız yazılış ve tarih), kelime_tekrar
// (kelime kartları: hangi kelimenin ne zaman sorulacağı), kelime_solma (bakılmış kelimenin okunduğu günler) — ve boş sunucuya ilk dökümde depodaki öbür ad alanları — notlar, vurgular, yer imleri,
// ayarlar). Sözlük sunucusu (Task 6, SozlukIstemci): bakışta kelime + dar (8) ve geniş (40, Baglam.cpp) bağlam gider;
// seçilen söz öbeğinde (2–6 kelime) öbek geniş bağlamıyla POST /v1/ifade ile (o ucu tanımayan eski sunucuya bütün öbek
// kelime gibi /v1/bak ile), parçaları birbirinin bağlamıyla /v1/bak ile gider; sunucu öbeğin maddesini ve cümledeki anlamını
// seçsin diye öbeği ve bağlamını YZ'ye sorabilir (YZ anlam yazmaz);
// madde açılınca (büyük pencere; Kelimeler ekranından da) GET /v1/tdv/<slug> ya da /v1/kubbealti/<id> ile maddenin
// kimliği gider; istekte hesap, token ya da cihaz kimliği yoktur. Sunucu (sozluk-sunucu cozucu.py) güçlü katlanmış
// sol|kelime|sağ anahtarını bulduğu sonuçla önbelleğinde saklar; kural yetmezse geniş bağlamı YZ seçicisine sorar;
// bulduğu maddenin kaynak sayfasını (TDV ya da Lügatim) kendisi bir kez açar (okurdan bir şey taşımaz).
inline const QString GOVDE = QStringLiteral(
    "Sunucuya bağlandığında Okur bu bilgisayardan dışarıya yalnız aşağıdakileri gönderir:");
// Sözlük sunucusu maddesi: OGELER'in dördüncüsü. Sözlüksüz 0.1.0'la bağlanmış kurulumlara sözlük ilk kez ağa çıkmadan
// önce bir kerelik bildirimde de bu gösterilir (SozlukOnayiMetinleri).
inline const QString SOZLUK_MADDESI = QStringLiteral(
    "Bir kelimeye ya da seçtiğin kısa bir metne baktığında: o kelime ya da metin ve iki yanındaki en çok 40'ar harflik metin, anlamı bulunsun diye sözlük "
    "sunucusuna gider; hesabın ve cihaz kimliğin gitmez. Bir sözlük maddesini açınca (Kelimeler ekranından da) o "
    "maddenin kimliği sözlük sunucusuna gider. Sözlük sunucusu kelimeyi ya da metni yanındaki birkaç harfle ve "
    "bulduğu anlamla saklar; doğru maddeyi ve cümledeki anlamı seçmek için gerekirse baktığın kelimeyi ya da metni iki "
    "yanındaki o metinle birlikte bir yapay zekâ hizmetine sorar. Yapay zekâ yalnız doğru maddeyi bulmaya yarar; anlam "
    "yazmaz, gösterilen metin sözlüğün kendisidir. Sözlükte ararken yazdığın harfler ve sözlüğe sorduğun soru (bir TDV "
    "maddesinin içinde sorduysan o maddenin kimliğiyle birlikte) sözlük sunucusuna gider. Sunucu soruyu, cevabın yazılı olduğu yeri bulması "
    "için yapay zekâ hizmetine sorar; sorunun metnini saklamaz. Sözlük sunucusu bulduğu maddenin "
    "kaynak sayfasını (TDV ya da Lügatim) bir kez açar; bu ziyarette senden bir bilgi gitmez.");
inline const QString OGELER = QStringLiteral(
    "• Bağlanırken bir kez: Orman Takip'teki kod, bu bilgisayarın cihaz kimliği ve okuyucu anahtarının açık yarısı\n"
    "• Cihazlar arasında eşitlemeyi açarsan bu bilgisayardaki okuma verilerin: notlar, vurgular, yer imleri, "
    "okuduğun bölümler, kitaplarda kaldığın yerler, okuma kayıtları, baktığın kelimeler (geçtiği yer ve "
    "çevresindeki metinle), kelime "
    "notların, sözlükte madde açma sayıların, listeden çıkardığın maddeler ve ayarlar\n"
    "• Eşitlenen okuma verilerin okuma grubunun sunucusunda, sunucunun okuyabileceği biçimde saklanır ve oradan öbür "
    "cihazlarına gelir\n"
    "• ") + SOZLUK_MADDESI + QStringLiteral("\n"
    "• Eşitleme açıkken sorumluna: okuma ormanın, okuma planlarının durumu, kitap başına günlük okuma sürelerin ve "
    "\"Notlarımı sorumlumla paylaş\" açıksa kitap notların, vurguların, kelime notların ve favori kelimelerin "
    "(sorumlunun anahtarıyla şifreli; yalnız sorumlun açabilir)\n"
    "• \"Şu an okuduğum kitabı paylaş\"ı açarsan sorumluna: o an okuduğun kitap, kaç dakikadır okuduğun ve günün "
    "hangi saatlerinde okuduğun\n"
    "• Ayrıca sorulur, yalnız sen açarsan: hangi sayfayı ne kadar okuduğun, baktığın her TDV kelimesinde ne kadar "
    "durduğun (şifreli; yalnız sorumlun okur) ve programın hata özetleri");
// Spec §6 "Onay metinleri": NE_ZAMAN'ın ilk cümlesi; bir kerelik hesap bildirimi de onu gösterir.
inline const QString RAPOR = QStringLiteral(
    "Bu bilgisayar da telefon gibi okuma ormanını, okuma planlarının durumunu ve okuma sürelerini sorumluna gönderir; "
    "not paylaşımı açıksa notlarını da (sorumlunun anahtarıyla şifreli). Şu an okuduğun kitap yalnız canlı paylaşımı "
    "açarsan gider.");
// Android `forest_consent_when`'in hayırhah cümlesi, birebir: sorumlu bildirilen her şeyi (notlar hariç) bir
// arkadaşına salt okunur gösterebilir (Hayırhah uygulaması). NE_ZAMAN'da ve hesap bildiriminde RAPOR'un ardından.
inline const QString HAYIRHAH = QStringLiteral(
    "Sorumlun, bu bilgileri (notlar hariç) bir arkadaşına \"hayırhah\" olarak salt okunur gösterebilir.");
// `forest_consent_when`'in yerine (Ruling 11b zamanlaması): tetikler EsitlemeZamanlayici'dakiler — açılış, açıkken
// 30 sn'de bir, yerel değişiklikten 3 sn sonra, kitap kapanınca, uygulama kapanırken (en çok 2 sn), ağ geri gelince;
// kitap açılınca ayrıca eşitlenmez; uygulama kapalıyken arka plan işi yoktur. Sözlük: bakış anında istek; okuma
// ekranı açıkken SozlukNabzi 20 sn'de bir gövdesiz GET /v1/saglik. EsitlemeMotoru onay "1" değilse ağa
// çıkmaz. Bağlantı tailnet (WireGuard) üstünden şifreli; çakışmada HLC'si büyük olan (en son değişen) kazanır.
// Okuma araçları Task 9: plan sorgusu (VeriServisi::planlariYenile — GET /v1/inbox, gerekirse GET /v1/plans/<id>;
// yalnız Bearer token, gövde yok) onaydan bağımsız, kimlik varken: her eşitleme isteğinin sonunda son denemeden 5 dk
// geçtiyse (açılışın eşitlemesi dahil) ve Plan ekranı açılınca (10 sn). Takip raporu (OrmanRaporcu): açılış, kitap
// açma/kapama, 5 dk'da bir, kapanış; yalnız orman hazırken (eşitleme açık, ilk tam çekme bitti) ve hesap onayı
// güncelken (sürüm 2; eski kurulumda bildirim yanıtlanınca). Canlı durum:
// okurken 2 dk'da bir ve okuma bitince bir kez (kapama, duraklatma, boşta); canlı paylaşım kapalıyken yalnız
// kapatıldığı an bir kez "kapalı" bilgisi (okuma verisi değil).
inline const QString NE_ZAMAN = RAPOR + QStringLiteral(" ") + HAYIRHAH + QStringLiteral(
    " Ormanın telefonundakiyle aynı kalsın diye bunlar yalnız cihazlar arasında eşitleme açıkken gider: açılışta, bir "
    "kitabı açınca ve kapatınca, uygulama açıkken 5 dakikada bir ve uygulamayı kapatırken. Canlı paylaşım açıksa "
    "okuduğun kitap, okurken 2 dakikada bir ve okumayı bırakınca gider. Bunların dışında, eşitlemeyi açmadıkça okuma "
    "grubunun sunucusuna okuma verin gitmez; yalnız sorumlunun bu bilgisayara atadığı okuma planları açılışta, uygulama açıkken 5 dakikada bir ve Plan ekranını açınca sorulur (istekle "
    "yalnız bu bilgisayarın bağlantı kimliği gider); sözlük sunucusuna yalnız bir kelimeye ya da seçtiğin kısa bir metne baktığında o metin, bir sözlük maddesini açınca o maddenin kimliği, "
    "sözlükte ararken yazdığın harfler ve soru sorunca o soru gider; "
    "okurken bağlantıyı denetlemek için 20 saniyede bir içi boş bir yoklama yapılır. Eşitlemeyi açarsan "
    "uygulama açıkken eşitler: açılışta, 30 saniyede bir, bir değişiklikten birkaç saniye sonra, bir kitabı "
    "kapattığında, uygulamayı kapatırken ve ağ geri gelince. Uygulama kapalıyken hiçbir şey gitmez. Bağlantı "
    "şifrelidir; aynı kayıt iki cihazda değiştiyse en son değişen geçerli olur. Eşitlemeyi, not paylaşımını ve canlı "
    "paylaşımı Ayarlar › Eşitleme'den istediğin zaman kapatabilirsin.");
// Global Constraints: forest_consent_required yerine bu cümle (Android'de de artık aynısı).
inline const QString GEREKLI = QStringLiteral("Çıkış yapabilirsin; kitapların ve notların cihazda kalır.");
inline const QString KABUL = QStringLiteral("Kabul ediyorum");
inline const QString VAZGEC = QStringLiteral("Vazgeç");
} // namespace PaylasimOnayiMetinleri

// Güncel sözlük maddesinden önce bağlanmış kurulumlara bir kerelik sözlük bildirimi (SozlukVekili::onayBekliyor): yanıtlanana dek
// sözlük ağa çıkmaz, saklı cevaplarla çalışır. Sözlüğü kapalı tutana sorulmaz; yeniden açınca sorulur. Sürümler: 1 sözlük, 2 elle
// arama ve TDV maddesinde soru, 3 maddesiz (genel) soru. SURUM: Ayarlar.sozlukOnaySurumu bununla
// karşılaştırılır; bağlanırken onay metnini gören (BaglanDenetleyici::paylasimiKabulEt) ve bildirimin iki düğmesi
// onu yazar. Masaüstüne özgü (Android'de karşılığı yok).
namespace SozlukOnayiMetinleri {
inline constexpr int SURUM = 3;
inline const QString BASLIK = QStringLiteral("Sözlük sunucusuna gidenler");
inline const QString GIRIS = QStringLiteral(
    "Sözlükte giden bilgiler değişti. Sözlüğü kullandığında bu bilgisayardan yalnız şunlar gider:");
inline const QString METIN = PaylasimOnayiMetinleri::SOZLUK_MADDESI
    + QStringLiteral(" Okurken bağlantıyı denetlemek için 20 saniyede bir içi boş bir yoklama yapılır.");
inline const QString TAMAM = QStringLiteral("Tamam");
inline const QString KAPALI_TUT = QStringLiteral("Sözlüğü kapalı tut");
} // namespace SozlukOnayiMetinleri

// "Şu an okuduğum kitabı paylaş" (canlı paylaşım; masaüstü Orman Task 14). Android'de bu, onay sürümü 2'nin eklediği
// şeydir (HesapDeposu.liveSharingConsented; Ayarlar › Hizmetler'deki "Yeni paylaşım onayı" metni): o an okunan kitap
// ve okuma saatleri (intervals). Masaüstünde ayrı bir anahtardır, varsayılan kapalı; açmak bu metni kabul etmektir.
// SURUM: Ayarlar.canliPaylasimOnaySurumu; metin anlamca değişirse artar (eski sürümle açık olan kapalı sayılır).
namespace CanliPaylasimMetinleri {
inline constexpr int SURUM = 1;
inline const QString METIN = QStringLiteral(
    "Sorumlun Orman Takip'te o an bu bilgisayarda okuduğun kitabı, kaç dakikadır okuduğunu ve günün hangi saatlerinde "
    "okuduğunu görebilir; ilerlemeni (notların hariç) bir arkadaşına hayırhah olarak gösterebilir. Kapalıyken o an "
    "okuduğun kitap ve okuma saatlerin gönderilmez; öbür raporlar bundan etkilenmez.");
} // namespace CanliPaylasimMetinleri

// Güncel onay metninden önce bağlanmış kurulumlara bir kerelik bildirim (BaglanDenetleyici::hesapBildirimiBekliyor;
// HesapOnayPenceresi). SURUM: Ayarlar.hesapOnaySurumu bununla karşılaştırılır; bağlanırken güncel onay metnini gören
// (paylasimiKabulEt) ve bildirimi yanıtlayan onu yazar. Takip raporu (not kutusu, canlı durum dahil) bildirim
// yanıtlanana kadar bekler (OrmanRaporcu::onayAyarla): eski metin notların bu bilgisayardan sorumluya gitmeyeceğini
// söylüyordu. Yanıt hangisi olursa olsun raporlar sonra gider (orman, plan durumu ve okuma süreleri telefonda da hesap
// onayının parçası; ayrıca kapatılamaz); plan sorgusu bildirimi beklemez (sürüm 1'in konusu). Not paylaşımı bildirimde
// bir anahtarla seçilir ve kapalı başlar (final inceleme I2: telefonda kapatmış olabilecek kullanıcının notları
// masaüstünden sorulmadan gitmesin; yeni bağlananın onay metni notları açıkça sayar, onda varsayılan açık kalır).
// Canlı paylaşım sorulur: "Aç" canlı paylaşımı açar, "Şimdi değil" (ve kapatmak) kapalı bırakır. Sürümler: 1 plan
// sorgusu, 2 Takip raporu ve canlı paylaşım. 1'i hiç görmemiş kuruluma (0) plan sorgusu da anlatılır (PLAN_METNI).
// Masaüstüne özgü.
namespace HesapOnayiMetinleri {
inline constexpr int SURUM = 2;
inline const QString BASLIK = QStringLiteral("Sorumluna giden raporlar");
inline const QString METIN = PaylasimOnayiMetinleri::RAPOR + QStringLiteral(" ") + PaylasimOnayiMetinleri::HAYIRHAH
    + QStringLiteral(" Ormanın telefonundakiyle aynı kalsın diye raporlar yalnız cihazlar arasında eşitleme açıkken "
                     "gider. Aşağıdaki seçimleri sonra da Ayarlar › Eşitleme'den değiştirebilirsin.");
inline const QString PLAN_METNI = QStringLiteral(
    "Okur sorumlunun bu bilgisayara atadığı okuma planlarını da açılışta, uygulama açıkken 5 dakikada bir ve Plan "
    "ekranını açınca sorar; bu istekle yalnız bu bilgisayarın bağlantı kimliği gider, okuma verin gitmez.");
// Not paylaşımı anahtarı (Ayarlar › Eşitleme'deki "Notlarımı sorumlumla paylaş"ın bildirimdeki adı).
inline const QString NOT_ANAHTARI = QStringLiteral("Notlarımı da sorumlumla paylaş");
inline const QString NOT_METNI = QStringLiteral(
    "Kitap notların, vurguların, kelime notların ve favori kelimelerin raporla birlikte sorumluna gider; şifrelidir, "
    "yalnız sorumlun açabilir. Kapalıyken notların bu bilgisayardan gitmez.");
inline const QString CANLI_SORU = QStringLiteral("Şu an okuduğun kitabı da paylaşmak ister misin?");
inline const QString AC = QStringLiteral("Aç");
inline const QString SIMDI_DEGIL = QStringLiteral("Şimdi değil");
} // namespace HesapOnayiMetinleri

// "Okuma sürelerimi paylaş" ve "Hata özetlerini gönder" (KayitOnayPenceresi, Ayarlar › Eşitleme; kayıt tasarımı §5). Telefonun
// KayitMetinleri'yle birebir (tst_kayit_paylasimi o dosyayı okuyup karşılaştırır). Kendi sürümü olan ayrı onaydır: raporlar onu
// beklemez, HesapOnayiMetinleri::SURUM değişmez.
namespace KayitOnayiMetinleri {
inline constexpr int SURUM = 1;
inline const QString BASLIK = QStringLiteral("Sorumluna gidebilecek iki yeni bilgi");
inline const QString GIRIS = QStringLiteral(
    "Sen açmadıkça ikisi de gönderilmez. Kapalı bırakırsan uygulamada hiçbir şey değişmez.");
inline const QString SURE = QStringLiteral("Okuma sürelerimi paylaş");
inline const QString SURE_METNI = QStringLiteral(
    "Hangi sayfayı ne kadar okuduğun ve baktığın her TDV kelimesinde (kısa özetine baktıkların dahil) ne kadar durduğun "
    "sorumluna gider. Şifrelidir, yalnız o açabilir; hayırhah görmez. Kendi eklediğin kitapların sayfaları gitmez. 90 gün "
    "sonra silinir.");
inline const QString HATA = QStringLiteral("Hata özetlerini gönder");
inline const QString HATA_METNI = QStringLiteral(
    "Program hata verirse hatanın türü, programın neresinde ve ne zaman olduğu, sürüm, cihazın ve hatadan hemen önce ne "
    "yapıldığı (kitap ya da sözlük açma gibi) sorumluna gider. Hangi kitap ya da kelime olduğu ve notların gitmez. 30 gün "
    "sonra silinir.");
inline const QString SONRA = QStringLiteral("Sonra Ayarlar'dan değiştirebilirsin.");
inline const QString TAMAM = QStringLiteral("Tamam");
// Yalnız Ayarlar'da, açık anahtarın altında.
inline const QString KAPATINCA = QStringLiteral(
    "Kapatınca sunucudaki kopya da silinir. Başka cihazında açıksa oradan gitmeye devam eder.");
// Yalnız Ayarlar'da, kapalı anahtarın altındaki düğme, sorusu ve bildirimi.
inline const QString SIL = QStringLiteral("Sunucudaki kayıtlarımı sil");
inline const QString SURE_SIL_SORUSU = QStringLiteral("Bütün cihazlarından gönderilen süreler silinsin mi?");
inline const QString HATA_SIL_SORUSU = QStringLiteral("Bütün cihazlarından gönderilen hata özetleri silinsin mi?");
inline const QString SIL_ONAYI = QStringLiteral("Sil");
inline const QString VAZGEC = QStringLiteral("Vazgeç");
inline const QString SILINECEK = QStringLiteral("Sunucudaki kayıtların ilk bağlantıda silinecek.");
} // namespace KayitOnayiMetinleri

// Ayarlar › Eşitleme › "Sorumlunla paylaşım" (masaüstü Orman Task 14). Not paylaşımı açıklamaları Android
// ForestNotesSharingCard'ın masaüstü uyarlaması (raporlar yalnız eşitleme açıkken gider).
namespace PaylasimAyarMetinleri {
inline const QString BASLIK = QStringLiteral("Sorumlunla paylaşım");
inline const QString ACIKLAMA = QStringLiteral(
    "Eşitleme açıkken okuma ormanın, okuma planlarının durumu ve okuma sürelerin sorumluna gider. Aşağıdakileri sen "
    "seçersin.");
inline const QString NOT_ANAHTARI = QStringLiteral("Notlarımı sorumlumla paylaş");
inline const QString NOT_ACIK = QStringLiteral(
    "Kitap notların, vurguların, kelime notların ve favori kelimelerin raporla birlikte sorumluna gider; şifrelidir, "
    "yalnız sorumlun açabilir. Kapatırsan sunucudaki kopya, eşitleme açıkken giden ilk raporla silinir.");
inline const QString NOT_KAPALI = QStringLiteral(
    "Notların sorumluna bu bilgisayardan gitmez. Açarsan sorumlun Orman Takip'te görebilir.");
inline const QString CANLI_ANAHTARI = QStringLiteral("Şu an okuduğum kitabı paylaş");
inline const QString CANLI_METNI = CanliPaylasimMetinleri::METIN;
} // namespace PaylasimAyarMetinleri

// "Sunumda görünsün" (Ayarlar › Eşitleme › Sunum; Okur Sunum tasarımı §3). Eşitleme onayından ayrı izindir, hesabındır. METIN
// tasarımdaki metnin harfi harfine aynısıdır ve telefondakiyle aynıdır; anlamca değişirse SURUM (sunucu: sunum.IZIN_SURUMU) artar.
namespace SunumMetinleri {
inline constexpr int SURUM = 1;
inline const QString YETENEK = QStringLiteral("sunum1");   // sunucunun gelen kutusundaki adı
inline const QString BASLIK = QStringLiteral("Sunum");
inline const QString ANAHTAR = QStringLiteral("Sunumda görünsün");
inline const QString METIN = QStringLiteral(
    "Açarsan bütün kitaplardaki notların ve vurguların, baktığın kelimeler ve onlara yazdığın notlar, okuma sürelerin, "
    "okuduğun günler ve kaldığın yer, adınla birlikte Okur Sunum programında, birlikte konuşulurken ekranda "
    "gösterilebilir. Kendi eklediğin kitapların adları ve onlardan aldığın alıntılar da buna dahildir. Öbür okurlar kendi "
    "Okur'larında bunları göremez. Kapatınca sunumdan kalkar.");
inline const QString AC = QStringLiteral("Aç");
inline const QString VAZGEC = QStringLiteral("Vazgeç");
inline const QString AD_ALANI = QStringLiteral("Sunumda görünecek adın");
inline const QString AD_DEGISTIR = QStringLiteral("Adı değiştir…");
inline const QString AD_DEGISTIR_BASLIK = QStringLiteral("Sunumdaki adın");
inline const QString KAYDET = QStringLiteral("Kaydet");
// Anahtarın altındaki durum satırı.
inline const QString KAPALI = QStringLiteral("Kapalı. Okur Sunum'da görünmüyorsun.");
inline const QString ACIK = QStringLiteral(
    "Açık. Notların, kelimelerin ve okumaların Okur Sunum'da adınla gösterilebilir. Kapatınca sunumdan kalkar.");
inline const QString BEKLIYOR = QStringLiteral("Kapatılıyor, bağlantı bekleniyor");
inline const QString ESITLEME_GEREKLI = QStringLiteral("Açmak için önce cihazlar arasında eşitlemeyi aç.");
inline const QString BAGLANTI_GEREKLI = QStringLiteral("Açmak için önce bağlantı dosyasını içe aktar.");
// Sunucu adı bildirmez: yalnız bu bilgisayarda yazılmış ad söylenir (öbür cihazda sonradan değişmiş olabilir).
inline const QString AD_SATIRI = QStringLiteral("Bu bilgisayarda yazdığın ad: %1");
// Hatalar.
inline const QString AD_GEREKLI = QStringLiteral("Sunumda görünecek bir ad yaz.");
inline const QString YANIT_YOK = QStringLiteral("Sunucudan yanıt alınamadı. Biraz sonra yeniden dene.");
inline const QString ACILAMADI = QStringLiteral("Sunucu isteği kabul etmedi. Biraz sonra yeniden dene.");
inline const QString BASKA_CIHAZDA_KAPANDI = QStringLiteral("Sunum izni başka bir cihazında kapatılmış; ad değiştirilmedi.");
inline const QString KAYDEDILEMEDI = QStringLiteral("Seçimin kaydedilemedi; diskte yer açıp yeniden dene.");
inline const QString CIKIS_UYARISI = QStringLiteral(
    "Sunum izninin kapatılması henüz sunucuya ulaşmadı. Bağlantı yoksa izin, bu hesaba yeniden bağlanana dek açık kalır.");
// Çıkarken izin açık ya da açık olabilir (HesapBilgisi::sunumBelirsiz): izin hesabındır, çıkmak kapatmaz.
inline const QString CIKIS_ACIK = QStringLiteral(
    "Sunumda görünme iznin açık; çıkış yapınca da açık kalır. Görünmek istemiyorsan önce Sunum bölümünden kapat.");
} // namespace SunumMetinleri

// Android EsitlemeMetinleri.ONAY_* ile birebir (Android EsitlemeMetinleriTest bu dosyayı okuyup karşılaştırır). P11:
// "okuduğun bölümler" (okunan_bolum) eklendi; onay sürümü 1 kalır (D12: sunucu tam eşit sürüm ister).
namespace EsitlemeOnayiMetinleri {
inline const QString BASLIK = QStringLiteral("Cihazlar arasında eşitleme");
inline const QString METIN = QStringLiteral(
    "Okuma verilerin (notlar, vurgular, kelimeler, okuduğun bölümler, kaldığın yerler, ayarlar) cihazların arasında "
    "eşitlenmek için sunucuda saklanacak.");
inline const QString KABUL = QStringLiteral("Kabul et");
inline const QString RED = QStringLiteral("Şimdi değil");
} // namespace EsitlemeOnayiMetinleri

namespace BaglanMetinleri {
inline const QString BASLIK = QStringLiteral("Bağlan");
inline const QString ACIKLAMA = QStringLiteral("Orman Takip'te bu cihaz için gösterilen 8 haneli kodu gir.");
inline const QString YER_TUTUCU = QStringLiteral("1234 5678");
inline const QString YARDIM = QStringLiteral("Kodu yöneticinden iste.");
inline const QString DUGME = QStringLiteral("Bağlan");
inline const QString BAGLANIYOR = QStringLiteral("Bağlanıyor…");
inline const QString BICIMSIZ = QStringLiteral("8 haneli kodu gir.");
inline const QString KOD_GECERSIZ = QStringLiteral("Kod doğru değil ya da süresi geçti. Takip'teki güncel kodu gir.");
inline const QString CIHAZ_SINIRI = QStringLiteral("Cihaz sınırı doldu; Orman Takip'ten bir cihazı çıkarın.");
inline const QString ONAY_REDDEDILDI = QStringLiteral("Bağlanmadan uygulama açılmaz.");
inline const QString BAGLANTI_KALDIRILDI = QStringLiteral(
    "Bu cihazın bağlantısı sunucuda kaldırılmış. Yeni kod gerekiyor; verilerin bu cihazda duruyor.");
inline const QString BAGLANDI = QStringLiteral("Bağlandı");
inline const QString PARMAK_IZI_IPUCU = QStringLiteral("Orman Takip'te aynı parmak izini görüp onayla.");
inline const QString DEVAM = QStringLiteral("Devam");
// Android ForestServerException'ın yerine: sunucu kod/ileti vermeden 2xx dışı yanıt verirse (ör. vekil sayfası).
inline const QString SUNUCU_HATASI = QStringLiteral("Sunucu isteği kabul etmedi; biraz sonra yeniden dene.");
// Masaüstüne özgü: sunucu bağlantıyı kabul etti ama token bu bilgisayara yazılamadı (ne anahtar zinciri ne dosya).
inline const QString KAYDEDILEMEDI = QStringLiteral(
    "Bağlantı bu bilgisayara kaydedilemedi. Orman Takip'ten yeni kod alıp yeniden dene.");
// Masaüstüne özgü: hesap kayıtlı ama token okunamadı (anahtar zinciri bu oturumda yok ya da silinmiş).
inline const QString KIMLIK_OKUNAMADI = QStringLiteral(
    "Bu bilgisayarın bağlantı bilgisi okunamadı. Yeni kod gerekiyor; verilerin bu cihazda duruyor.");
// Masaüstüne özgü (inceleme 3): Bağlandı adımında bir kez, sırlar anahtar zincirinde değilse.
inline const QString SIR_DOSYADA = QStringLiteral(
    "Anahtar zinciri kullanılamadı; bağlantı bilgisi bu bilgisayarda yalnız senin okuyabileceğin bir dosyada.");
inline const QString SIR_OTURUMDA = QStringLiteral(
    "Anahtar zincirine erişilemedi; bağlantı bilgisi yalnız bu oturumda tutuluyor. Uygulamayı yeniden açınca "
    "Orman Takip'ten yeni kod gerekecek.");
// Masaüstüne özgü: yerel depo açılamadı (kayıt yazılamaz).
inline const QString DEPO_YOK = QStringLiteral("Yerel veriler açılamadı; uygulamayı yeniden başlat.");
// Masaüstüne özgü (masaüstü 6): kayıt sunucusu bilinmiyor (bağlantı dosyası içe aktarılmamış, KELAM_SUNUCU yok);
// kayıt isteği ağa çıkmaz.
inline const QString BAGLANTI_DOSYASI_YOK = QStringLiteral(
    "Bağlanmak için önce sorumlunun verdiği bağlantı dosyasını içe aktar.");
// Yerel durum okunamadı; kod sunucuya gitmedi. Android ile aynı.
inline const QString HAZIRLANAMADI = QStringLiteral("Bağlantı hazırlanamadı; yeniden dene.");
// Eksik ad alanları ("<hesap> · <cihaz adı>").
inline const QString HESAP_YEDEK = QStringLiteral("Hesap");
inline const QString CIHAZ_YEDEK = QStringLiteral("Bu bilgisayar");

inline QString hesapSatiri(const QString& hesap, const QString& cihazAdi)
{
    return (hesap.trimmed().isEmpty() ? HESAP_YEDEK : hesap) + QStringLiteral(" · ")
        + (cihazAdi.trimmed().isEmpty() ? CIHAZ_YEDEK : cihazAdi);
}
inline QString parmakIziSatiri(const QString& parmakIzi)
{
    return QStringLiteral("Anahtar parmak izi: ") + parmakIzi;
}
} // namespace BaglanMetinleri

// Başka hesaba bağlanmadan önceki soru (K25, K26; A2-48: kayıtlar silinmez, saklanır). Başlık, düğmeler ve BIRAKILDI Android
// HesapDegisimiMetinleri ile aynı; metin() telefon A2-48'i alınca yeniden aynı olur.
namespace HesapDegisimiMetinleri {
inline const QString BASLIK = QStringLiteral("Hesap değiştirilsin mi?");
inline const QString DEGISTIR = QStringLiteral("Yine de değiştir");
inline const QString VAZGEC = QStringLiteral("Vazgeç");
inline const QString BIRAKILDI =
    QStringLiteral("Hesap değiştirilmedi. Bu kod kullanıldı; yeniden denemek için yeni kod gerekir.");
// Eski hesabın kayıtları saklanamadı: hiçbir şey değişmedi, eski hesap bağlı kalır.
inline const QString SAKLANAMADI = QStringLiteral(
    "Hesap değiştirilmedi: eski hesabın kayıtları bu bilgisayarda saklanamadı. Diskte yer aç; yeniden denemek için yeni kod "
    "gerekir.");
// sayi: not ve yer imleri birlikte; kanitsiz: sunucuda kopyaları olmayabilir ama bu kesin değil.
inline QString metin(int sayi, bool kanitsiz)
{
    return (kanitsiz ? QStringLiteral("Bu cihazdaki %1 notun sunucuda kopyası olmayabilir.")
                     : QStringLiteral("Bu cihazda eski hesaba henüz gönderilmemiş %1 not var."))
               .arg(sayi)
        + QStringLiteral(" Hesabı değiştirirsen bu bilgisayarda saklanır, yeni hesapta görünmez; eski hesaba dönünce geri gelir.");
}
} // namespace HesapDegisimiMetinleri

// Ayarlar › Eşitleme (Task 12). Android esitleme/arayuz/EsitlemeMetinleri.kt ile aynı olanlar birebir; durum satırı
// Task 12 brief'indeki gibi (sonEsitlemeMetni, VeriVekili.h). Masaüstüne özgüler: iki türlü kapatma (Android'de
// yalnız "her cihazda" vardır; masaüstünde yerel ret de seçilebilir, onayiReddet) ve sırların yeri.
namespace EsitlemeAyarMetinleri {
inline const QString ANAHTAR = QStringLiteral("Cihazlar arasında eşitle");
inline const QString KAPALI = QStringLiteral("Kapalı. Açarsan okuma verilerin cihazlarının arasında eşitlenir.");
inline const QString BASKA_CIHAZDA_KAPANDI = QStringLiteral("Eşitleme başka bir cihazda kapatıldı.");
inline const QString ALAN_DOLDU = QStringLiteral("Eşitleme alanı doldu");
inline const QString DESTEKLENMIYOR = QStringLiteral(
    "Sunucu eşitlemeyi henüz desteklemiyor; sunucu güncellenince kendiliğinden başlar.");
inline const QString HENUZ_YOK = QStringLiteral("Henüz eşitlenmedi");
inline const QString SON_ONEKI = QStringLiteral("Son eşitleme: ");
inline const QString SIMDI_ESITLE = QStringLiteral("Şimdi eşitle");
inline const QString ESITLENIYOR = QStringLiteral("Eşitleniyor…");
inline const QString KAPAT_BASLIK = QStringLiteral("Eşitleme kapatılsın mı?");
inline const QString KAPAT_METNI = QStringLiteral(
    "Sunucudaki eşitleme kayıtların ve eklediğin kitapların sunucudaki kopyası silinir; bütün cihazlarında eşitleme "
    "kapanır. Bu cihazdaki verilerin ve bu cihaza inmiş kitapların yerinde kalır.");
inline const QString KAPAT = QStringLiteral("Kapat");
inline const QString VAZGEC = QStringLiteral("Vazgeç");
inline const QString KAPATILAMADI = QStringLiteral(
    "Eşitleme kapatılamadı; sunucuya ulaşılamadı. Biraz sonra yeniden dene.");
// Masaüstüne özgü (Ruling 12b): iki seçenek; varsayılan ve ilk sıradaki sunucuya dokunmayan yerel kapatma
// (onayiReddet). Sunucudaki veriyi silen "her cihazda" (Android'in tek seçeneği, onayiGeriAl) açıkça seçilmeli ve
// onay düğmesi adını taşır (kırmızı). Açıklaması Android'in KAPAT_METNI'ne bir ek.
inline const QString YALNIZ_BURADA = QStringLiteral("Yalnız bu bilgisayarda kapat");
inline const QString YALNIZ_BURADA_DUGME = QStringLiteral("Yalnız burada kapat");
inline const QString HER_CIHAZDA = QStringLiteral("Bütün cihazlarımda kapat");
inline const QString HER_CIHAZDA_DUGME = QStringLiteral("Her cihazda kapat");
inline const QString HER_CIHAZDA_METNI = KAPAT_METNI + QStringLiteral(" Öbür cihazların da kendi verilerini korur.");
inline const QString ONCE_ESITLE = QStringLiteral("Önce eşitle");
inline QString yalnizBuradaMetni(int bekleyen)
{
    QString m = QStringLiteral(
        "Sunucudaki kayıtların ve öbür cihazlarının eşitlemesi olduğu gibi kalır; yalnız bu bilgisayar eşitlemeyi "
        "bırakır. Bu cihazdaki verilerin yerinde kalır.");
    // onayiYereldeReddet giden kuyruğunu korur (A2-50): eşitleme yeniden açılınca gider.
    if (bekleyen > 0)
        m += QStringLiteral(" Bu bilgisayarda henüz gönderilmemiş %1 değişiklik var; kapatırsan burada bekler, "
                            "eşitlemeyi yeniden açınca gönderilir.")
                 .arg(bekleyen);
    return m;
}
// Sırların yeri (VeriVekili.hesap.sirDeposu): dosya ve oturum Bağlandı adımındaki bildirimle aynı.
inline const QString SIR_ANAHTAR_ZINCIRI = QStringLiteral(
    "Bağlantı bilgisi işletim sisteminin anahtar zincirinde.");
} // namespace EsitlemeAyarMetinleri

// "Çıkış yap" (Ayarlar › Eşitleme, Task 12). Android CikisMetinleri ile aynı.
namespace CikisMetinleri {
inline const QString BASLIK = QStringLiteral("Çıkış yapılsın mı?");
inline const QString CIKIS_YAP = QStringLiteral("Çıkış yap");
inline const QString VAZGEC = QStringLiteral("Vazgeç");

inline QString metin(int bekleyen)
{
    QString m = QStringLiteral(
        "Bu cihazdaki kitapların ve okuma verilerin yerinde kalır; yeniden bağlanmak için Orman Takip'ten yeni kod "
        "gerekir.");
    if (bekleyen > 0)
        m += QStringLiteral(" Gönderilmemiş %1 değişiklik var; aynı hesaba yeniden bağlanıp eşitlemeyi açınca "
                            "gönderilir, ama bağlı değilken sildiklerin geri gelebilir.").arg(bekleyen);
    return m;
}
} // namespace CikisMetinleri

} // namespace kelam
