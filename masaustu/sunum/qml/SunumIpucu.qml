import QtQuick
import QtQuick.Controls.Basic
import KelamOkur

// Üstüne gelince çıkan kısa açıklama (DurumGostergesi ipucunun görünüşü): koyu zeminde açık yazı, sahibinin ortasında.
ToolTip {
    id: ipucu
    property bool ustte: false   // sahibinin üstünde açılır
    y: ustte ? -height - 6 : parent.height + 8
    x: Math.round((parent.width - width) / 2)
    margins: 12
    leftPadding: 12
    rightPadding: 12
    topPadding: 7
    bottomPadding: 8
    enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 120 } }
    exit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 90 } }
    contentItem: Yazi {
        objectName: ipucu.objectName + "Metni"
        text: ipucu.text
        horizontalAlignment: Text.AlignHCenter
        punto: 13
        satirAraligi: 1.35
        color: Tema.zemin
    }
    background: Rectangle {
        radius: Math.min(Tema.yaricap, 10)
        color: Tema.murekkep
    }
}
