import QtQuick
import QtQuick.Controls.Basic
import KelamOkur

// Kalıcı (modal) soru penceresi (tuvalde yok; tuvaldeki `panel` camı, başlık ve düğmeleriyle): pencerenin
// ortasında 480 px cam panel, iç boşluk 24; başlık 20 px baslikFont; içerik (varsayılan alan) 14 px metin;
// sağa dayalı düğmeler (`dugmeler`, ör. IkinciDugme `Vazgeç` + Dugme). Arkası koyulaşır; Esc ve dışarı basmak
// `kapatilabilir` iken kapatır (iş sürerken kapatılmasın diye false yapılır).
Popup {
    id: pencere

    property string baslik
    property bool kapatilabilir: true
    default property alias icerik: icerikKabi.data
    property alias dugmeler: dugmeSirasi.data
    // İçerik dışında panelin kapladığı yükseklik (iç boşluklar, başlık, düğmeler, aralar): uzun içerikli bir pencere
    // (HesapOnayPenceresi) içeriğinin bir kısmını kaydırırken sığacağı yüksekliği bununla hesaplar.
    readonly property real cerceveYuksekligi: topPadding + bottomPadding + pencereBasligi.height + dugmeSirasi.height
                                              + 2 * 20

    parent: Overlay.overlay
    x: parent ? Math.round((parent.width - width) / 2) : 0
    y: parent ? Math.round((parent.height - height) / 2) : 0
    width: Math.min(480, parent ? parent.width - 32 : 480)
    padding: 24 + Tema.kalin
    modal: true
    focus: true
    closePolicy: kapatilabilir ? Popup.CloseOnEscape | Popup.CloseOnPressOutside : Popup.NoAutoClose
    enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 120 } }
    exit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 100 } }
    Overlay.modal: Rectangle {
        color: Tema.koyu ? Qt.rgba(0, 0, 0, 0.45) : Qt.rgba(20 / 255, 32 / 255, 43 / 255, 0.22)
        Behavior on opacity { NumberAnimation { duration: 120 } }
    }

    background: CamPanel {}

    contentItem: Column {
        spacing: 20
        Accessible.role: Accessible.Dialog
        Accessible.name: pencere.baslik

        Yazi {
            id: pencereBasligi
            objectName: "pencereBasligi"
            width: parent.width
            text: pencere.baslik
            baslik: true
            punto: 20
            wrapMode: Text.Wrap
            Accessible.role: Accessible.Heading
        }

        Column {
            id: icerikKabi
            width: parent.width
            spacing: 12
        }

        Row {
            id: dugmeSirasi
            anchors.right: parent.right
            spacing: 10
            layoutDirection: Qt.LeftToRight
        }
    }
}
