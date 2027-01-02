import QtQuick
import QtQuick.Controls.Basic
import KelamOkur

// Aynı yerdeki izlerden biri: renk, @isim, ne yaptığı ve notunun (yoksa sözün) ilk satırı. Basınca o iz açılır.
AbstractButton {
    id: satir
    property var iz: ({})
    property bool secili: false   // listede klavyenin durduğu satır
    readonly property string ne: ({ vurgu: "vurguladı", cizgi: "altını çizdi", not: "not aldı", bolum: "bölüme not aldı",
                                    kelime: "kelimeye baktı" })[iz.tur] || ""
    readonly property string ozet: iz.metin && iz.metin.trim().length > 0 ? Yardimci.notMetni(iz.metin).replace(/\s+/g, " ").trim()
                                                                         : iz.alinti || ""
    objectName: "izSatiri"
    height: icerik.height + 20
    hoverEnabled: true
    focusPolicy: Qt.TabFocus
    Accessible.name: [iz.etiket, ne, ozet].filter(s => s && s.length > 0).join(", ")
    Keys.onReturnPressed: clicked()
    Keys.onEnterPressed: clicked()
    background: Rectangle {
        radius: Math.min(Tema.yaricap, 10)
        color: Qt.rgba(Tema.murekkep.r, Tema.murekkep.g, Tema.murekkep.b,
                       satir.down ? 0.12 : satir.hovered || satir.secili ? 0.07 : 0)
        border.width: satir.visualFocus ? 2 : 0
        border.color: Tema.vurgu
        Behavior on color { ColorAnimation { duration: 100 } }
    }
    contentItem: Item {
        KisiBenegi {
            x: 10
            y: 10 + (ad.height - height) / 2
            yuva: satir.iz.yuva || 0
        }
        Column {
            id: icerik
            x: 32
            y: 10
            width: parent.width - x - 10
            spacing: 3
            Row {
                width: parent.width
                spacing: 8
                Yazi {
                    id: ad
                    objectName: "izAdi"
                    width: Math.min(implicitWidth, parent.width - neYaptigi.implicitWidth - 8)
                    text: satir.iz.etiket || ""
                    punto: 16
                    agirlik: 700
                    elide: Text.ElideRight
                    SunumIpucu {
                        objectName: "izAdiIpucu"
                        visible: ad.truncated && satir.hovered
                        delay: 400
                        text: ad.text
                    }
                }
                Yazi {
                    id: neYaptigi
                    anchors.baseline: ad.baseline
                    text: satir.ne
                    punto: 14
                    color: Tema.soluk
                }
            }
            Yazi {
                visible: text.length > 0
                width: parent.width
                text: satir.ozet
                punto: 15
                elide: Text.ElideRight
                color: Tema.soluk
            }
        }
    }
}
