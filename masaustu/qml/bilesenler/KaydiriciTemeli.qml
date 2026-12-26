import QtQuick
import QtQuick.Controls.Basic
import KelamOkur

// Tuvaldeki <input type="range"> + accent-color: vurgu (Chrome görünümü ölçüldü, Task 8): 8 px iz (1 px kenar;
// yumusakVurgu dolgu, enSoluk kenar; palet rolleri), dolu kısım vurgu, 16 px vurgu tutamak; klavye odağında
// tutamağın çevresinde halka. SayfaKaydirici (çift sayfa) ve Ayarlar'ın kaydırıcıları bunu kullanır.
Slider {
    id: kaydirici

    implicitHeight: 16
    padding: 0

    background: Item {
        x: kaydirici.leftPadding
        y: kaydirici.topPadding + (kaydirici.availableHeight - height) / 2
        width: kaydirici.availableWidth
        height: 8
        Rectangle {
            anchors.fill: parent
            radius: 4
            color: Tema.yumusakVurgu
            border.width: 1
            border.color: Tema.enSoluk
        }
        Rectangle {
            width: kaydirici.handle.x - kaydirici.leftPadding + kaydirici.handle.width / 2
            height: parent.height
            radius: 4
            color: Tema.vurgu
        }
    }

    handle: Rectangle {
        x: kaydirici.leftPadding + kaydirici.visualPosition * (kaydirici.availableWidth - width)
        y: kaydirici.topPadding + (kaydirici.availableHeight - height) / 2
        width: 16
        height: 16
        radius: 8
        color: Tema.vurgu
        antialiasing: true
        Rectangle {   // klavye odağı
            anchors.fill: parent
            anchors.margins: -3
            radius: width / 2
            color: "transparent"
            border.width: 2
            border.color: Tema.vurgu
            opacity: 0.5
            visible: kaydirici.visualFocus
        }
    }
}
