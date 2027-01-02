import QtQuick
import QtQuick.Dialogs
import KelamOkur

// Bağlantı dosyası seçme penceresi ve içe aktarma (masaüstü 6). Ayarlar › Eşitleme'deki "Bağlantı dosyası" satırı ve
// BaglantiKarti (Bağlan ekranı, sözlük paneli) ortak kullanır. Seçilen dosya (süzgeç "Bağlantı dosyası (*.json)")
// VeriVekili.baglantiIceAktar'a verilir:
//  - hata dönerse `hata`ya yazılır; ev sahibi onu satırın altında Tema.hata ile gösterir (önceki bağlantı yerinde kalır);
//  - başarıda `iceAktarildi` yayılır ve "Bağlantı dosyası içe aktarıldı" bildirimi çıkar;
//  - kayıt sunucusu hesabın bağlandığından farklıysa (baglantiSunucuDegisti) `sunucuDegisti` true olur ve bildirim
//    "Sunucu değişti; hesabını yeniden bağlaman gerekecek" der (hesap silinmez).
// Sınamalar `eylemler`i (baglantiIceAktar'lı sahte nesne) verebilir.
FileDialog {
    id: pencere
    objectName: "baglantiDosyasiPenceresi"

    property var eylemler: VeriVekili
    property string hata
    property bool sunucuDegisti: false
    readonly property string sunucuDegistiMetni: "Sunucu değişti; hesabını yeniden bağlaman gerekecek"
    signal iceAktarildi()

    function iceAktar(adres) {
        hata = ""
        sunucuDegisti = false
        const sonuc = eylemler.baglantiIceAktar(adres)
        if (sonuc.length > 0) {
            hata = sonuc
            return
        }
        Bildirim.goster(sunucuDegisti ? sunucuDegistiMetni : "Bağlantı dosyası içe aktarıldı")
        iceAktarildi()
    }

    title: "Bağlantı dosyasını içe aktar"
    fileMode: FileDialog.OpenFile
    nameFilters: ["Bağlantı dosyası (*.json)"]
    acceptLabel: "İçe aktar"
    rejectLabel: "Vazgeç"
    onAccepted: iceAktar(selectedFile)

    // baglantiIceAktar dönmeden (aynı çağrıda) yayılır.
    readonly property Connections izleyici: Connections {
        target: pencere.eylemler
        ignoreUnknownSignals: true
        function onBaglantiSunucuDegisti() { pencere.sunucuDegisti = true }
    }
}
