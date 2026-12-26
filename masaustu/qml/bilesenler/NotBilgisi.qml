import QtQuick
import QtQuick.Controls.Basic
import KelamOkur

// Not işaretinin balonu (P27): notu yazan cihaz ve zamanı, notun bağlı olduğu söz, "Kitapta göster" ve saklanmışsa önceki
// sürümler. İşaretin altında (sığmazsa üstünde), `alan`ın eninde açılır; Esc, dışarı basmak ya da listenin kayması kapatır.
// Esc'de odak işarete döner. Açan önce `hazirla` ile içeriği kurar, `gerekenBoy`a göre yer açar (DefterPaneli listeyi
// kaydırır), sonra `ac` der. Sığmayan içerik kayar ve kesilen kenarı solar (KenarSolmasi).
Popup {
    id: balon
    objectName: "notBilgisi"

    property var palet: Tema.okuyucu
    property string bilgi      // "<cihaz> · <zaman>" ya da yalnız zaman
    property string soz
    property var hedef
    property var oncekiler: []
    property Item kaynak       // açan işaret

    signal kitaptaGoster(var hedef)

    // alan: balonun içinde kalacağı yer (ebeveyn koordinatında).
    function goster(isaret, satir, alan) {
        hazirla(satir, alan)
        ac(isaret, alan)
    }
    function hazirla(satir, alan) {
        sinir = alan   // en: satırlar bu ende kırılır
        bilgi = satir.isaretMetni
        soz = satir.soz
        hedef = satir.hedef
        oncekiler = satir.oncekiler
        yerlestir(icerik)
    }
    // Kapalı balonun dizicileri (Column) yerleşmez: önce içtekiler, sonra dıştakiler elle yerleştirilir ki `gerekenBoy`
    // açılmadan doğru ölçülsün.
    function yerlestir(oge) {
        for (let i = 0; i < oge.children.length; ++i)
            yerlestir(oge.children[i])
        if (typeof oge.forceLayout === "function")
            oge.forceLayout()
    }
    // Balonun bütün içeriği için gereken boy (en çok ENCOK_BOY'luk kısmı görünür, kalanı kayar).
    readonly property real encokBoy: 420
    function gerekenBoy() { return Math.min(icerik.height, encokBoy) + topPadding + bottomPadding }
    function ac(isaret, alan) {
        kaynak = isaret
        sinir = alan
        isaretUstu = isaret.mapToItem(parent, 0, 0).y
        isaretAlti = isaretUstu + isaret.height
        kaydirici.contentY = 0
        klavyeyle = isaret.activeFocus   // fareyle basmak işarete odak vermez
        open()
    }
    property bool klavyeyle: false
    onOpened: if (klavyeyle) klavyeOdagi(goster_)
    // Popup odağı kendi nedeniyle verir; neden sonradan düzeltilmezse odak halkası görünmez.
    function klavyeOdagi(oge) {
        oge.forceActiveFocus(Qt.TabFocusReason)
        oge.focusReason = Qt.TabFocusReason
    }

    // Balon notu örtmez: içeriği altta sığıyorsa altta, yoksa yeri çok olan yanda; oraya da sığmazsa içi kayar.
    property rect sinir
    property real isaretUstu
    property real isaretAlti
    readonly property real ustYer: isaretUstu - 4 - sinir.y
    readonly property real altYer: sinir.y + sinir.height - isaretAlti - 4
    readonly property bool altta: altYer + 1 >= icerik.height + topPadding + bottomPadding || altYer >= ustYer
    x: sinir.x
    width: sinir.width
    y: altta ? isaretAlti + 4 : isaretUstu - 4 - height
    readonly property int ayrac: bilgi.lastIndexOf(" · ")

    margins: 12
    padding: 16 + Tema.kalin
    modal: false
    focus: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    onClosed: {
        // Odağı işarete Popup döndürür; Qt 6.8 ApplicationWindow olmayan pencerede kökte bırakır.
        if (klavyeyle && kaynak && (kaynak.activeFocus || kaynak.Window.activeFocusItem === kaynak.Window.contentItem))
            klavyeOdagi(kaynak)
        kaynak = null
    }
    enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 120 } }
    exit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 100 } }

    background: Item {
        KartGolgesi {
            anchors.fill: parent
            yaricap: zemin.radius
        }
        Rectangle {
            id: zemin
            objectName: "notBilgisiZemini"
            anchors.fill: parent
            radius: 12
            color: balon.palet.yuzey
            border.width: Tema.kalin
            border.color: balon.palet.cizgi
            antialiasing: true
        }
    }

    contentItem: Item {
        implicitHeight: kaydirici.implicitHeight
        // Taşan içerik belli olsun: kesilen kenar solar (Defter listesindeki gibi).
        KenarSolmasi { hedef: kaydirici; pay: 24 }
        SekmeCiti { pencere: balon }
        Flickable {
            id: kaydirici
            width: parent.width
            height: parent.height
            implicitHeight: Math.max(0, Math.min(icerik.height, balon.encokBoy, (balon.altta ? balon.altYer : balon.ustYer) - balon.topPadding - balon.bottomPadding))
            contentHeight: icerik.height
            clip: contentHeight > height
            boundsBehavior: Flickable.StopAtBounds
            interactive: contentHeight > height
            ScrollIndicator.vertical: ScrollIndicator { visible: kaydirici.interactive }
            Accessible.role: Accessible.Dialog
            Accessible.name: "Not bilgisi, " + balon.bilgi

            Column {
                id: icerik
                // Balonun eninden: açılmadan önce de satırlar doğru kırılır, `gerekenBoy` doğru ölçülür (Popup içeriğinin
                // eni yalnız açılınca kurulur).
                width: Math.max(0, balon.sinir.width - balon.leftPadding - balon.rightPadding)
                spacing: 12
                Column {
                    width: parent.width
                    spacing: 2
                    Yazi {
                        objectName: "notBilgisiCihaz"
                        width: parent.width
                        visible: balon.ayrac >= 0
                        elide: Text.ElideRight
                        text: balon.bilgi.slice(0, Math.max(0, balon.ayrac))
                        punto: 14
                        agirlik: 600
                        color: balon.palet.murekkep
                    }
                    Yazi {
                        objectName: "notBilgisiZaman"
                        text: balon.ayrac >= 0 ? balon.bilgi.slice(balon.ayrac + 3) : balon.bilgi
                        punto: 13
                        color: balon.palet.soluk
                    }
                }
                NotAlintisi {
                    objectName: "notBilgisiSozu"
                    visible: balon.soz.length > 0
                    width: parent.width
                    palet: balon.palet
                    text: balon.soz
                    satirSayisi: 3
                }
                GosterBaglantisi {
                    id: goster_
                    objectName: "notBilgisiGoster"
                    palet: balon.palet
                    Accessible.description: "Notun yeri"
                    onClicked: {
                        const h = balon.hedef
                        balon.close()
                        balon.kitaptaGoster(h)
                    }
                }
                Repeater {
                    model: balon.oncekiler
                    Column {
                        id: surumKabi
                        required property var modelData
                        width: icerik.width
                        spacing: 12
                        Rectangle {
                            width: parent.width
                            height: Tema.kalin
                            color: balon.palet.yumusakCizgi
                        }
                        OncekiSurum {
                            width: parent.width
                            palet: balon.palet
                            baslik: surumKabi.modelData.baslik
                            metin: surumKabi.modelData.metin
                        }
                    }
                }
            }
        }
    }
}
