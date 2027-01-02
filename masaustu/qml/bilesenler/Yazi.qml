import QtQuick

// Arayüz ve gövde yazısı. Plus Jakarta Sans, Lora ve Literata değişken yazı tipidir; font.weight yalnız adlı
// örneklerden birini seçer ve 500/600 gibi ağırlıklarda güvenilir değildir (ölçüldü: 600 normal çıkıyor), bu yüzden
// ağırlık `wght` ekseniyle verilir; Literata'da optik boy `opsz` = piksel boyu (tarayıcıdaki
// font-optical-sizing: auto). Boyut `punto` (px), harf aralığı `harfAraligi` (em) ile verilir; font.* bunlardan
// türetilir (font'a doğrudan bağlamak bağlama döngüsü yapar). `baslik`: tuvaldeki baslikFont (700, -0.01em).
// Satır kutusu CSS'teki gibidir (tuvalle aynı dikey yerleşim):
//   - `satirAraligi` (CSS line-height katsayısı; 0 = normal). normal'de kutu Chrome'daki gibi yuvarlanmış yükselim +
//     yuvarlanmış iniş (Plus Jakarta 13 px → 16; Qt'nin kendi yüksekliği 17'ye yuvarlanıyordu);
//   - taban çizgisi kutunun içinde CSS yarım aralığıyla: (kutu − içerik) / 2 + yükselim;
//   - yükseklik satır sayısı × kutu.
// Qt'nin FixedHeight'ı ilk satırın taban çizgisini yazı tipinin yükseliminde bırakır, son satırı tam yazı
// yüksekliğinde tutar; fark üst/alt iç boşlukla (eksi olabilir) kapatılır (34 px × 1.1 → taban 32.2,
// 19 px × 1.15 × 5 satır → 109.2; devam panelindeki yazılar tuvalle ±0 px).
//
// Düz metin: Yazi sunucudan, eşitlemeden ve kullanıcıdan gelen metni (anlamlar, özetler, alıntılar, notlar, başlıklar)
// gösterir; AutoText etiketi yorumlar ve <img> uzak resim yükler (onay: yalnız sözlük sunucusuna gidilir).
Text {
    id: yazi
    textFormat: Text.PlainText
    property real punto: 16
    property real satirAraligi: 0
    property int agirlik: baslik ? Tema.baslikAgirlik : 400
    property real harfAraligi: baslik ? -0.01 : 0
    property bool govde: false
    property bool baslik: false

    color: Tema.murekkep
    font.family: govde ? Tema.govdeAilesi : Tema.arayuzAilesi
    font.pixelSize: punto
    font.weight: agirlik
    font.letterSpacing: harfAraligi * punto
    font.variableAxes: !govde ? { "wght": agirlik }
                              : Tema.govdeOptikBoy ? { "wght": agirlik, "opsz": Math.max(7, Math.min(72, punto)) }
                              : Tema.govdeEksenli ? { "wght": agirlik } : {}

    // Chrome yükselim/inişi yazı tipi birimlerinden ölçekleyip yuvarlar (1038/1000 × 13 = 13.49 → 13). Qt'nin
    // FontMetrics'i 1/64 px'e nicemlenir ve sürüme göre değişir (6.10: 13.48, 6.8: 13.50 → 14 olurdu); birimler
    // 1000 px'lik ölçüden alınır.
    readonly property real cssYukselim: Math.round(olcuBirim.ascent * punto / 1000)
    readonly property real cssInis: Math.round(olcuBirim.descent * punto / 1000)
    readonly property real cssIcerik: cssYukselim + cssInis
    readonly property real cssSatir: satirAraligi > 0 ? punto * satirAraligi : cssIcerik
    lineHeightMode: Text.FixedHeight
    lineHeight: cssSatir
    topPadding: (cssSatir - cssIcerik) / 2 + cssYukselim - olcu.ascent
    // Qt'nin FixedHeight içerik yüksekliği n × kutu + max(0, ⌈yazı yüksekliği⌉ − ⌈kutu⌉) (ölçüldü: Plus Jakarta ve
    // Literata, 10–40 px, normal/1.1/1.15/1.5/1.8, 1–12 satır; 930/930). Fazlalık alt boşlukla düşülür. Satır
    // sayısına bağlı değil: contentHeight'a bağlamak, yüksekliği sınırlı ve sonu kesilen yazıda döngü yapıyordu.
    bottomPadding: -Math.max(0, Math.ceil(olcu.height) - Math.ceil(cssSatir)) - topPadding

    FontMetrics {
        id: olcu
        font: yazi.font
    }
    FontMetrics {
        id: olcuBirim
        font.family: yazi.font.family
        font.pixelSize: 1000
    }
}
