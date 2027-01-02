import QtQuick
import QtQuick.Controls.Basic
import KelamOkur

// Eşitleme durumu satırı (Ayarlar › Anytype, Defter): DurumSimgesi (16 px; okuma ekranının üst çubuğundaki göstergeyle aynı
// simgeler, §7.11) + yazı. `durum`: AnytypeVekili.gosterge adları ("esitli" | "esitleniyor" | "cevrimdisi" | "bagliDegil" |
// "kurulmadi"; Lügat'ın kelime noktası ayrıca "bekliyor"). Yazı ayrıca verilir (`metin`); renkli simge tek başına anlam taşımaz.
Row {
    id: nokta
    objectName: "esitlemeNoktasi"

    property string durum: "kurulmadi"
    property string metin
    property string yaziAdi: "esitlemeNoktasiYazisi"
    property real punto: 16
    property int agirlik: 600
    property color yaziRengi: Tema.murekkep
    property alias simgeRengi: simge.solukRenk
    property bool simgeGorunur: true
    readonly property alias simgeOgesi: simge

    spacing: 10
    Accessible.role: Accessible.StaticText
    Accessible.name: metin

    DurumSimgesi {
        id: simge
        objectName: "esitlemeNoktasiSimgesi"
        anchors.verticalCenter: parent.verticalCenter
        visible: nokta.simgeGorunur
        durum: nokta.durum
    }
    Yazi {
        objectName: nokta.yaziAdi
        visible: nokta.metin.length > 0
        anchors.verticalCenter: parent.verticalCenter
        width: nokta.width > 0 ? Math.min(implicitWidth, nokta.width - x) : implicitWidth
        elide: Text.ElideRight
        text: nokta.metin
        punto: nokta.punto
        agirlik: nokta.agirlik
        color: nokta.yaziRengi
    }
}
