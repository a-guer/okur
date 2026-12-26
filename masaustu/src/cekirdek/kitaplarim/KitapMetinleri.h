#pragma once

// Kendi kitabını ekleme akışının kullanıcıya görünen metinleri. Android KitapMetinleri.kt ile aynı adlar ve aynı
// metinler (tst_kitap_aktarimi `metinler_androidle_ayni` karşılaştırır). Bir metni değiştirirsen ikisini birden değiştir.

#include <QList>
#include <QPair>
#include <QString>
#include <QStringList>

#define KELAM_KITAP_METINLERI(X)                                                                                  \
    X(ONAY_BASLIK, "Kendi kitabını ekleme")                                                                       \
    X(ONAY_METNI_SAKLAMA,                                                                                         \
      "Eklediğin dosya ve Okur'un ondan çıkardığı metin okuma grubunun Okur sunucusunda saklanır; sunucu bunları " \
      "okuyabilir. Kitap bütün cihazlarına bu sunucudan iner.")                                                   \
    X(ONAY_METNI_PDF, "Sunucu sahibi de kitaplığına PDF'ten çevirdiği kitapları ekleyebilir.")                    \
    X(ONAY_METNI_PAYLASMA,                                                                                        \
      "Bir kitabı grupla paylaşırsan sunucudaki herkes onu görür ve kendi kitaplığına ekleyebilir; notların, "    \
      "vurguların ve okuman yalnız sende kalır.")                                                                 \
    X(ONAY_METNI_GERI_CEKME,                                                                                      \
      "Bu onayı Ayarlar › Eşitleme'den geri çekebilirsin: eklediğin kitaplar sunucudan ve cihazlarından "         \
      "silinir. Kendi ekleyip daha önce sildiklerin sunucudan yaklaşık 30 gün içinde silinir; aynı dosyayı "      \
      "başkası da eklediyse onda kalır. Sunucu sahibinin ekledikleri kitaplığında kalır, notların silinmez.")     \
    X(ONAY_KABUL, "Kabul ediyorum")                                                                               \
    X(VAZGEC, "Vazgeç")                                                                                           \
    X(KITAP_EKLE, "Kitap ekle")                                                                                   \
    X(BIRAKINCA_EKLENIR, "Kitaplığına eklemek için bırak")                                                        \
    X(EKLENEBILEN_BICIMLER, "EPUB, düz metin (.txt), Markdown (.md) ya da Markdown paketi (.textpack, .zip)")     \
    X(DOSYA_SEC, "Dosya seç…")                                                                                    \
    X(WEB_YAZISI_BASLIK, "Web yazısı ekle")                                                                       \
    X(MD_ACIKLAMA,                                                                                                \
      "Bir web yazısını eklemek için yapay zekâya şunu yaz, çıkan metni .md dosyası olarak kaydet")               \
    X(MD_YONERGESI,                                                                                               \
      "Bu sayfadaki ana yazıyı Markdown olarak ver. Hiçbir kelimeyi değiştirme, kısaltma, özetleme, "             \
      "düzeltme yapma; kelimesi kelimesine aktar. Menü, reklam, yorum ve sayfa altı yazılarını alma. "            \
      "Başlıkları # ile, dipnotları [^1] ile göster. Resimleri ve grafikleri yerinde ![açıklama](adres) "         \
      "biçiminde bırak.")                                                                                         \
    X(KOPYALA, "Kopyala")                                                                                         \
    X(KOPYALANDI, "Kopyalandı")                                                                                   \
    X(YONERGE_KOPYALANDI, "Yönerge kopyalandı; yapay zekâya yapıştırabilirsin.")                                  \
    X(YONERGEYI_KOPYALA, "Yapay zekâ yönergesini kopyala")                                                        \
    X(KAPAT, "Kapat")                                                                                             \
    X(TAMAM, "Tamam")                                                                                             \
    X(EKLENIYOR, "Ekleniyor: %1 · %%2")                                                                           \
    X(ASIL_INDIRILIYOR, "İndiriliyor: %1 · %%2")                                                                  \
    X(IPTAL, "İptal")                                                                                             \
    X(RAF_BASLIGI, "Kitaplarım")                                                                                  \
    X(ESITLEME_KAPALI, "Kitap eklemek için Ayarlar › Eşitleme'yi aç.")                                            \
    X(BICIM_DESTEKLENMIYOR,                                                                                       \
      "Yalnız EPUB, düz metin (.txt), Markdown (.md) ve Markdown paketi (.textpack, .zip) eklenebilir.")          \
    X(DOSYA_COK_BUYUK, "Dosya 200 MB'tan büyük; eklenemez.")                                                      \
    X(KOTA_DOLDU, "Kitap alanın doldu. Yer açmak için bir kitabı sil.")                                           \
    X(KOTA_DOLDU_SINIRLI, "Kitap alanın doldu (%1). Yer açmak için bir kitabı sil.")                              \
    X(YUKLEME_BOZULDU, "Dosya yüklenirken bozuldu; yeniden dene.")                                                \
    X(YER_KALMADI, "Cihazda yer kalmadı; kitap indirilemedi.")                                                    \
    X(SUNUCUYA_ULASILAMADI, "Sunucuya ulaşılamadı; bağlantı gelince yeniden dene.")                               \
    X(DOSYA_HATASI, "%1: %2")                                                                                     \
    X(SUNUCU_HATASI, "Sunucu bu isteği yerine getiremedi; biraz sonra yeniden dene.")                             \
    X(COK_FAZLA_YUKLEME, "Aynı anda çok fazla yükleme var. Biraz bekleyip yeniden dene.")                         \
    X(DOSYA_OKUNAMADI, "Dosya boş ya da okunamıyor; eklenemez.")                                                  \
    X(ESITLEME_GEREKLI, "Bunun için Ayarlar › Eşitleme'yi aç.")                                                   \
    X(DONUSTURULUYOR, "Dönüştürülüyor…")                                                                          \
    X(INDIRILIYOR_ONEK, "İndiriliyor · %")                                                                        \
    X(INDIRILECEK, "İndirilecek")                                                                                 \
    X(DONUSTURULEMEDI, "Dönüştürülemedi")                                                                         \
    X(GUNCELLE, "Bu kitap için Okur'u güncelle")                                                                  \
    X(HENUZ_HAZIR_DEGIL, "Kitap henüz hazır değil.")                                                              \
    X(KITAP_SILINDI, "Bu kitap silindi.")                                                                         \
    X(SILINMIS_KITAP, "Silinmiş kitap")                                                                           \
    X(SIL_BASLIK, "Kitabı sil")                                                                                   \
    X(SIL_METNI,                                                                                                  \
      "Bu kitap bütün cihazlarından silinsin mi? Notların ve vurguların silinmez; kitabı yeniden eklersen geri "  \
      "gelir.")                                                                                                   \
    X(SIL, "Sil")                                                                                                 \
    X(ASLINI_INDIR, "Aslını indir…")                                                                              \
    X(ASLI_KAYDEDILDI, "Kitabın aslı kaydedildi.")                                                                \
    X(UZERINE_YAZ_BASLIK, "Dosyanın üzerine yazılsın mı?")                                                        \
    X(UZERINE_YAZ_METNI, "Bu klasörde “%1” adlı bir dosya zaten var. Üzerine yazarsan eskisi silinir.")           \
    X(UZERINE_YAZ, "Üzerine yaz")                                                                                 \
    X(KAYDET, "Kaydet")                                                                                           \
    X(KITAP_DOSYALARI, "Kitaplar")                                                                                \
    X(DUZ_METIN, "Düz metin")                                                                                     \
    X(KITAP_MENUSU, "Kitap menüsü")                                                                               \
    X(KITAP_MENUSU_IPUCU, "Kitap menüsü: Shift+F10 ya da Menü tuşu")                                              \
    X(KITAP_ALANI, "Kitap alanı: %1 MB / %2 GB")                                                                  \
    X(GERI_CEK, "Geri çek")                                                                                       \
    X(ONAY_GERI_CEK, "Kitap ekleme onayını geri çek")                                                             \
    X(ONAY_GERI_CEK_METNI,                                                                                        \
      "Eklediğin kitaplar sunucudan ve cihazlarından silinir. Kendi ekleyip daha önce sildiklerin sunucudan "     \
      "yaklaşık 30 gün içinde silinir. Aynı dosyayı başkası da eklediyse onda kalır. Sunucu sahibinin "           \
      "eklediği PDF kitapları kitaplığında kalır. Notların ve vurguların kalır.")                                 \
    X(RESIM_GOSTERILEMIYOR, "Resim gösterilemiyor")                                                               \
    X(BAGLANTI_BASLIK, "Bağlantıyı aç")                                                                           \
    X(BAGLANTI_METNI, "Bu bağlantı tarayıcıda açılsın mı?")                                                       \
    X(BAGLANTI_METNI_EPOSTA, "Bu adres e-posta uygulamasında açılsın mı?")                                        \
    X(BAGLANTI_AC, "Aç")                                                                                          \
    X(KITAP_GUNCELLENDI, "Kitap güncellendi; yeniden aç.")                                                        \
    X(RESMI_KAPAT, "Kapat")                                                                                       \
    X(GRUP_RAF_BASLIGI, "Gruptan")                                                                                \
    X(GRUPLA_PAYLAS, "Grupla paylaş")                                                                             \
    X(PAYLASMAYI_BIRAK, "Paylaşmayı bırak")                                                                       \
    X(PAYLAS, "Paylaş")                                                                                           \
    X(KITAPLIGIMA_EKLE, "Kitaplığıma ekle")                                                                       \
    X(GRUPTA_PAYLASIYORSUN, "Grupta paylaşıyorsun")                                                               \
    X(PAYLASAN, "%1 paylaştı")                                                                                    \
    X(PAYLASAN_ADSIZ, "Bir arkadaşın paylaştı")                                                                   \
    X(PAYLAS_METNI,                                                                                               \
      "Bu kitap okuma grubundaki herkesin Gruptan rafında görünür; isteyen kendi kitaplığına ekler ve "           \
      "dosyanın aslını da indirebilir. Notların, vurguların ve nerede kaldığın paylaşılmaz. Yalnız paylaşma "     \
      "hakkın olan kitapları paylaş. Paylaşmayı sonradan bıraksan da kitap, eklemiş olan arkadaşlarında "         \
      "kalır.")                                                                                                   \
    X(PAYLAS_GORUNUM, "Grupta şöyle görünecek: %1")                                                               \
    X(PAYLAS_AD_ALANI, "Görünecek adın (isteğe bağlı)")                                                           \
    X(PAYLAS_AD_IPUCU,                                                                                            \
      "Yazdığın ad sunucuda açık durur ve gruptaki herkes görür. Boş bırakırsan \"Bir arkadaşın paylaştı\" "      \
      "yazar. Paylaşmayı bırakınca silinir.")                                                                     \
    X(BIRAK_METNI, "Kitap Gruptan rafından kalkar ve yeni eklenemez. Daha önce ekleyen arkadaşlarında kalır.")    \
    X(HALA_GRUPTA, "Bu kitabı başka bir arkadaşın da paylaşıyor; Gruptan rafında kalır.")                         \
    X(GRUPTAN_KALKMIS, "Bu kitap artık grupta paylaşılmıyor.")                                                    \
    X(PAYLASIM_YALNIZ_EKLEYEN, "Gruptan aldığın kitabı yalnız onu ekleyen arkadaşın paylaşabilir.")               \
    X(PDF_PAYLASIM_YALNIZ_SAHIP, "PDF kitaplarını grupla yalnız sunucu sahibi paylaşabilir.")                     \
    X(SIL_PAYLASILAN_EK,                                                                                          \
      "Bu kitabı grupla paylaşıyorsun; silersen Gruptan rafından da kalkar. Ekleyen arkadaşlarında kalır.")       \
    X(PAYLASIM_ONAYSIZ, "Paylaşmak için kitap ekleme onayı gerekiyor.")                                           \
    X(GRUPTAN_EKLENIYOR, "Ekleniyor…")                                                                            \
    X(PAYLASILDI, "Kitap grupla paylaşıldı.")                                                                     \
    X(PAYLASIM_BIRAKILDI, "Kitabı artık paylaşmıyorsun.")                                                         \
    X(PDF_YALNIZ_SAHIP,                                                                                           \
      "PDF'leri yalnız sunucu sahibi ekleyebilir. Sen EPUB, metin ve Markdown dosyası ekleyebilirsin.")           \
    X(SIL_PDF_METNI,                                                                                              \
      "Bu kitap bütün cihazlarından kalksın mı? Notların ve vurguların silinmez. Kitabı sana yeniden yalnız "     \
      "sunucu sahibi ekleyebilir.")                                                                               \
    X(SUNUCU_DOLU, "Sunucuda yer kalmadı; sunucu sahibine haber ver.")                                            \
    X(DONUSTURULUYOR_SAYFA, "Dönüştürülüyor · %1/%2 sayfa")                                                       \
    X(DURAKLADI, "Çeviri durakladı; biten bölümler okunabilir")                                                   \
    X(KONTROL_SAYISI, "%1 sayfa kontrol edilmeli")                                                                \
    X(BOLUM_BEKLIYOR, "Bu bölüm dönüştürülüyor")                                                                  \
    X(BOLUM_BEKLENIYOR_ISARETI, "Bekleniyor")                                                                     \
    X(SAYFA_KONTROL, "Bu sayfa aslıyla tam eşleşmedi")                                                            \
    X(SAYFA_DENETLENEMEDI, "Bu sayfa aslıyla karşılaştırılamadı")                                                 \
    X(ASLINI_GOSTER, "Aslını göster")                                                                             \
    X(SAYFA_GORUNTUSU_YOK, "Bu sayfanın görüntüsü alınamadı.")                                                    \
    X(PDF_TARANMIS, "Bu PDF taranmış; metin Claude'la okundu ve aslıyla otomatik karşılaştırılamadı")             \
    X(PDF_TARANMIS_KART, "Taranmış: aslıyla karşılaştırılamadı")                                                  \
    X(BILGI_DUZENLE, "Başlığı/yazarı düzenle")                                                                    \
    X(BASLIK_ALANI, "Başlık")                                                                                     \
    X(YAZAR_ALANI, "Yazar")                                                                                       \
    X(BILGI_IPUCU, "Boş bırakırsan dosyadaki bilgi kullanılır.")                                                  \
    X(INDIRILEMEDI, "Kitap bu cihaza indirilemedi.")                                                              \
    X(YENIDEN_DENE, "Yeniden dene")                                                                               \
    X(ONCEKI_SAYFA, "Önceki sayfa")                                                                               \
    X(SONRAKI_SAYFA, "Sonraki sayfa")                                                                             \
    X(SAYFA_SAYACI, "Sayfa %1 / %2")                                                                              \
    X(YAKINLASTIR, "Yakınlaştır")                                                                                 \
    X(UZAKLASTIR, "Uzaklaştır")                                                                                   \
    X(SAYFA_YUKLENIYOR, "Sayfa yükleniyor")                                                                       \
    X(BAGLANTI_ACILMAZ,                                                                                           \
      "Bu adres gösterilenden başka bir yere gidebilir; güvenlik için açılmıyor. "                                \
      "Adresi seçip kopyalayabilirsin.")                                                                          \
    X(BAGLANTI_ACILAMADI, "Bağlantı açılamadı. Adresi seçip kopyalayabilirsin.")                                  \
    X(RESIM, "Resim")                                                                                             \
    X(NOT_TASLAK_SAKLANDI, "Not kaydedilmedi; taslağı bu cihazda saklandı.")                                      \
    X(KAYDEDILMEMIS_NOT, "Önceki sürümden kaydedilmemiş bir notun var; Defter'in başında duruyor.")               \
    X(ESKI_TASLAK_BASLIGI, "Önceki sürümden kalan not")                                                           \
    X(ESKI_TASLAK_ACIKLAMASI, "Kaydedilememişti. Kopyalayıp Defter'e yazabilirsin; işin bitince at.")             \
    X(KITAPLARIM_BOS,                                                                                             \
      "“Kitap ekle” ile kendi EPUB, düz metin ve Markdown dosyalarını ya da bir web yazısının adresini "          \
      "ekleyebilirsin.")                                                                                          \
    X(KITAP_EKLENDI, "Kitaplarım'a eklendi: %1")                                                                  \
    X(IPUCU_KAPAT, "İpucunu kapat")                                                                               \
    X(TASLAGI_AT, "Taslağı at")                                                                                   \
    X(TASLAK_ATILDI, "Taslak atıldı.")                                                                            \
    X(GERI_AL, "Geri al")                                                                                         \
    X(KITAP_GUNCELLENIYOR_KAYDEDILMEDI,                                                                           \
      "Kitap şu an güncelleniyor; bu işlem kaydedilmedi. Biraz sonra yeniden dene.")                              \
    X(BAGLANTIDAN_EKLE, "Bağlantıdan ekle")                                                                       \
    X(ADRES_ETIKETI, "Web yazısının adresi")                                                                      \
    X(ADRES_YER_TUTUCU, "https://…")                                                                              \
    X(AL, "Al")                                                                                                   \
    X(OKURA_EKLE, "Okur'a ekle")                                                                                  \
    X(SAYFA_INDIRILIYOR, "Sayfa indiriliyor…")                                                                    \
    X(YAZI_AYIKLANIYOR, "Yazı ayıklanıyor…")                                                                      \
    X(RESIMLER_INDIRILIYOR, "Resimler indiriliyor (%1)…")                                                         \
    X(EKLENIYOR_BILDIRIMI, "Yazı kitaplığına ekleniyor.")                                                         \
    X(DUZENLEME_BASLIK, "Eklemeden önce gözden geçir")                                                            \
    X(ADSIZ_YAZI, "Adsız yazı")                                                                                   \
    X(OKUMA_SURESI, "~%1 dk okuma")                                                                               \
    X(RESIM_SAYISI, "%1 resim")                                                                                   \
    X(PARCAYI_DUZENLE, "Düzenle")                                                                                 \
    X(PARCAYI_CIKAR, "Çıkar")                                                                                     \
    X(CIKARILDI, "Çıkarıldı")                                                                                     \
    X(GUNCELLENIYOR, "Güncelleniyor…")                                                                            \
    X(ONIZLEME_GUNCELLENEMEDI,                                                                                    \
      "Önizleme güncellenemedi. Ekle'ye basınca yeniden denenir; olmazsa bu parçayı çıkarabilirsin.")             \
    X(ONIZLEME_GUNCELLENDI, "Önizleme güncellendi; vurgulanan parçaya bir bak, sonra Ekle'ye yeniden bas.")       \
    X(PARCA_GUNCELLENDI, "Güncellendi, bir bak")                                                                  \
    X(RESIM_ALINAMADI, "Resim alınamadı")                                                                         \
    X(RESIMLER_ALINAMADI, "%1 resim alınamadı; yerlerinde açıklamaları kalacak.")                                 \
    X(EKLE, "Ekle")                                                                                               \
    X(DEGISIKLIKLER_ATILSIN_MI, "Yaptığın değişiklikler atılsın mı?")                                             \
    X(AT, "At")                                                                                                   \
    X(DUZENLEMEYE_DON, "Düzenlemeye dön")                                                                         \
    X(TUR_PARAGRAF, "Paragraf")                                                                                   \
    X(TUR_BASLIK, "Başlık, düzey %1")                                                                             \
    X(TUR_LISTE, "Liste, %1 madde")                                                                               \
    X(TUR_TABLO, "Tablo, %1 sütun, %2 satır")                                                                     \
    X(TUR_ALINTI, "Alıntı")                                                                                       \
    X(ADRES_GECERSIZ, "Bu bir web adresi değil. https:// ile başlayan bir adres yapıştır.")                       \
    X(ADRES_HTTPS_DEGIL, "Yalnız güvenli (https://) adresler açılabilir.")                                        \
    X(ADRES_YEREL, "Bu adres yerel ağa ya da bu cihaza gidiyor; Okur onu açmaz.")                                 \
    X(SAYFA_ULASILAMADI, "Sayfaya ulaşılamadı. Bağlantını ve adresi denetle.")                                    \
    X(SAYFA_ZAMAN_ASIMI, "Sayfa zamanında yanıt vermedi; biraz sonra yeniden dene.")                              \
    X(SAYFA_BULUNAMADI, "Bu adreste bir sayfa yok.")                                                              \
    X(SAYFA_HTTP_HATASI, "Sayfa açılmadı; site bir hata döndürdü (%1).")                                          \
    X(SAYFA_GIRIS_GEREKLI,                                                                                        \
      "Bu sayfa giriş istiyor ya da Okur'a kapalı. Yazıyı .md olarak kaydedip Dosya seç… ile ekleyebilirsin.")    \
    X(YONLENDIRME_COK, "Sayfa çok fazla yönlendirme yaptı; açılamadı.")                                           \
    X(SAYFA_COK_BUYUK, "Sayfa çok büyük (5 MB üstü); açılamadı.")                                                 \
    X(SAYFA_HTML_DEGIL, "Bu adres bir web sayfası değil. Dosyaysa indirip Dosya seç… ile ekle.")                  \
    X(SERTIFIKA_HATASI, "Sitenin güvenlik sertifikası doğrulanamadı; sayfa açılmadı.")                            \
    X(ONIZLEME_BOS,                                                                                               \
      "Bu sayfada okunacak bir yazı bulunamadı. Sayfa yazısını betikle yüklüyor olabilir; yazıyı .md olarak "     \
      "kaydedip Dosya seç… ile ekleyebilirsin.")                                                                  \
    X(YAZI_COK_UZUN, "Bu yazı tek seferde eklenemeyecek kadar uzun; bazı parçaları çıkar.")                       \
    X(ONIZLEME_HAZIRLANAMADI, "Yazı hazırlanamadı; biraz sonra yeniden dene.")                                    \
    X(ONIZLEME_YOGUN, "Şu an çok istek var; biraz sonra yeniden dene.")                                           \
    X(ONIZLEME_DESTEKLENMIYOR, "Sunucu bu özelliği henüz desteklemiyor; sunucu güncellenince açılır.")            \
    X(PAYLASILAN_ADRES_YOK, "Paylaşılan metinde bir web adresi yok.")                                             \
    X(ONCEKI_DUZENLEME_YARIDA, "Önceki düzenleme yarıda kaldı.")

// Tasarım eki §10'un adlarından var olan sabitle aynı metni taşıyanlar o sabitin eşidir: metin tek yerde yazılı
// (Android'de `const val AD = ESAD`; iki taraf da sınar).
#define KELAM_KITAP_METIN_ESLERI(Y)                                                                               \
    Y(BASLIK_ETIKETI, BASLIK_ALANI)                                                                               \
    Y(YAZAR_ETIKETI, YAZAR_ALANI)                                                                                 \
    Y(TUR_RESIM, RESIM)

namespace kelam::KitapMetinleri {

#define KELAM_KITAP_METNI_TANIMLA(ad, metin) inline const QString ad = QStringLiteral(metin);
KELAM_KITAP_METINLERI(KELAM_KITAP_METNI_TANIMLA)
#undef KELAM_KITAP_METNI_TANIMLA
#define KELAM_KITAP_METIN_ESI_TANIMLA(ad, es) inline const QString& ad = es;
KELAM_KITAP_METIN_ESLERI(KELAM_KITAP_METIN_ESI_TANIMLA)
#undef KELAM_KITAP_METIN_ESI_TANIMLA

// "<dosya adı>: <metin>" (yalnız ekranda). Klasör adresinin sonundaki eğik çizgi adı boşaltmaz; ad yoksa yalnız metin.
inline QString dosyaHatasi(QString yol, const QString& metin)
{
    while (yol.endsWith(u'/'))
        yol.chop(1);
    const QString ad = yol.mid(yol.lastIndexOf(u'/') + 1);
    return ad.isEmpty() ? metin : DOSYA_HATASI.arg(ad, metin);
}

// Onay penceresinin paragrafları, sırayla.
inline QStringList onayParagraflari()
{
    return {ONAY_METNI_SAKLAMA, ONAY_METNI_PDF, ONAY_METNI_PAYLASMA, ONAY_METNI_GERI_CEKME};
}

// (ad, metin) çiftleri, eşler dahil; QML'e giden liste ve Android ile karşılaştıran sınama için.
inline QList<QPair<QString, QString>> tumu()
{
    QList<QPair<QString, QString>> liste;
#define KELAM_KITAP_METNI_EKLE(ad, metin) liste.append({QStringLiteral(#ad), ad});
    KELAM_KITAP_METINLERI(KELAM_KITAP_METNI_EKLE)
#undef KELAM_KITAP_METNI_EKLE
#define KELAM_KITAP_METIN_ESI_EKLE(ad, es) liste.append({QStringLiteral(#ad), ad});
    KELAM_KITAP_METIN_ESLERI(KELAM_KITAP_METIN_ESI_EKLE)
#undef KELAM_KITAP_METIN_ESI_EKLE
    return liste;
}

// (eş adı, eşinin adı) çiftleri; Android'in `const val AD = ESAD` satırlarıyla karşılaştıran sınama için.
inline QList<QPair<QString, QString>> esler()
{
    QList<QPair<QString, QString>> liste;
#define KELAM_KITAP_METIN_ESI_CIFTI(ad, es) liste.append({QStringLiteral(#ad), QStringLiteral(#es)});
    KELAM_KITAP_METIN_ESLERI(KELAM_KITAP_METIN_ESI_CIFTI)
#undef KELAM_KITAP_METIN_ESI_CIFTI
    return liste;
}

} // namespace kelam::KitapMetinleri
