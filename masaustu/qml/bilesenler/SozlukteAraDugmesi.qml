import QtQuick
import QtQuick.Controls.Basic

// Okuma ekranının üst çubuğundaki sözlük düğmesi (büyüteç; Okur ve Okur Sunum): SozlukAramaKutusu'nu açar. Üstüne gelince adı
// ve tuşu yazar (DurumGostergesi ipucunun görünüşü).
IkinciDugme {
    id: dugme
    focusPolicy: Qt.TabFocus
    simge: "ara"
    Accessible.name: "Kelime ara ya da soru sor"

    ToolTip {
        id: ipucu
        objectName: "sozlukteAraIpucu"
        visible: dugme.hovered && !dugme.down
        delay: 500
        text: "Kelime ara ya da soru sor (Ctrl+K)"
        y: dugme.height + 8
        x: Math.round((dugme.width - width) / 2)
        margins: 12
        leftPadding: 12
        rightPadding: 12
        topPadding: 7
        bottomPadding: 8
        enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 120 } }
        exit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 90 } }
        contentItem: Yazi {
            text: ipucu.text
            punto: 13
            color: Tema.zemin
        }
        background: Rectangle {
            radius: Math.min(Tema.yaricap, 10)
            color: Tema.murekkep
        }
    }
}
