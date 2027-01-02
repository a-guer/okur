import QtQuick
import QtQuick.Controls.Basic
import KelamOkur

// Kâğıdın sağındaki cam panelin ortak gövdesi (mana paneli, not paneli): 180 ms'de kayarak belirir, üstte başlık ve kapat
// düğmesi, altında kenarları solan kaydırılabilir içerik. Boş yerine basmak ve tekerlek alttaki sayfaya geçmez.
CamPanel {
    id: panel

    property bool acik: false
    property string kapatAdi: "panelKapat"
    property alias basligi: ust.data              // başlık öğeleri; genişlikleri baslikGenisligi'ni aşmaz
    readonly property real baslikGenisligi: ust.width - kapatDugmesi.width - 8
    readonly property alias kaydirma: kaydirma
    readonly property real ic: 20 + Tema.kalin
    property alias aralik: sutun.spacing
    default property alias govde: sutun.data
    signal kapatIstendi()

    opacity: acik ? 1 : 0
    visible: opacity > 0
    enabled: acik
    Behavior on opacity { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
    transform: Translate {
        x: panel.acik || Yardimci.hareketAzalt ? 0 : 24
        Behavior on x { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
    }
    Accessible.role: Accessible.Pane

    function kaydir(yon) {
        const enCok = Math.max(0, kaydirma.contentHeight - kaydirma.height)
        kaydirma.contentY = Math.max(0, Math.min(enCok, kaydirma.contentY + yon * 60))
    }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        onWheel: (olay) => olay.accepted = true
    }
    Item {
        id: ust
        x: panel.ic
        y: panel.ic
        width: panel.width - 2 * panel.ic
        height: Math.max(kapatDugmesi.height, childrenRect.height)
    }
    AbstractButton {
        id: kapatDugmesi
        objectName: panel.kapatAdi
        x: ust.x + ust.width - width
        y: ust.y + Math.round((Math.min(ust.height, 40) - height) / 2)
        width: 28
        height: 28
        hoverEnabled: true
        focusPolicy: Qt.TabFocus
        Accessible.name: "Kapat"
        onClicked: panel.kapatIstendi()
        background: Rectangle {
            radius: 14
            color: Qt.rgba(Tema.murekkep.r, Tema.murekkep.g, Tema.murekkep.b,
                           kapatDugmesi.down ? 0.12 : kapatDugmesi.hovered ? 0.06 : 0)
            border.width: kapatDugmesi.visualFocus ? 2 : 0
            border.color: Tema.vurgu
        }
        contentItem: Item {
            Simge {
                anchors.centerIn: parent
                ad: "kapat"
                boyut: 16
                renk: kapatDugmesi.hovered ? Tema.murekkep : Tema.soluk
            }
        }
    }

    KenarSolmasi { hedef: kaydirma }

    Flickable {
        id: kaydirma
        objectName: panel.kapatAdi + "Kaydirma"
        // Basılan satırların zemini yazı hizasından iki yana `tasma` kadar taşar, kırpılmaz.
        readonly property int tasma: 10
        x: panel.ic - tasma
        y: ust.y + ust.height + 14
        width: panel.width - 2 * x
        height: panel.height - panel.ic - y
        contentWidth: width
        contentHeight: sutun.height
        clip: true
        interactive: contentHeight > height
        boundsBehavior: Flickable.StopAtBounds
        ScrollIndicator.vertical: ScrollIndicator {
            parent: kaydirma.parent
            x: kaydirma.x + kaydirma.width - kaydirma.tasma + 6
            y: kaydirma.y
            height: kaydirma.height
            visible: size < 1
            contentItem: Rectangle {
                implicitWidth: 4
                radius: 2
                color: Tema.soluk
                opacity: 0.35
            }
        }
        Column {
            id: sutun
            x: kaydirma.tasma
            width: kaydirma.width - 2 * x
            spacing: 14
        }
    }
}
