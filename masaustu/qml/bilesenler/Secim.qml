import QtQuick
import QtQuick.Controls.Basic

// Açılır seçim (tuvaldeki `<select style="alan; height 44px; padding 0 12px">`): yuzey dolgu, kalin cizgi
// kenar, yaricap; 14 px, 400 ağırlık; sağda aşağı ok. <select> border-box'tır (44 px dış); tarayıcı metni
// iç boşluğa ek 4 px içeri alır (yazı 12 + 4 + kenar). Açılan liste cam panel.
ComboBox {
    id: secim

    property real yukseklik: 44

    implicitHeight: yukseklik
    implicitWidth: 240
    leftPadding: 12 + 4 + Tema.kalin
    rightPadding: 12 + 14 + 8
    font.family: Tema.arayuzAilesi
    font.pixelSize: 14

    contentItem: Yazi {
        text: secim.displayText
        punto: secim.font.pixelSize
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }

    indicator: Simge {
        x: secim.width - width - 12
        anchors.verticalCenter: parent.verticalCenter
        ad: "asagi"
        boyut: 14
        kalinlik: 2.6
    }

    background: Rectangle {
        radius: Tema.yaricap
        color: Tema.yuzey
        border.width: secim.visualFocus ? 2 : Tema.kalin
        border.color: secim.visualFocus ? Tema.vurgu : Tema.cizgi
        antialiasing: true
    }

    delegate: ItemDelegate {
        id: oge
        required property var modelData
        required property int index
        width: ListView.view ? ListView.view.width : secim.width
        height: 40
        highlighted: secim.highlightedIndex === index
        contentItem: Yazi {
            text: secim.textRole && typeof oge.modelData === "object" ? oge.modelData[secim.textRole] : oge.modelData
            punto: 14
            agirlik: secim.currentIndex === oge.index ? 700 : 400
            verticalAlignment: Text.AlignVCenter
        }
        background: Rectangle {
            radius: Tema.yaricap
            color: oge.highlighted ? Tema.boya : "transparent"
        }
    }

    popup: Popup {
        y: secim.height + 6
        width: secim.width
        padding: 6
        implicitHeight: contentItem.implicitHeight + 12
        contentItem: ListView {
            clip: true
            implicitHeight: contentHeight
            model: secim.popup.visible ? secim.delegateModel : null
            currentIndex: secim.highlightedIndex
        }
        background: CamPanel {}
    }
}
