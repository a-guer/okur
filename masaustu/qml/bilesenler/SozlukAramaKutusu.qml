import QtQuick
import QtQuick.Controls.Basic
import KelamOkur

// Sözlük kutusu (okuma ekranında ve Kütüphane'de Ctrl+K; tasarım 2027-01-01 §2, 2027-01-02): kelime yazınca altında o harflerle
// başlayan maddeler, soru yazınca cevabın yazılı olduğu yerler. ↓ ↑ seçer, Esc kapatır, "Sor" her zaman sorar. Enter seçileni açar;
// seçim yokken yazı soruya benziyorsa ya da öyle başlayan madde yoksa sorar ("Sor" dolgulu görünür), değilse ilk öneriyi açar.
// Öneriler gelmeden basılan Enter onları, "Sor" bilinmeden basılan sunucunun soru cevaplayıp cevaplamadığını bekler; sözlüğe
// ulaşılamadıysa yeniden arar.
//
// Öneri seçilince kutu kapanır ve maddeyi ekran açar (`secildi`; saymak onun işi). Cevap gelince ilk yer kendiliğinden açılır
// (`yerSecildi`: BuyukPencere.ac'ın hedefi; sayılmaz), kutu altında soru ve yerlerle durur; madde kapanınca ekran odaklan() der.
// Kapanınca yazılan silinir, süren soru bırakılır: geç gelen cevap hiçbir şey açmaz.
Popup {
    id: kutu
    objectName: "sozlukAramaKutusu"

    signal secildi(string site, string maddeId)
    signal yerSecildi(var yer)
    readonly property alias arama: aramaci
    readonly property alias soru: sorucu
    readonly property string soruDurumu: sorucu.soruDurumu
    readonly property bool sorulu: soruDurumu !== "bos"   // önerilerin yerinde sorunun durumu ve cevabı
    readonly property int satirSayisi: sorulu ? yerler.count : oneriler.sayi
    property int secili: -1
    property bool acilacak: false   // Enter'a basıldı, öneriler ya da "Sor"un yoklaması bekleniyor
    readonly property bool aranmaz: uzunSorulur()

    function ac() {
        if (!opened)
            open()
    }
    function odaklan() { alan.forceActiveFocus() }
    function satir(i) { return sorulu ? yerler.itemAt(i) : oneriler.satir(i) }
    function sec(i) {
        secili = Math.max(-1, Math.min(satirSayisi - 1, i))
        const s = secili >= 0 ? satir(secili) : null
        if (!s) {
            kaydirma.contentY = 0
            return
        }
        const y = s.mapToItem(kaydirma.contentItem, 0, 0).y
        if (y < kaydirma.contentY)
            kaydirma.contentY = y
        else if (y + s.height > kaydirma.contentY + kaydirma.height)
            kaydirma.contentY = y + s.height - kaydirma.height
    }
    function gir() {
        if (secili >= 0)
            sorulu ? sorucu.yerSec(secili) : oneriler.ac(secili)
        else if (sorucu.enterSorar)
            sor()
        else if (sorulu)
            sorucu.yerSec(sorucu.yerSirasi)
        else if (aramaci.durum === "araniyor")
            acilacak = true
        else if (oneriler.sayi > 0)
            oneriler.ac(0)
        else if (aramaci.durum === "yok") {
            acilacak = true
            SozlukVekili.tdvSorVarMi(true)
            bekleyeniBitir()
        } else if (aramaci.durum === "hata" && !SozlukVekili.agKapali && !SozlukVekili.onayBekliyor) {
            acilacak = true
            aramaci.yenidenDene()
        }
    }
    // Bekleyen Enter: kararı verecek cevaplar geldiyse gir()in yapacağını yapar.
    function bekleyeniBitir() {
        if (!acilacak)
            return
        if (sorucu.sorVar && (sorucu.soruSozlu || aramaci.durum === "yok")) {
            sor()
        } else if (aramaci.durum === "hazir") {
            acilacak = false
            oneriler.ac(0)
        } else if (aramaci.durum !== "araniyor" && !SozlukVekili.saglikSoruluyor) {
            acilacak = false
        }
    }
    // "Sor" varken başlık olamayacak kadar uzun yazı aranmaz.
    function uzunSorulur() {
        return SozlukVekili.tdvSorGenelVar && !SozlukVekili.agKapali && !SozlukVekili.onayBekliyor && alan.metin.trim().length > 64
    }
    function sor() {
        secili = -1
        acilacak = false
        sorucu.sor()
        odaklan()
    }

    parent: Overlay.overlay
    x: parent ? Math.round((parent.width - width) / 2) : 0
    y: parent ? Math.round(Math.max(24, parent.height * 0.14)) : 0
    width: Math.min(640, parent ? parent.width - 32 : 640)
    height: Math.min(implicitHeight, parent ? parent.height - y - 24 : implicitHeight)
    padding: 12 + Tema.kalin
    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 120 } }
    exit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 100 } }
    Overlay.modal: Rectangle {
        color: Tema.koyu ? Qt.rgba(0, 0, 0, 0.45) : Qt.rgba(0.08, 0.13, 0.17, 0.22)
    }
    background: CamPanel {}
    onAboutToShow: {
        alan.metin = ""
        secili = -1
        acilacak = false
        SozlukVekili.tdvSorVarMi(true)
    }
    onOpened: if (!sorulu) odaklan()   // açılırken sorulup cevaplandıysa tuşlar açılan maddenindir
    onAboutToHide: {
        acilacak = false
        sorucu.vazgec()
    }
    onClosed: alan.metin = ""
    // Aranmaya başlayan uzun yazı, "Sor" sonradan gelse de aranmış kalır: kayıtsız kipte aramanın hatası "Sor"u düşürür, önündeki
    // sağlık isteği geri getirir; her gelişte bırakılsaydı arama durmadan baştan başlardı.
    onAranmazChanged: if (!aranmaz) aramaci.metin = alan.metin
    // Sonuç ekran okuyucuya kendiliğinden okunur.
    onSoruDurumuChanged: {
        secili = -1
        kaydirma.contentY = 0
        if (soruDurumu !== "bos" && visible)
            alan.Accessible.announce(sorucu.ileti)
    }

    SozlukAramasi {
        id: aramaci
        onDegisti: {
            if (durum === "araniyor")
                return
            // Kutu açılırken sunucuya ulaşılamadıysa "Sor" her aramanın ardından yeniden yoklanır (bilinince sorulmaz).
            if (durum !== "bos")
                SozlukVekili.tdvSorVarMi(true)
            if (!kutu.sorulu)
                kutu.sec(-1)
            kutu.bekleyeniBitir()
        }
    }
    Connections {
        target: SozlukVekili
        function onTdvSorVarDegisti() { kutu.bekleyeniBitir() }
        function onSaglikSoruluyorDegisti() { kutu.bekleyeniBitir() }
    }
    SoruDenetleyici {
        id: sorucu
        genel: true
        metin: alan.metin
        oneriYok: aramaci.durum === "yok"
        onBaskaMaddeAc: (yer) => kutu.yerSecildi(yer)
    }

    contentItem: Column {
        spacing: 0
        Accessible.role: Accessible.Dialog
        Accessible.name: alan.yerTutucu

        Item {
            width: parent.width
            height: alan.height
            AramaAlani {
                id: alan
                objectName: "sozlukAramaAlani"
                width: parent.width
                vurgulu: true
                sagPay: silDugmesi.width + (sorDugmesi.visible ? sorDugmesi.width + 12 : 0)
                enUzun: 300   // sunucunun soru sınırı
                yerTutucu: sorucu.sorVar ? "Kelime ara ya da soru sor" : "Sözlükte ara"
                focus: true
                onMetinChanged: {
                    kutu.secili = -1
                    kutu.acilacak = false
                    aramaci.metin = kutu.uzunSorulur() ? "" : metin
                }
                onKabul: kutu.gir()
                Keys.onDownPressed: kutu.sec(kutu.secili + 1)
                Keys.onUpPressed: kutu.sec(kutu.secili - 1)
            }
            DugmeTemeli {
                id: sorDugmesi
                objectName: "kutuSorDugmesi"
                anchors.right: silDugmesi.left
                anchors.rightMargin: 4
                anchors.verticalCenter: parent.verticalCenter
                visible: sorucu.sorVar
                birincil: sorucu.enterSorar && kutu.secili < 0   // Enter soracak
                kapali: !sorucu.araniyor || kutu.soruDurumu === "soruluyor"
                text: "Sor"
                yukseklik: 38
                yatayBosluk: 18
                punto: 14
                agirlik: 600
                focusPolicy: Qt.TabFocus
                Keys.onReturnPressed: click()
                Keys.onEnterPressed: click()
                onClicked: kutu.sor()
            }
            AbstractButton {
                id: silDugmesi
                objectName: "sozlukAramaKapat"
                anchors.right: parent.right
                anchors.rightMargin: 10
                anchors.verticalCenter: parent.verticalCenter
                width: 36
                height: 36
                hoverEnabled: true
                focusPolicy: Qt.TabFocus
                Accessible.name: "Kapat"
                onClicked: kutu.close()
                Keys.onReturnPressed: click()
                Keys.onEnterPressed: click()
                background: Rectangle {
                    radius: 18
                    color: Tema.murekkep
                    opacity: silDugmesi.down ? 0.12 : silDugmesi.hovered || silDugmesi.visualFocus ? 0.06 : 0
                }
                contentItem: Item {
                    Simge {
                        anchors.centerIn: parent
                        ad: "kapat"
                        boyut: 16
                        renk: silDugmesi.hovered ? Tema.murekkep : Tema.soluk
                    }
                }
            }
        }
        Item {
            width: 1
            height: 8
            visible: kaydirma.height > 0
        }
        Flickable {
            id: kaydirma
            objectName: "sozlukAramaKaydirma"
            width: parent.width
            height: Math.min(contentHeight, kutu.parent ? kutu.parent.height - kutu.y - 24 - alan.height - 8 - 2 * kutu.padding : contentHeight)
            contentWidth: width
            contentHeight: kutu.sorulu ? cevap.height : oneriler.height
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {
                policy: ScrollBar.AsNeeded
            }
            SozlukOnerileri {
                id: oneriler
                width: parent.width
                visible: !kutu.sorulu
                arama: aramaci
                secili: kutu.sorulu ? -1 : kutu.secili
                sessiz: sorucu.sorVar && sorucu.soruSozlu   // soru yazılırken "madde yok" denmez
                onSecildi: (site, maddeId) => {
                    kutu.close()
                    kutu.secildi(site, maddeId)
                }
                onUstundenCikildi: alan.forceActiveFocus()
            }
            // Sorunun durumu, iletisi ve cevabın yerleri.
            Column {
                id: cevap
                width: parent.width
                visible: kutu.sorulu
                topPadding: 4
                bottomPadding: 4
                IlerlemeCizgisi {
                    objectName: "kutuIlerlemesi"
                    x: 6
                    width: parent.width - 12
                    visible: kutu.soruDurumu === "soruluyor"
                }
                Item {
                    width: parent.width
                    height: Math.max(ileti.height, soruEylemi.visible ? soruEylemi.height : 0) + 20
                    Yazi {
                        id: ileti
                        objectName: "kutuSoruIletisi"
                        x: 18
                        anchors.verticalCenter: parent.verticalCenter
                        width: parent.width - 36 - (soruEylemi.visible ? soruEylemi.width + 12 : 0)
                        text: sorucu.ileti
                        wrapMode: Text.Wrap
                        punto: 15
                        satirAraligi: 1.4
                        agirlik: kutu.soruDurumu === "baska" ? 600 : 400
                        color: kutu.soruDurumu === "baska" || kutu.soruDurumu === "hata" ? Tema.murekkep : Tema.soluk
                        Accessible.role: Accessible.AlertMessage
                        Accessible.name: text
                    }
                    IkinciDugme {
                        id: soruEylemi
                        objectName: "kutuSoruEylemi"
                        anchors.right: parent.right
                        anchors.rightMargin: 6
                        anchors.verticalCenter: parent.verticalCenter
                        visible: kutu.soruDurumu === "soruluyor" || kutu.soruDurumu === "hata"
                        yukseklik: 34
                        focusPolicy: Qt.TabFocus
                        text: kutu.soruDurumu === "hata" ? "Yeniden dene" : "Vazgeç"
                        Keys.onReturnPressed: click()
                        Keys.onEnterPressed: click()
                        onClicked: {
                            if (kutu.soruDurumu === "hata") {
                                kutu.sor()
                            } else {
                                sorucu.vazgec()
                                kutu.odaklan()
                            }
                        }
                    }
                }
                Repeater {
                    id: yerler
                    model: kutu.sorulu ? sorucu.yerler : []
                    CevapYeri {}
                }
            }
        }
    }

    // Cevabın bir yeri: maddesi ve altında ansiklopediden kesilmiş cümlesi, olduğu gibi.
    component CevapYeri: AbstractButton {
        id: yer
        required property var modelData
        required property int index
        readonly property bool secili: index === kutu.secili
        objectName: "cevapYeri" + index
        width: kaydirma.width
        implicitHeight: yazilar.height + 24
        hoverEnabled: true
        focusPolicy: Qt.TabFocus
        Accessible.role: Accessible.ListItem
        Accessible.name: modelData.yazi + ". " + modelData.alinti
        Accessible.selected: secili
        onClicked: sorucu.yerSec(index)
        Keys.onReturnPressed: click()
        Keys.onEnterPressed: click()
        background: Item {
            Rectangle {
                anchors.fill: parent
                radius: 12
                color: yer.secili ? Tema.boya : Tema.murekkep
                opacity: yer.secili ? 1 : yer.down ? 0.08 : yer.hovered ? 0.04 : 0
            }
            Rectangle {   // klavye odağı
                anchors.fill: parent
                anchors.margins: 2
                radius: 10
                color: "transparent"
                border.width: 2
                border.color: Tema.vurgu
                visible: yer.visualFocus
            }
        }
        contentItem: Item {
            Column {
                id: yazilar
                x: 18
                y: 12
                width: parent.width - 36
                spacing: 5
                Yazi {
                    objectName: "cevapMaddesi"
                    width: parent.width
                    text: yer.modelData.yazi
                    punto: 14
                    agirlik: 700
                    elide: Text.ElideRight
                    color: yer.secili ? Tema.murekkep : Tema.vurgu
                }
                Yazi {
                    objectName: "cevapAlintisi"
                    width: parent.width
                    text: yer.modelData.alinti
                    govde: true
                    punto: 16
                    satirAraligi: 1.5
                    wrapMode: Text.Wrap
                    maximumLineCount: 3
                    elide: Text.ElideRight
                }
            }
        }
    }
}
