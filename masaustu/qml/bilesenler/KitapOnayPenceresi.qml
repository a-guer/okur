import QtQuick
import QtQuick.Controls.Basic
import KelamOkur

// Kendi kitabını ekleme onayı (kitap ekleme Task 9): hesabın kitap onayı yoksa yükleme isteğinden önce
// (KitapVekili.onaySoruldu) açılır; o ana dek dosyanın adı dahil hiçbir bilgisi gitmemiştir. Kabul, bekleyen dosyaları
// yükletir; Vazgeç, Esc ve dışarı basmak kuyruğu boşaltır (sonraki eklemede yeniden sorulur). Görünüm öbür soru
// pencereleri gibi (IletiPenceresi). Bağlantıdan ekle de sorar (BaglantiVekili.onayGerekli, MD9): o zaman yanıt
// BaglantiVekili.onayYaniti'ne gider (Vazgeç/Esc akışı bitirir) ve baglantiYanitlandi yayılır (panel odağı geri alır).
IletiPenceresi {
    id: pencere
    objectName: "kitapOnayPenceresi"

    readonly property var metinler: KitapVekili.metinler
    property bool yanitlandi: false
    property bool baglanti: false   // soran Bağlantıdan ekle

    signal baglantiYanitlandi()

    function gonder(kabul) {
        if (baglanti) {
            BaglantiVekili.onayYaniti(kabul)
            baglantiYanitlandi()
        } else {
            KitapVekili.onayla(kabul)
        }
    }
    function yanitla(kabul) {
        yanitlandi = true
        gonder(kabul)
        close()
    }
    onAboutToShow: yanitlandi = false
    onClosed: if (!yanitlandi) gonder(false)

    Connections {
        target: KitapVekili
        function onOnaySoruldu() {
            pencere.baglanti = false
            pencere.open()
        }
    }
    Connections {
        target: BaglantiVekili
        function onOnayGerekli() {
            pencere.baglanti = true
            pencere.open()
        }
    }

    baslik: metinler.ONAY_BASLIK

    // Paragraf paragraf (KitapMetinleri::onayParagraflari; Android aynı sabitleri dizer).
    Column {
        id: onayMetni
        objectName: "kitapOnayMetni"
        width: parent.width
        spacing: 12
        Repeater {
            model: pencere.metinler.ONAY_PARAGRAFLARI
            Yazi {
                required property string modelData
                required property int index
                objectName: "kitapOnayParagrafi_" + index
                width: onayMetni.width
                text: modelData
                punto: 14
                satirAraligi: 1.5
                wrapMode: Text.Wrap
            }
        }
    }

    dugmeler: [
        IkinciDugme {
            objectName: "kitapOnayVazgecDugmesi"
            text: pencere.metinler.VAZGEC
            punto: 14
            onClicked: pencere.yanitla(false)
        },
        Dugme {
            objectName: "kitapOnayKabulDugmesi"
            text: pencere.metinler.ONAY_KABUL
            punto: 14
            onClicked: pencere.yanitla(true)
        }
    ]
}
