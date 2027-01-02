import QtQuick
import QtQuick.Controls.Basic
import KelamOkur

// Bir kerelik sözlük bildirimi (Main.qml): sözlükten giden bilgiler değişince (ya da sözlüksüz sürümle bağlanmış kurulumda) paylaşım onayının güncel sözlük maddesi gösterilir (SozlukVekili.onayBekliyor; o sürece sözlük sunucusuna hiçbir
// istek gitmez). "Tamam" sözlüğü açar, "Sözlüğü kapalı tut" ağı kapalı tutar; ikisi de bildirimi bir daha göstermez.
// Görünüm öbür soru pencereleri gibi (IletiPenceresi: cam panel, iki temada). Esc ve dışarı basmak kapatmaz: seçim
// yapılmalı.
IletiPenceresi {
    id: pencere
    objectName: "sozlukOnayPenceresi"

    // Main.qml: kapı "uygulama" iken (Bağlan ekranında değil).
    property bool etkin: true
    // Sınamalar bağlı hesap kurmadan açabilsin diye ayrı özellik; varsayılan SozlukVekili'den.
    property bool bekliyor: SozlukVekili.onayBekliyor
    readonly property bool gerekli: etkin && bekliyor
    readonly property var metinler: SozlukVekili.onayMetinleri

    function uygula() {
        if (gerekli && !opened)
            open()
        else if (!gerekli && opened)
            close()
    }
    onGerekliChanged: uygula()
    Component.onCompleted: uygula()

    baslik: metinler.baslik
    kapatilabilir: false

    Yazi {
        objectName: "sozlukOnayGirisi"
        width: parent.width
        text: pencere.metinler.giris
        punto: 14
        satirAraligi: 1.5
        wrapMode: Text.Wrap
    }
    Yazi {
        objectName: "sozlukOnayMetni"
        width: parent.width
        text: pencere.metinler.metin
        punto: 14
        satirAraligi: 1.5
        wrapMode: Text.Wrap
        color: Tema.murekkep
    }

    dugmeler: [
        IkinciDugme {
            objectName: "sozlukKapaliTutDugmesi"
            text: pencere.metinler.kapaliTut
            punto: 14
            onClicked: {
                SozlukVekili.sozlukOnayi(false)
                pencere.close()
            }
        },
        Dugme {
            objectName: "sozlukTamamDugmesi"
            text: pencere.metinler.tamam
            punto: 14
            onClicked: {
                SozlukVekili.sozlukOnayi(true)
                pencere.close()
            }
        }
    ]
}
