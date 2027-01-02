import QtQuick
import QtQuick.Controls.Basic
import KelamOkur

// Defter'de not parçasının sonundaki minik işaret (P27): dipnot yıldızı gibi satırın üst yarısında durur, satırın yüksekliğini
// değiştirmez. Üstüne gelince kimin ne zaman yazdığı (`bilgi`) ipucunda; basınca, Enter'la ya da dokununca NotBilgisi
// balonunda. Parçanın önceki sürümü saklandıysa (`cakisma`) vurgu renginde katman simgesi olur. İpucunun yerini `ipucuYeri`
// (genişlik, yükseklik → işaretin koordinatında nokta) verir: Defter onu notun çerçevesinin dışına koyar, yazıyı örtmesin;
// verilmezse işaretin üstünde. Renkleri okuma paletinden (NotBilgisi balonuyla aynı aile).
AbstractButton {
    id: isaret
    objectName: "notIsareti"
    property var palet: Tema.okuyucu
    property string bilgi
    property bool cakisma: false
    readonly property string ipucu: cakisma ? bilgi + "\nÖnceki sürümü de var" : bilgi
    property var ipucuYeri: null

    // Fareyle küçük (satırın alt yarısı ve ötesi imleç koyar), parmakla geniş.
    width: 18
    height: 18
    hoverEnabled: true
    focusPolicy: Qt.TabFocus
    Accessible.role: Accessible.Button
    Accessible.name: "Not bilgisi, " + bilgi + (cakisma ? ", önceki sürümü var" : "")
    Keys.onReturnPressed: click()
    Keys.onEnterPressed: click()

    background: Rectangle {
        radius: 6
        color: isaret.hovered || isaret.down ? isaret.palet.yumusakVurgu : "transparent"
        border.width: isaret.visualFocus ? 2 : 0
        border.color: isaret.palet.vurgu
    }
    contentItem: Item {
        Simge {
            anchors.horizontalCenter: parent.horizontalCenter
            y: 3
            ad: isaret.cakisma ? "katman" : "yildiz"
            boyut: isaret.cakisma ? 12 : 10
            kalinlik: isaret.cakisma ? 2.2 : 2.8
            renk: isaret.cakisma || isaret.hovered || isaret.visualFocus ? isaret.palet.vurgu : isaret.palet.soluk
        }
    }
    HoverHandler { cursorShape: Qt.PointingHandCursor }
    Item {   // (TapHandler.margin düğmenin fare alanını da genişletir: ayrı öğe)
        anchors.fill: parent
        anchors.margins: -10
        TapHandler {
            acceptedDevices: PointerDevice.TouchScreen
            gesturePolicy: TapHandler.ReleaseWithinBounds
            onTapped: isaret.clicked()
        }
    }

    ToolTip {
        id: ipucuKutusu
        objectName: "notIsaretiIpucu"
        visible: isaret.hovered && !isaret.down && isaret.bilgi.length > 0
        delay: 400
        text: isaret.ipucu
        // Açılırken yerleşir (liste kaymış olabilir).
        property point yer: Qt.point((isaret.width - width) / 2, -height - 6)
        x: yer.x
        y: yer.y
        onAboutToShow: {
            const p = isaret.ipucuYeri ? isaret.ipucuYeri(width, height) : null
            yer = p ? p : Qt.point((isaret.width - width) / 2, -height - 6)
        }
        margins: 12
        leftPadding: 12
        rightPadding: 12
        topPadding: 7
        bottomPadding: 7
        contentItem: Yazi {
            text: ipucuKutusu.text
            punto: 13
            color: isaret.palet.murekkep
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
