import QtQuick

// İlerleme çubuğu (tuvaldeki `iz` + `dolgu`): iz yuzey2, dolgu vurgu, ikisi de border-radius yaricap (CSS'teki
// gibi yüksekliğin yarısına sınırlanır → hap). Kalınlık kullanıldığı yerdeki gibi (4 / 6 / 8 px).
Item {
    id: cubuk
    property real deger: 0          // 0..1
    property real kalinlik: 4
    property string ad: "İlerleme"
    readonly property real sinirli: Math.max(0, Math.min(1, deger))

    implicitHeight: kalinlik
    implicitWidth: 200
    Accessible.role: Accessible.ProgressBar
    Accessible.name: ad

    Rectangle {
        anchors.fill: parent
        radius: Math.min(Tema.yaricap, height / 2)
        color: Tema.yuzey2
        antialiasing: true
    }
    Rectangle {
        width: parent.width * cubuk.sinirli
        height: parent.height
        radius: Math.min(Tema.yaricap, height / 2, width / 2)
        color: Tema.vurgu
        visible: width > 0
        antialiasing: true
    }
}
