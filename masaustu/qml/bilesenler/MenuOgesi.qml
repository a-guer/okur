import QtQuick

// Üst çubuğun ana menü öğesi (tuvaldeki <nav> bağlantısı: 15 px, color inherit). Etkin (aria-current): kalın,
// altında 3 px boşlukla 2 px vurgu çizgisi (padding-bottom 3 + border-bottom 2); değilse üzerine gelince vurgu
// renginde, tık / Enter / Boşluk `secildi` yayar, klavye odağında çerçeve. Yükseklik Column'un kendisinden: etkin
// öğe çizgisiyle uzundur, satır üstten hizalanır (tuvalde nav align-items normal).
Item {
    id: oge

    property string metin
    property bool etkin: false
    signal secildi()

    implicitWidth: yazi.implicitWidth
    implicitHeight: etkin ? yazi.implicitHeight + 5 : yazi.implicitHeight
    activeFocusOnTab: !etkin
    Accessible.role: Accessible.MenuItem
    Accessible.name: metin
    Accessible.selected: etkin
    Accessible.onPressAction: if (!etkin) oge.secildi()
    Keys.onReturnPressed: if (!etkin) oge.secildi()
    Keys.onEnterPressed: if (!etkin) oge.secildi()
    Keys.onSpacePressed: if (!etkin) oge.secildi()

    Yazi {
        id: yazi
        text: oge.metin
        punto: 15
        agirlik: oge.etkin ? 700 : 400
        color: !oge.etkin && fare.containsMouse ? Tema.vurgu : Tema.ustYazi
    }
    Rectangle {
        visible: oge.etkin
        y: yazi.implicitHeight + 3
        width: yazi.width
        height: 2
        color: Tema.vurgu
    }
    MouseArea {
        id: fare
        anchors.fill: parent
        enabled: !oge.etkin
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: oge.secildi()
    }
    Rectangle {   // klavye odağı
        anchors.fill: parent
        anchors.margins: -3
        radius: 4
        color: "transparent"
        border.width: 2
        border.color: Tema.vurgu
        visible: oge.activeFocus
    }
}
