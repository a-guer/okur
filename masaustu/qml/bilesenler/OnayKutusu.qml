import QtQuick
import QtQuick.Controls.Basic
import KelamOkur

// Tuvaldeki `<label><input type="checkbox" style="width 18px; height 18px; accent-color: vurgu">metin</label>`
// (14 px, aralık 10; Chrome görünümü): satır 24 px; kutu 18 px, solda 4 üstte 3 px pay (Chrome'un checkbox kenar
// payı 3 3 3 4), köşe 2 px. İşaretli: vurgu dolgu, vurguYazi onay çizgisi (Chrome koyu vurguda işareti koyu çizer).
// İşaretsiz: icYuzey dolgu, 1 px dahaSoluk kenar (palet rolleri; koyu temada da koyu).
// Yazı kutudan 3 + 10 px sonra başlar (x 35).
CheckBox {
    id: kutu

    property real punto: 14

    implicitHeight: 24
    implicitWidth: 35 + yazi.implicitWidth
    padding: 0
    spacing: 0
    focusPolicy: Qt.StrongFocus
    hoverEnabled: true
    Accessible.name: text

    indicator: Rectangle {
        x: 4
        y: 3
        width: 18
        height: 18
        radius: 2
        color: kutu.checked ? Tema.vurgu : Tema.icYuzey
        border.width: kutu.checked ? 0 : 1
        border.color: Tema.dahaSoluk
        antialiasing: true
        Simge {
            anchors.centerIn: parent
            visible: kutu.checked
            ad: "tamam"
            boyut: 15
            kalinlik: 4   // 15/24 × 4 = 2.5 px (Chrome'un onay çizgisi kalınlığı)
            renk: Tema.vurguYazi
        }
        Rectangle {   // klavye odağı
            anchors.fill: parent
            anchors.margins: -3
            radius: 4
            color: "transparent"
            border.width: 2
            border.color: Tema.vurgu
            visible: kutu.visualFocus
            antialiasing: true
        }
    }

    contentItem: Yazi {
        id: yazi
        leftPadding: 35
        text: kutu.text
        punto: kutu.punto
        verticalAlignment: Text.AlignVCenter
    }
}
