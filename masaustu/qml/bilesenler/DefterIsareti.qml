import QtQuick
import QtQuick.Controls.Basic
import KelamOkur

// Kitap metnindeki not işareti (📓, Görev 9, tasarım §5.2, P40): not noktasında (cümle sonu; renkli vurguda vurgunun sonu)
// dipnot hapı gibi küçük kutucuk. Yerini dizgi tutar (Dizgici NotYeri): son harfin hemen ardında (sağdan sola satırda
// solunda), altı taban çizgisinin 1 px üstünde, büyük harf hizasında; satır arasına kaçmaz, sonraki kelimeye binmez.
// Kutucuk dipnot hapının dili: okuma temasının yumuşak vurgusu zemin, köşe 5; içinde uygulamanın çizgi "defter" simgesi
// (üst çubuktaki Defter düğmesiyle aynı), 14–16 px, vurgu renginde. Üstüne gelince zemin vurgu rengine döner, simge kâğıt
// renginde (dipnot hapı gibi). Basma alanı kutucuğun kendisi (son harften başlar, sonraki kelimeye taşmaz: Lügat dokunuşu
// bozulmaz); dokunmatikte pay yalnız yukarı (satır arası) ve son harfe doğru, sonraki kelimeye hiç (P41a; sağdan sola
// satırda aynalı). Üstüne gelince notun ilk satırı ipucunda, satırın altında (üst satırı örtmez; geçici katman olarak alt
// satırı örtebilir). İpucu `ipucuAlani`nın (ipucuKabi koordinatında; okuma ekranında kâğıt) içinde kalır: yatayda 8 px
// kenarlara kıstırılır, altına sığmazsa satırın üstünde açılır (P41b; sayfa düğmelerine değmez). Basınca, Enter ya da
// Boşluk'la `acildi` (okuma ekranı Defter'i o notta açar, imleç notun sonunda). Ekran okuyucu adı "Not: <ilk satır>".
// `veri`: SayfaOgesi.notIsaretleri öğesi {anahtar, kutu, satirUst, satirAlt, metin, sagdanSola}.
AbstractButton {
    id: isaret
    objectName: "defterIsareti"

    property var veri: ({ anahtar: "", kutu: Qt.rect(0, 0, 20, 20), satirUst: 0, satirAlt: 20, metin: "" })
    property var palet: Tema.okuyucu
    property Item ipucuKabi: null
    property rect ipucuAlani: Qt.rect(0, 0, 0, 0)
    readonly property string anahtar: veri.anahtar
    // Vurgu notunun 📓'ü vurgunun renginde (Görev 9b, m9): kutucuk açık zemin, simge doygun kenar; üstüne gelince tersi.
    readonly property int yuva: veri.yuva === undefined ? -1 : veri.yuva
    readonly property color kenar: yuva >= 0 ? palet.vurguKenarlari[yuva] : palet.vurgu
    readonly property color zemin: yuva >= 0 ? palet.vurguZeminleri[yuva] : palet.yumusakVurgu
    readonly property string metin: veri.metin || ""
    signal acildi(string anahtar)

    readonly property real boyut: Math.max(14, Math.min(16, Math.round(veri.kutu.height * 0.7)))
    // Basma alanı dizginin ayırdığı yerin tamamı (kutucuk + iki yanındaki 2 px; üstte 3 px): en az 24 px, son harfe ve
    // sonraki kelimeye taşmaz.
    x: veri.kutu.x - 2
    y: veri.kutu.y - 3
    width: veri.kutu.width + 4
    height: veri.kutu.height + 4
    z: 2
    hoverEnabled: true
    focusPolicy: Qt.TabFocus
    Accessible.role: Accessible.Button
    Accessible.name: metin.length > 0 ? "Not: " + metin : "Yeni not"
    Accessible.description: "Defter'de aç"
    Keys.onReturnPressed: click()
    Keys.onEnterPressed: click()
    onClicked: acildi(anahtar)

    readonly property bool etkin: hovered || down || visualFocus
    background: Rectangle {
        objectName: "defterIsaretiKutusu"
        x: 2
        y: 3
        width: isaret.veri.kutu.width
        height: isaret.veri.kutu.height
        radius: 5
        color: isaret.etkin ? isaret.kenar : isaret.zemin
        antialiasing: true
        Behavior on color { ColorAnimation { duration: 100 } }
    }
    contentItem: Item {
        Simge {
            objectName: "defterIsaretiSimgesi"
            x: 2 + (isaret.veri.kutu.width - width) / 2   // kutucuğun ortası
            y: 3 + (isaret.veri.kutu.height - height) / 2
            ad: "defter"
            boyut: isaret.boyut
            kalinlik: 1.8
            renk: isaret.etkin ? isaret.palet.yuzey : isaret.kenar
        }
    }
    HoverHandler { cursorShape: Qt.PointingHandCursor }
    Item {   // dokunmatikte geniş pay: yukarı ve son harfe doğru; sonraki kelimeye taşmaz (sağdan solada aynalı)
        objectName: "defterIsaretiDokunma"
        readonly property real geri: 6
        x: isaret.veri.sagdanSola ? 0 : -geri
        y: -12
        width: parent.width + geri
        height: parent.height + 12
        TapHandler {
            acceptedDevices: PointerDevice.TouchScreen
            gesturePolicy: TapHandler.ReleaseWithinBounds
            onTapped: isaret.clicked()
        }
    }

    // İpucunun yeri (isaret koordinatı): ortalı, satırın 6 px altında; ipucuAlani verildiyse içinde (8 px pay), altına
    // sığmazsa satırın 6 px üstünde.
    function ipucuYeri(en, boy, gorunur) {
        const orta = Math.round((width - en) / 2)
        let ust = Math.round(veri.satirAlt - y + 6)
        const a = ipucuAlani
        if (!gorunur || !ipucuKabi || a.width <= 0 || a.height <= 0)
            return Qt.point(orta, ust)
        const p = mapFromItem(ipucuKabi, a.x, a.y)
        const pay = 8
        const sol = Math.max(p.x + pay, Math.min(orta, p.x + a.width - pay - en))
        if (ust + boy > p.y + a.height - pay)
            ust = Math.round(veri.satirUst - y - 6 - boy)
        return Qt.point(Math.round(sol), Math.max(Math.round(p.y + pay), ust))
    }

    ToolTip {
        id: ipucu
        objectName: "defterIsaretiIpucu"
        visible: isaret.hovered && !isaret.down
        delay: 450
        text: isaret.metin.length > 0 ? isaret.metin : "Yeni not"
        // Açılırken bir kez (visible bağımlılığı): ortalı, satırın altında; alana kıstırılmış.
        readonly property point yer: isaret.ipucuYeri(width, height, visible)
        x: yer.x
        y: yer.y
        margins: 12
        leftPadding: 12
        rightPadding: 12
        topPadding: 7
        bottomPadding: 7
        contentItem: Yazi {
            text: ipucu.text
            punto: 13
            color: isaret.palet.murekkep
            wrapMode: Text.Wrap
            maximumLineCount: 2
            elide: Text.ElideRight
            width: Math.min(implicitWidth, 320)
        }
        background: Rectangle {
            radius: Math.min(Tema.yaricap, 10)
            color: isaret.palet.yuzey
            border.width: Tema.kalin
            border.color: isaret.palet.cizgi
            antialiasing: true
            KartGolgesi {
                z: -1
                anchors.fill: parent
                yaricap: parent.radius
            }
        }
    }
}
