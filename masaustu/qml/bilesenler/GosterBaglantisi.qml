import QtQuick
import QtQuick.Controls.Basic
import KelamOkur

// Defter'deki "Kitapta göster ↗" bağlantısı (bölüm, not ve yer imi satırları): 12 px vurgu rengi; üstüne gelince altı çizili.
// `gorunur` false iken saydamdır ve basılmaz (boş görünen yere basmak gezinmesin).
AbstractButton {
    id: dugme
    property var palet: Tema.okuyucu
    property bool gorunur: true

    opacity: gorunur ? 1 : 0
    enabled: gorunur
    Behavior on opacity { NumberAnimation { duration: 120 } }

    text: "Kitapta göster ↗"
    implicitWidth: yazi.implicitWidth
    implicitHeight: 24
    hoverEnabled: true
    focusPolicy: Qt.TabFocus
    Accessible.role: Accessible.Link
    Accessible.name: "Kitapta göster"
    Keys.onReturnPressed: click()
    Keys.onEnterPressed: click()
    contentItem: Yazi {
        id: yazi
        verticalAlignment: Text.AlignVCenter
        text: dugme.text
        punto: 12
        agirlik: 500
        color: dugme.palet.vurgu
        font.underline: dugme.hovered
    }
    background: Rectangle {
        x: -4
        width: dugme.width + 8
        radius: 6
        color: "transparent"
        border.width: dugme.visualFocus ? 2 : 0
        border.color: dugme.palet.vurgu
    }
    HoverHandler { cursorShape: Qt.PointingHandCursor }
}
