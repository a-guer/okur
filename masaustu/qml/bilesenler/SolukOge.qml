import QtQuick

// Sonraki sürüme kalan öğe: tuvaldeki yerinde, opaklık 0.45; basınca (ya da odaktayken Boşluk/Enter) 2 sn
// `Sonraki sürümde` bildirimi. Boyut içerikten gelir: içerik öğeleri kendi genişlik/yüksekliğini verir
// (anchors.fill kullanmaz).
//
// İçerik `enabled: false` yapılmaz: Basic denetimleri devre dışıyken kendi solukluklarını ekler (ör. RoundButton
// arka planı 0.3, yazı rengi devre dışı paletten) ve öğe 0.45 yerine ~0.13 görünürdü. Girdi şöyle kesilir:
//   - fare: içeriğin üstündeki MouseArea bütün düğmeleri ve üstüne gelmeyi alır (içeriğe geçmez);
//   - klavye: içerikteki her öğe Tab zincirinden çıkarılır (focusPolicy NoFocus, activeFocusOnTab false);
//     odak SolukOge'nin kendisindedir;
//   - erişilebilirlik: içerik gizlenir; SolukOge bir düğmedir, adı `ad` ya da içerikteki ilk metin.
Item {
    id: soluk
    default property alias icerik: kap.data
    readonly property string ileti: "Sonraki sürümde"
    property string ad: ""
    property string icerikAdi: ""

    function bildir() { Bildirim.goster(ileti) }

    function etkisizlestir(oge) {
        for (let i = 0; i < oge.children.length; ++i) {
            const c = oge.children[i]
            if (c.focusPolicy !== undefined)
                c.focusPolicy = Qt.NoFocus
            c.activeFocusOnTab = false
            c.Accessible.ignored = true
            if (!icerikAdi && typeof c.text === "string" && c.text.length > 0)
                icerikAdi = c.text
            etkisizlestir(c)
        }
    }

    implicitWidth: kap.childrenRect.x + kap.childrenRect.width
    implicitHeight: kap.childrenRect.y + kap.childrenRect.height
    opacity: 0.45
    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: ad.length > 0 ? ad : icerikAdi
    Accessible.description: ileti
    Accessible.onPressAction: bildir()
    Keys.onSpacePressed: bildir()
    Keys.onReturnPressed: bildir()
    Keys.onEnterPressed: bildir()
    Component.onCompleted: etkisizlestir(kap)

    Item {
        id: kap
        width: soluk.width
        height: soluk.height
    }

    MouseArea {
        anchors.fill: parent
        z: 1
        hoverEnabled: true
        acceptedButtons: Qt.AllButtons
        cursorShape: Qt.PointingHandCursor
        onClicked: soluk.bildir()
    }

    Rectangle {   // klavye odağı
        anchors.fill: parent
        anchors.margins: -3
        radius: Tema.yaricap + 3
        color: "transparent"
        border.width: 2
        border.color: Tema.vurgu
        visible: soluk.activeFocus
        antialiasing: true
    }
}
