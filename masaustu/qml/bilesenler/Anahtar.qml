import QtQuick
import QtQuick.Controls.Basic
import KelamOkur

// Aç/kapa anahtarı (tuvalde yok; Android LiquidGlassSwitch'in yerine, tuvaldeki renklerle): 44 × 24 iz, açıkken
// vurgu dolgu, kapalıyken yuzey2 dolgu + kalin cizgi kenar; 18 px yuvarlak tutamak (açıkken vurguYazi, kapalıyken
// murekkep %70). Kendi kendine değişmez: `acik` dışarıdan bağlanır, basınca `istendi(!acik)` yayılır (ör. önce
// onay penceresi sorulur).
AbstractButton {
    id: anahtar

    property bool acik: false
    signal istendi(bool ac)

    implicitWidth: 44
    implicitHeight: 24
    padding: 0
    focusPolicy: Qt.StrongFocus
    hoverEnabled: true
    Accessible.role: Accessible.CheckBox
    Accessible.checkable: true
    Accessible.checked: acik
    onClicked: istendi(!acik)
    Keys.onSpacePressed: istendi(!acik)

    background: Rectangle {
        radius: height / 2
        color: anahtar.acik ? Tema.vurgu : Tema.yuzey2
        border.width: anahtar.acik ? 0 : Tema.kalin
        border.color: Tema.koyu ? Tema.cizgi : Qt.rgba(20 / 255, 32 / 255, 43 / 255, 0.28)
        antialiasing: true
        Behavior on color { ColorAnimation { duration: 120 } }
        Rectangle {
            objectName: "anahtarTutamagi"
            // Anahtarın kendi genişliği (kurulurken belli): izin boyu kurulumdan sonra verilir, ona bağlı konum açık
            // anahtarda tutamağı her açılışta soldan kaydırırdı (iz dolu, tutamak solda: belirsiz hâl).
            x: anahtar.acik ? anahtar.width - width - 3 : 3
            anchors.verticalCenter: parent.verticalCenter
            width: 18
            height: 18
            radius: 9
            color: anahtar.acik ? Tema.vurguYazi : Qt.rgba(Tema.murekkep.r, Tema.murekkep.g, Tema.murekkep.b, 0.7)
            antialiasing: true
            Behavior on x { NumberAnimation { duration: 120; easing.type: Easing.OutCubic } }
        }
        Rectangle {   // klavye odağı
            anchors.fill: parent
            anchors.margins: -3
            radius: height / 2
            color: "transparent"
            border.width: 2
            border.color: Tema.vurgu
            visible: anahtar.visualFocus
            antialiasing: true
        }
    }
    contentItem: Item {}
}
