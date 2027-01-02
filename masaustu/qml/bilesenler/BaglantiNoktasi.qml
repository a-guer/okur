import QtQuick
import KelamOkur

// Sözlük sunucusuna bağlantı göstergesi (okuma ekranının üst çubuğu; tasarım §7.11'in simge dili, Anytype göstergesiyle
// yan yana tek biçim): yeşil tik / kırmızı ünlem + "Sözlük". baglanti = SozlukVekili.baglanti: 1 bağlı, 2 bağlı değil,
// 0 bilinmiyor (görünmez; Android BaglantiNabzi ilk cevaptan önce çizmez). Erişilebilir ad ve ipucu başlığı "Sözlük bağlı" /
// "Sözlük bağlı değil". Yalnız bilgi verir, basılmaz.
DurumGostergesi {
    id: nokta
    objectName: "baglantiNoktasi"

    property int baglanti: 0
    readonly property bool bagli: baglanti === 1

    visible: baglanti !== 0
    etiket: "Sözlük"
    durum: bagli ? "esitli" : "bagliDegil"
    baslik: bagli ? "Sözlük bağlı" : "Sözlük bağlı değil"
    aciklama: bagli ? "Bir kelimeye basınca anlamı açılır." : "Sözlüğe şu an ulaşılamıyor; bağlanınca kendiliğinden düzelir."
}
