#pragma once

#include <QString>

namespace kelam::Kaynaklar {

// Uygulamanın kendi klasörlerinin ve ayar dosyasının adı: "kelam-okur". Okur Sunum main'in ilk satırında, tekillerden
// (Ayarlar, VeriVekili…) önce "okur-sunum" verir: verisi, önbelleği, ayarı ve tek süreç kilidi Okur'unkinden ayrılır.
// Ad değişince KELAM_VERI_DIZINI, KELAM_ONBELLEK_DIZINI ve KELAM_AYAR_DOSYASI okunmaz: Okur için konmuş bir değişken öbür
// uygulamayı Okur'un klasörüne yazdırmasın. Külliyatın yeri (herkulKoku) değişmez, ikisi aynı kitapları okur.
void uygulamaAdiAyarla(const QString& ad);
QString uygulamaAdi();
// Değişkenin değeri; ad değiştiyse boş.
QString uygulamaOrtami(const char* degisken);

// Külliyat kökü (corpus/ ve covers/ içerir). Sıra: KELAM_HERKUL ortam değişkeni →
// <uygulamaDizini>/../Resources/herkul (macOS paketi) → <uygulamaDizini>/../share/kelam-okur/herkul
// (Linux kurulumu) → KELAM_HERKUL_DIZINI (depodan çalışma; derlemenin özel varlık dizini: özel depoda
// KELAM_DEPO_KOKU/app/src/main/assets/herkul, açık depoda okur-varliklar/assets/herkul).
QString herkulKoku();

// Özel varlık paketi olmadan yapılan derleme (Ruling AÇIK-1: açık depo) külliyat taşımaz ve herkulKoku()'nda da bulunmaz:
// kütüphane boştur, hata değildir. Külliyatlı derlemede hep false: orada külliyatın yokluğu bozuk kurulumdur.
bool kulliyatsiz();

// Kullanıcı verisi: KELAM_VERI_DIZINI ya da <GenericDataLocation>/<uygulamaAdi>.
QString veriDizini();

// Kullanıcının indirilmiş Kitaplarım paketleri: veriDizini()/kitaplarim (<u-kimlik>/book.json + chunks/). Okur Sunum'da
// (ad değiştiyse) onbellekDizini()/kitaplarim: oradaki paketler grupla paylaşılan kitapların geçici kopyalarıdır.
QString kitaplarimKoku();

// Silinebilir önbellek (ör. arama dizini): KELAM_ONBELLEK_DIZINI ya da <GenericCacheLocation>/<uygulamaAdi>.
QString onbellekDizini();

// "Aslını göster" sayfa görüntülerinin kökü; veri dizinine bağlı (istemci dalgası m5): öntanımlı veri dizininde
// <önbellek>/kitap-sayfa, başka veri dizininde (KELAM_VERI_DIZINI: ikinci profil, koşut sınama süreçleri) o dizinin içinde
// <veri>/onbellek/kitap-sayfa. Ortak önbelleği paylaşanlar birbirinin görüntülerini süpürmez ya da hesap damgasıyla (.sahip)
// boşaltmaz; öntanımlının boşaltılması öbürlerine dokunmaz; veri dizini silinince görüntüleri de gider (birikmez).
QString sayfaGoruntusuKoku();

} // namespace kelam::Kaynaklar
