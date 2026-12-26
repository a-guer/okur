package com.huangder.lumibooks.kitaplarim

import java.util.Locale

/**
 * Kendi kitabını ekleme akışının kullanıcıya görünen metinleri. Masaüstü
 * `masaustu/src/cekirdek/kitaplarim/KitapMetinleri.h` ile aynı adlar ve aynı metinler: iki taraf da birbirini
 * sınar (Android `KitapMetinleriTest`, masaüstü `tst_kitap_aktarimi` `metinler_androidle_ayni`). Bir metni
 * değiştirirsen ikisini birden değiştir. Her sabit tek satırda tek dize olarak kalmalı (masaüstü sınaması böyle okur).
 */
object KitapMetinleri {
    const val ONAY_BASLIK = "Kendi kitabını ekleme"
    const val ONAY_METNI_SAKLAMA = "Eklediğin dosya ve Okur'un ondan çıkardığı metin okuma grubunun Okur sunucusunda saklanır; sunucu bunları okuyabilir. Kitap bütün cihazlarına bu sunucudan iner."
    const val ONAY_METNI_PDF = "Sunucu sahibi de kitaplığına PDF'ten çevirdiği kitapları ekleyebilir."
    const val ONAY_METNI_PAYLASMA = "Bir kitabı grupla paylaşırsan sunucudaki herkes onu görür ve kendi kitaplığına ekleyebilir; notların, vurguların ve okuman yalnız sende kalır."
    const val ONAY_METNI_GERI_CEKME = "Bu onayı Ayarlar › Eşitleme'den geri çekebilirsin: eklediğin kitaplar sunucudan ve cihazlarından silinir. Kendi ekleyip daha önce sildiklerin sunucudan yaklaşık 30 gün içinde silinir; aynı dosyayı başkası da eklediyse onda kalır. Sunucu sahibinin ekledikleri kitaplığında kalır, notların silinmez."
    const val ONAY_KABUL = "Kabul ediyorum"
    const val VAZGEC = "Vazgeç"
    const val KITAP_EKLE = "Kitap ekle"
    const val BIRAKINCA_EKLENIR = "Kitaplığına eklemek için bırak"
    const val EKLENEBILEN_BICIMLER = "EPUB, düz metin (.txt), Markdown (.md) ya da Markdown paketi (.textpack, .zip)"
    /** Kitap ekle penceresinin birincil düğmesi (dosya seçiciyi açar). */
    const val DOSYA_SEC = "Dosya seç…"
    const val WEB_YAZISI_BASLIK = "Web yazısı ekle"
    /** MD4: yapay zekâ yönergesinin üstündeki açıklama satırı. */
    const val MD_ACIKLAMA = "Bir web yazısını eklemek için yapay zekâya şunu yaz, çıkan metni .md dosyası olarak kaydet"
    /** MD4/MD7: web yazısını kelimesi kelimesine Markdown olarak aldırma yönergesi (Kopyala panoya yalnız bunu yazar). */
    const val MD_YONERGESI = "Bu sayfadaki ana yazıyı Markdown olarak ver. Hiçbir kelimeyi değiştirme, kısaltma, özetleme, düzeltme yapma; kelimesi kelimesine aktar. Menü, reklam, yorum ve sayfa altı yazılarını alma. Başlıkları # ile, dipnotları [^1] ile göster. Resimleri ve grafikleri yerinde ![açıklama](adres) biçiminde bırak."
    const val KOPYALA = "Kopyala"
    const val KOPYALANDI = "Kopyalandı"
    const val YONERGE_KOPYALANDI = "Yönerge kopyalandı; yapay zekâya yapıştırabilirsin."
    /** Kopyala düğmesinin ekran okuyucu adı. */
    const val YONERGEYI_KOPYALA = "Yapay zekâ yönergesini kopyala"
    /** Kitap ekle penceresini kapatır ([RESMI_KAPAT] resim görünümüne özgü kalır). */
    const val KAPAT = "Kapat"
    /** Son düzenleme panelinde parça düzeltmesini onaylar (§9.2). */
    const val TAMAM = "Tamam"
    const val EKLENIYOR = "Ekleniyor: %1 · %%2"
    const val ASIL_INDIRILIYOR = "İndiriliyor: %1 · %%2"
    const val IPTAL = "İptal"
    const val RAF_BASLIGI = "Kitaplarım"
    const val ESITLEME_KAPALI = "Kitap eklemek için Ayarlar › Eşitleme'yi aç."
    const val BICIM_DESTEKLENMIYOR = "Yalnız EPUB, düz metin (.txt), Markdown (.md) ve Markdown paketi (.textpack, .zip) eklenebilir."
    const val DOSYA_COK_BUYUK = "Dosya 200 MB'tan büyük; eklenemez."
    /** Kota bilinmiyorsa (sunucuya sorulamadı); biliniyorsa [KOTA_DOLDU_SINIRLI] (`kotaDolduMetni`, A1 m6). */
    const val KOTA_DOLDU = "Kitap alanın doldu. Yer açmak için bir kitabı sil."
    /** %1: sunucunun bildirdiği kota ("5 GB", "2,5 GB", "500 MB"). */
    const val KOTA_DOLDU_SINIRLI = "Kitap alanın doldu (%1). Yer açmak için bir kitabı sil."
    const val YUKLEME_BOZULDU = "Dosya yüklenirken bozuldu; yeniden dene."
    const val YER_KALMADI = "Cihazda yer kalmadı; kitap indirilemedi."
    const val SUNUCUYA_ULASILAMADI = "Sunucuya ulaşılamadı; bağlantı gelince yeniden dene."
    const val DOSYA_HATASI = "%1: %2"
    const val SUNUCU_HATASI = "Sunucu bu isteği yerine getiremedi; biraz sonra yeniden dene."
    const val COK_FAZLA_YUKLEME = "Aynı anda çok fazla yükleme var. Biraz bekleyip yeniden dene."
    const val DOSYA_OKUNAMADI = "Dosya boş ya da okunamıyor; eklenemez."
    const val ESITLEME_GEREKLI = "Bunun için Ayarlar › Eşitleme'yi aç."
    const val DONUSTURULUYOR = "Dönüştürülüyor…"
    const val INDIRILIYOR_ONEK = "İndiriliyor · %"
    const val INDIRILECEK = "İndirilecek"
    const val DONUSTURULEMEDI = "Dönüştürülemedi"
    const val GUNCELLE = "Bu kitap için Okur'u güncelle"
    const val HENUZ_HAZIR_DEGIL = "Kitap henüz hazır değil."
    const val KITAP_SILINDI = "Bu kitap silindi."
    const val SILINMIS_KITAP = "Silinmiş kitap"
    const val SIL_BASLIK = "Kitabı sil"
    const val SIL_METNI = "Bu kitap bütün cihazlarından silinsin mi? Notların ve vurguların silinmez; kitabı yeniden eklersen geri gelir."
    const val SIL = "Sil"
    const val ASLINI_INDIR = "Aslını indir…"
    const val ASLI_KAYDEDILDI = "Kitabın aslı kaydedildi."
    const val UZERINE_YAZ_BASLIK = "Dosyanın üzerine yazılsın mı?"
    const val UZERINE_YAZ_METNI = "Bu klasörde “%1” adlı bir dosya zaten var. Üzerine yazarsan eskisi silinir."
    const val UZERINE_YAZ = "Üzerine yaz"
    const val KAYDET = "Kaydet"
    const val KITAP_DOSYALARI = "Kitaplar"
    const val DUZ_METIN = "Düz metin"
    const val KITAP_MENUSU = "Kitap menüsü"
    const val KITAP_MENUSU_IPUCU = "Kitap menüsü: Shift+F10 ya da Menü tuşu"
    const val KITAP_ALANI = "Kitap alanı: %1 MB / %2 GB"
    const val GERI_CEK = "Geri çek"
    const val ONAY_GERI_CEK = "Kitap ekleme onayını geri çek"
    const val ONAY_GERI_CEK_METNI = "Eklediğin kitaplar sunucudan ve cihazlarından silinir. Kendi ekleyip daha önce sildiklerin sunucudan yaklaşık 30 gün içinde silinir. Aynı dosyayı başkası da eklediyse onda kalır. Sunucu sahibinin eklediği PDF kitapları kitaplığında kalır. Notların ve vurguların kalır."
    const val RESIM_GOSTERILEMIYOR = "Resim gösterilemiyor"
    const val BAGLANTI_BASLIK = "Bağlantıyı aç"
    const val BAGLANTI_METNI = "Bu bağlantı tarayıcıda açılsın mı?"
    /** `mailto` adresinin onay sorusu (e-posta uygulaması açılır, tarayıcı değil). */
    const val BAGLANTI_METNI_EPOSTA = "Bu adres e-posta uygulamasında açılsın mı?"
    const val BAGLANTI_AC = "Aç"
    const val KITAP_GUNCELLENDI = "Kitap güncellendi; yeniden aç."
    const val RESMI_KAPAT = "Kapat"
    const val GRUP_RAF_BASLIGI = "Gruptan"
    const val GRUPLA_PAYLAS = "Grupla paylaş"
    const val PAYLASMAYI_BIRAK = "Paylaşmayı bırak"
    const val PAYLAS = "Paylaş"
    const val KITAPLIGIMA_EKLE = "Kitaplığıma ekle"
    const val GRUPTA_PAYLASIYORSUN = "Grupta paylaşıyorsun"
    const val PAYLASAN = "%1 paylaştı"
    const val PAYLASAN_ADSIZ = "Bir arkadaşın paylaştı"
    const val PAYLAS_METNI = "Bu kitap okuma grubundaki herkesin Gruptan rafında görünür; isteyen kendi kitaplığına ekler ve dosyanın aslını da indirebilir. Notların, vurguların ve nerede kaldığın paylaşılmaz. Yalnız paylaşma hakkın olan kitapları paylaş. Paylaşmayı sonradan bıraksan da kitap, eklemiş olan arkadaşlarında kalır."
    const val PAYLAS_GORUNUM = "Grupta şöyle görünecek: %1"
    const val PAYLAS_AD_ALANI = "Görünecek adın (isteğe bağlı)"
    const val PAYLAS_AD_IPUCU = "Yazdığın ad sunucuda açık durur ve gruptaki herkes görür. Boş bırakırsan \"Bir arkadaşın paylaştı\" yazar. Paylaşmayı bırakınca silinir."
    const val BIRAK_METNI = "Kitap Gruptan rafından kalkar ve yeni eklenemez. Daha önce ekleyen arkadaşlarında kalır."
    const val HALA_GRUPTA = "Bu kitabı başka bir arkadaşın da paylaşıyor; Gruptan rafında kalır."
    const val GRUPTAN_KALKMIS = "Bu kitap artık grupta paylaşılmıyor."
    const val PAYLASIM_YALNIZ_EKLEYEN = "Gruptan aldığın kitabı yalnız onu ekleyen arkadaşın paylaşabilir."
    /** 403 `paylasim_yalniz_sahip` (A4 m3): bayat menüden PDF paylaşma isteği. */
    const val PDF_PAYLASIM_YALNIZ_SAHIP = "PDF kitaplarını grupla yalnız sunucu sahibi paylaşabilir."
    const val SIL_PAYLASILAN_EK = "Bu kitabı grupla paylaşıyorsun; silersen Gruptan rafından da kalkar. Ekleyen arkadaşlarında kalır."
    const val PAYLASIM_ONAYSIZ = "Paylaşmak için kitap ekleme onayı gerekiyor."
    const val GRUPTAN_EKLENIYOR = "Ekleniyor…"
    const val PAYLASILDI = "Kitap grupla paylaşıldı."
    const val PAYLASIM_BIRAKILDI = "Kitabı artık paylaşmıyorsun."
    const val PDF_YALNIZ_SAHIP = "PDF'leri yalnız sunucu sahibi ekleyebilir. Sen EPUB, metin ve Markdown dosyası ekleyebilirsin."
    const val SIL_PDF_METNI = "Bu kitap bütün cihazlarından kalksın mı? Notların ve vurguların silinmez. Kitabı sana yeniden yalnız sunucu sahibi ekleyebilir."
    const val SUNUCU_DOLU = "Sunucuda yer kalmadı; sunucu sahibine haber ver."
    const val DONUSTURULUYOR_SAYFA = "Dönüştürülüyor · %1/%2 sayfa"
    const val DURAKLADI = "Çeviri durakladı; biten bölümler okunabilir"
    const val KONTROL_SAYISI = "%1 sayfa kontrol edilmeli"
    const val BOLUM_BEKLIYOR = "Bu bölüm dönüştürülüyor"
    /** A3-40: içindekilerde bekleyen (henüz dönüştürülmemiş) bölümün kısa işareti. */
    const val BOLUM_BEKLENIYOR_ISARETI = "Bekleniyor"
    const val SAYFA_KONTROL = "Bu sayfa aslıyla tam eşleşmedi"
    const val SAYFA_DENETLENEMEDI = "Bu sayfa aslıyla karşılaştırılamadı"
    const val ASLINI_GOSTER = "Aslını göster"
    const val SAYFA_GORUNTUSU_YOK = "Bu sayfanın görüntüsü alınamadı."
    const val PDF_TARANMIS = "Bu PDF taranmış; metin Claude'la okundu ve aslıyla otomatik karşılaştırılamadı"
    /** A3-45: taranmış PDF'in kartındaki kısa metin (tek satır); tam [PDF_TARANMIS] kartın erişilebilir açıklamasında. */
    const val PDF_TARANMIS_KART = "Taranmış: aslıyla karşılaştırılamadı"
    const val BILGI_DUZENLE = "Başlığı/yazarı düzenle"
    const val BASLIK_ALANI = "Başlık"
    const val YAZAR_ALANI = "Yazar"
    const val BILGI_IPUCU = "Boş bırakırsan dosyadaki bilgi kullanılır."
    const val INDIRILEMEDI = "Kitap bu cihaza indirilemedi."
    const val YENIDEN_DENE = "Yeniden dene"
    const val ONCEKI_SAYFA = "Önceki sayfa"
    const val SONRAKI_SAYFA = "Sonraki sayfa"
    /** Aslını göster sayacının erişilebilir adı ("Sayfa 97 / 312"; T14 düzeltme m5). */
    const val SAYFA_SAYACI = "Sayfa %1 / %2"
    const val YAKINLASTIR = "Yakınlaştır"
    const val UZAKLASTIR = "Uzaklaştır"
    /** Aslını göster'de sayfa görüntüsü beklenirken (yükleniyor göstergesinin erişilebilir adı). */
    const val SAYFA_YUKLENIYOR = "Sayfa yükleniyor"
    /** Açılamayan dış adresin nedeni (alıcı ya da ana makine belirsiz: sapma harfi, kodlu `#`/`@`, CR/LF, bozuk yüzde kodu). */
    const val BAGLANTI_ACILMAZ = "Bu adres gösterilenden başka bir yere gidebilir; güvenlik için açılmıyor. Adresi seçip kopyalayabilirsin."
    const val BAGLANTI_ACILAMADI = "Bağlantı açılamadı. Adresi seçip kopyalayabilirsin."
    const val RESIM = "Resim"
    const val NOT_TASLAK_SAKLANDI = "Not kaydedilmedi; taslağı bu cihazda saklandı."
    /** Kitap açılınca, bir kez: önceki sürümün (kitap ekleme k5) kaydedilmemiş not taslağı Defter'in başında (birleşme I-1). */
    const val KAYDEDILMEMIS_NOT = "Önceki sürümden kaydedilmemiş bir notun var; Defter'in başında duruyor."
    /** Defter'in başındaki eski sürüm taslağı kartının başlığı ve açıklaması. */
    const val ESKI_TASLAK_BASLIGI = "Önceki sürümden kalan not"
    const val ESKI_TASLAK_ACIKLAMASI = "Kaydedilememişti. Kopyalayıp Defter'e yazabilirsin; işin bitince at."
    /** Taslakla açılan not düzenleyicisinde taslağı silen düğme. */
    const val TASLAGI_AT = "Taslağı at"
    /** "Taslağı at"tan sonra düzenleyicide (canlı bölge / ekran okuyucu duyurusu); yanında [GERI_AL]. */
    const val TASLAK_ATILDI = "Taslak atıldı."
    /** Atılan taslağı düzenleyiciye (ve taslak olarak yeniden) geri koyan düğme; düzenleyici kapanınca yok. */
    const val GERI_AL = "Geri al"
    /** Yazma kapısı kararı bekleyip belirmeyince (yeni paket o an okunamıyor) vurgu ya da yer imi yazılmadı. */
    const val KITAP_GUNCELLENIYOR_KAYDEDILMEDI = "Kitap şu an güncelleniyor; bu işlem kaydedilmedi. Biraz sonra yeniden dene."
    /** M12: eklenen kitap yokken kitaplığın ipucu. */
    const val KITAPLARIM_BOS = "“Kitap ekle” ile kendi EPUB, düz metin ve Markdown dosyalarını ya da bir web yazısının adresini ekleyebilirsin."
    /** M13: yüklenen kitap rafa düştü, kullanıcı başka yerde (`%1` dosya adı). */
    const val KITAP_EKLENDI = "Kitaplarım'a eklendi: %1"
    /** R22: boş raf ipucunun kapatma düğmesinin erişilebilir adı. */
    const val IPUCU_KAPAT = "İpucunu kapat"

    /** Bağlantıdan ekle (MD8): giriş ve aşamalar (tasarım eki §10). */
    const val BAGLANTIDAN_EKLE = "Bağlantıdan ekle"
    const val ADRES_ETIKETI = "Web yazısının adresi"
    const val ADRES_YER_TUTUCU = "https://…"
    const val AL = "Al"
    /** Android paylaş hedefinin etiketi (`strings.xml` `okura_ekle` ile aynı metin). */
    const val OKURA_EKLE = "Okur'a ekle"
    const val SAYFA_INDIRILIYOR = "Sayfa indiriliyor…"
    const val YAZI_AYIKLANIYOR = "Yazı ayıklanıyor…"
    /** `%1` = `k/n`. */
    const val RESIMLER_INDIRILIYOR = "Resimler indiriliyor (%1)…"
    const val EKLENIYOR_BILDIRIMI = "Yazı kitaplığına ekleniyor."

    /** Son düzenleme paneli (MD9). Var olan sabitle aynı metni taşıyan adlar onun eşidir (metin tek yerde). */
    const val DUZENLEME_BASLIK = "Eklemeden önce gözden geçir"
    const val BASLIK_ETIKETI = BASLIK_ALANI
    const val YAZAR_ETIKETI = YAZAR_ALANI
    const val ADSIZ_YAZI = "Adsız yazı"
    const val OKUMA_SURESI = "~%1 dk okuma"
    const val RESIM_SAYISI = "%1 resim"
    const val PARCAYI_DUZENLE = "Düzenle"
    const val PARCAYI_CIKAR = "Çıkar"
    const val CIKARILDI = "Çıkarıldı"
    const val GUNCELLENIYOR = "Güncelleniyor…"
    const val ONIZLEME_GUNCELLENEMEDI = "Önizleme güncellenemedi. Ekle'ye basınca yeniden denenir; olmazsa bu parçayı çıkarabilirsin."
    /** Ruling B33: Ekle'nin yeniden çizimi başarılı; yeni hâl gösterilir, eklemek için Ekle'ye yeniden basılır. */
    const val ONIZLEME_GUNCELLENDI = "Önizleme güncellendi; vurgulanan parçaya bir bak, sonra Ekle'ye yeniden bas."
    /** B33: yeniden çizimle değişen parçanın vurgu etiketi (ekran okuyucu adının da başına gelir). */
    const val PARCA_GUNCELLENDI = "Güncellendi, bir bak"
    const val RESIM_ALINAMADI = "Resim alınamadı"
    const val RESIMLER_ALINAMADI = "%1 resim alınamadı; yerlerinde açıklamaları kalacak."
    const val EKLE = "Ekle"
    const val DEGISIKLIKLER_ATILSIN_MI = "Yaptığın değişiklikler atılsın mı?"
    const val AT = "At"
    const val DUZENLEMEYE_DON = "Düzenlemeye dön"
    /** Parçaların ekran okuyucu adları (`TUR_TABLO`: `%1` sütun, `%2` satır). */
    const val TUR_PARAGRAF = "Paragraf"
    const val TUR_BASLIK = "Başlık, düzey %1"
    const val TUR_LISTE = "Liste, %1 madde"
    const val TUR_TABLO = "Tablo, %1 sütun, %2 satır"
    const val TUR_RESIM = RESIM
    const val TUR_ALINTI = "Alıntı"

    /** Bağlantıdan ekle hataları. */
    const val ADRES_GECERSIZ = "Bu bir web adresi değil. https:// ile başlayan bir adres yapıştır."
    const val ADRES_HTTPS_DEGIL = "Yalnız güvenli (https://) adresler açılabilir."
    const val ADRES_YEREL = "Bu adres yerel ağa ya da bu cihaza gidiyor; Okur onu açmaz."
    const val SAYFA_ULASILAMADI = "Sayfaya ulaşılamadı. Bağlantını ve adresi denetle."
    const val SAYFA_ZAMAN_ASIMI = "Sayfa zamanında yanıt vermedi; biraz sonra yeniden dene."
    const val SAYFA_BULUNAMADI = "Bu adreste bir sayfa yok."
    const val SAYFA_HTTP_HATASI = "Sayfa açılmadı; site bir hata döndürdü (%1)."
    const val SAYFA_GIRIS_GEREKLI = "Bu sayfa giriş istiyor ya da Okur'a kapalı. Yazıyı .md olarak kaydedip Dosya seç… ile ekleyebilirsin."
    const val YONLENDIRME_COK = "Sayfa çok fazla yönlendirme yaptı; açılamadı."
    const val SAYFA_COK_BUYUK = "Sayfa çok büyük (5 MB üstü); açılamadı."
    const val SAYFA_HTML_DEGIL = "Bu adres bir web sayfası değil. Dosyaysa indirip Dosya seç… ile ekle."
    const val SERTIFIKA_HATASI = "Sitenin güvenlik sertifikası doğrulanamadı; sayfa açılmadı."
    const val ONIZLEME_BOS = "Bu sayfada okunacak bir yazı bulunamadı. Sayfa yazısını betikle yüklüyor olabilir; yazıyı .md olarak kaydedip Dosya seç… ile ekleyebilirsin."
    const val YAZI_COK_UZUN = "Bu yazı tek seferde eklenemeyecek kadar uzun; bazı parçaları çıkar."
    const val ONIZLEME_HAZIRLANAMADI = "Yazı hazırlanamadı; biraz sonra yeniden dene."
    const val ONIZLEME_YOGUN = "Şu an çok istek var; biraz sonra yeniden dene."
    const val ONIZLEME_DESTEKLENMIYOR = "Sunucu bu özelliği henüz desteklemiyor; sunucu güncellenince açılır."
    const val PAYLASILAN_ADRES_YOK = "Paylaşılan metinde bir web adresi yok."
    const val ONCEKI_DUZENLEME_YARIDA = "Önceki düzenleme yarıda kaldı."

    /** Onay penceresinin paragrafları, sırayla. */
    fun onayParagraflari(): List<String> =
        listOf(ONAY_METNI_SAKLAMA, ONAY_METNI_PDF, ONAY_METNI_PAYLASMA, ONAY_METNI_GERI_CEKME)
}

private val YER_TUTUCU = Regex("%([1-9])")

/** `%1`, `%2`… yerlerini tek geçişte doldurur: değerin (dosya adının) içindeki `%2` yer tutucu sayılmaz. */
fun kitapMetni(sablon: String, vararg degerler: String): String =
    YER_TUTUCU.replace(sablon) { m -> degerler.getOrNull(m.groupValues[1].toInt() - 1) ?: m.value }

/** "Kitap alanı: 1.204 MB / 5 GB"; kullanım yukarı yuvarlanır (masaüstü `EsitlemeAyarlari.qml` ile aynı). */
fun kitapAlaniMetni(onay: OnayDurumu): String = kitapMetni(
    KitapMetinleri.KITAP_ALANI,
    String.format(Locale.forLanguageTag("tr-TR"), "%,d", (onay.kullanim.coerceAtLeast(0) + MB - 1) / MB),
    ((onay.kota.coerceAtLeast(0) + GB / 2) / GB).toString()
)

private const val MB = 1024L * 1024
private const val GB = 1024L * MB
