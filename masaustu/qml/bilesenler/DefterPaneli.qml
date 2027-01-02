import QtQuick
import QtQuick.Controls.Basic
import KelamOkur

// Defter paneli (Anytype Aşama 1 Task 8, tasarım §5.2): kitabın okundukça büyüyen kaydı. Okuma ekranı Lügat paneliyle aynı
// yere, aynı ölçülerle yerleştirir; Lügat açılınca onun altında bekler (solar, hâli korunur), Lügat kapanınca döner.
//   - başlık: defter simgesi, kitabın adı, kapat düğmesi; altında eşitleme durumu; onun altında yazılan notun sayfası
//     ("Not · s. 417") ve sağda "Bütün notlar" (Notlar ekranı);
//   - yer imleri, bölümler (kapalı başlar; açılınca kitap metni), "… okunmadı" satırları ve notlar (hep görünür). Sayfanın
//     notları tek çerçevede tek yazı gibi akar (P27); kimin ne zaman yazdığı parçanın sonundaki işarette (NotBilgisi balonu).
// Renkler kâğıdınki (`palet`: Aydınlık, Sepya, Karanlık). Metindeki anlamlı kelime Lügat'i, dipnot işareti dipnotu açar
// (sayfadaki pencere: numara başlıkta, gövde NotMetni; DefterModeli::dipnot).
// Klavye: Sekme ile gezilir, odaktaki satır görünür tutulur; Esc `escIstendi`: not için açılan paneli okuma
// ekranı kapatır, Defter düğmesiyle açılanda yalnız odağı okumaya verir.
CamPanel {
    id: panel
    objectName: "defterPaneli"

    required property bool acik
    property var palet: Tema.okuyucu
    property string kitap
    readonly property alias model: defter
    readonly property alias liste: liste
    readonly property bool odakta: kapsam.activeFocus
    readonly property bool kaydetmiyor: !AnytypeVekili.kaydediyor
    readonly property real ic: 20 + Tema.kalin

    signal kapatIstendi()
    signal odakBirakildi()
    signal escIstendi()
    signal kapanisSurer()   // kapatırken sorulan silme sorusu yanıtlandı (silmeyiSor)
    signal notlarIstendi()
    signal kitaptaGoster(int bolum, int ham, int uzunluk)
    signal kelime(var dokunus)
    signal dipnot(string html, rect yer, string numara)   // DipnotPenceresi.goster (NotMetni, sayfadakiyle aynı)
    // "Not al" taslağı kaydoldu (kaydedildi) ya da bırakıldı (okuma sayfasının geçici 📓'ü kalkar)
    signal taslakBitti(string anahtar, bool kaydedildi)

    dolgu: palet.yuzey
    kenarRengi: palet.cizgi

    opacity: acik ? 1 : 0
    visible: acik || opacity > 0   // açılır açılmaz odak alabilsin (solma daha başlamadı)
    enabled: acik
    Behavior on opacity { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
    transform: Translate {
        x: panel.acik ? 0 : 24
        Behavior on x { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
    }

    Accessible.role: Accessible.Pane
    Accessible.name: "Defter"

    // Boş taslak odak gidince bırakılır; pencere etkinliğini yitirince (Alt-Tab, başka uygulama) değil: kullanıcı dönünce
    // satır ve 📓 yerindedir, odak taslağa döner (düzeltme turu 1, Mi-1).
    property string donulecekTaslak: ""
    function taslagiBirak(anahtar) {
        if (Qt.application.state !== Qt.ApplicationActive || !panel.Window.active) {
            donulecekTaslak = anahtar
            return
        }
        defter.taslakBirak(anahtar)
    }
    Connections {
        target: panel.Window.window
        function onActiveChanged() {
            if (!panel.Window.active || panel.donulecekTaslak.length === 0)
                return
            const a = panel.donulecekTaslak
            panel.donulecekTaslak = ""
            if (panel.acik && defter.notaKay(a) >= 0)
                panel.notaGit(a)
        }
    }
    function bosalt() {
        beklemeyiBirak(false)
        defter.yazimlariBosalt()
        defter.taslaklariBirak()
    }
    // Panel kapatılırken yazısı bütünüyle silinmiş not varsa önce soru sorulur (dönen true: kapatma, yanıtı bekle). Yanıt
    // `kapanisSurer` ile kapanışı sürdürür; yeniden yazılırsa kapanış düşer. Satırı olmayan nota sorulamaz: eski hâli kalır.
    property bool kapanacak: false
    function silmeyiSor() {
        for (let a = defter.silmeBekleyen(); a.length > 0; a = defter.silmeBekleyen()) {
            const s = defter.notaKay(a)
            if (acik && s >= 0) {
                liste.positionViewAtIndex(s, ListView.Contain)
                liste.forceLayout()
                const oge = liste.itemAtIndex(s)
                if (oge && oge.silmeyiSor()) {
                    kapanacak = true
                    return true
                }
            }
            defter.notGeriAl(a)
        }
        return false
    }
    function soruSilindi(anahtar) {
        odakBirakildi()
        defter.notSil(anahtar)
        kapanisiSurdur()
    }
    function sorudanVazgecildi(anahtar, alan) {
        defter.notGeriAl(anahtar)
        if (!kapanisiSurdur())
            alan.odakla()
    }
    function kapanisiSurdur() {
        if (!kapanacak)
            return false
        kapanacak = false
        kapanisSurer()
        return true
    }
    function notYazildi(anahtar, metin) {
        if (metin.trim().length > 0)
            kapanacak = false
        defter.notYaz(anahtar, metin)
    }
    // Not al (Görev 9): taslak modele verilir (model hazır değilse hazır olunca); dönen satır (yeni taslak ya da aynı sayfanın
    // notunun sonu) gelince ona kayılır, imleç sonda. 📓'ten gelinen not da böyle beklenir (Defter yeni açılmış olabilir).
    property var bekleyenTaslak: null
    property string bekleyenTaslakAnahtari: ""
    property string bekleyenNot: ""
    readonly property bool bekliyor: bekleyenTaslak !== null || bekleyenNot.length > 0
    property int beklemeSuresi: 8000
    function notAl(taslak, anahtar) {
        beklemeyiBirak(true)
        bekleyenTaslak = taslak
        bekleyenTaslakAnahtari = anahtar || ""
        beklemeyeBasla()
    }
    function notaGitBekle(anahtar) {
        beklemeyiBirak(true)
        bekleyenNot = anahtar
        beklemeyeBasla()
    }
    // Odak hemen panele geçer: alan gelene kadar basılan tuşlar okumanın kısayollarına gitmez, tutucuda birikir ve alana geçer.
    function beklemeyeBasla() {
        notBeklemeSaati.restart()
        tutucuyaOdaklan()
        Qt.callLater(bekleyeniDene)
    }
    function tutucuyaOdaklan() { tutucu.forceActiveFocus() }
    // Beklenen not açılmadan vazgeçildi: taslak kurulmaz, okuma sayfasının geçici 📓'ü kalkar, tutulan yazı düşer.
    // soyle: kullanıcı kapatmadı; yazısı varsa nota geçmediği söylenir.
    function beklemeyiBirak(soyle) {
        // Pencere arkadayken etkin odak yoktur ama dönünce tutucunundur.
        const odaktaydi = tutucu.activeFocus || (tutucu.focus && kapsam.focus && !panel.Window.active)
        const taslak = bekleyenTaslak !== null ? bekleyenTaslakAnahtari : ""
        const yazildi = tutucu.text.trim().length > 0
        bekleyenTaslak = null
        bekleyenTaslakAnahtari = ""
        bekleyenNot = ""
        notBeklemeSaati.stop()
        tutucu.clear()
        if (taslak.length > 0)
            taslakBitti(taslak, false)
        if (soyle && yazildi)
            Bildirim.goster("Not açılamadı, yazdığın kaydedilmedi", 4000)
        if (odaktaydi)
            odakBirakildi()   // edilgin tutucuda kalan odak tuşları yutardı
    }
    function bekleyeniDene() {
        if (!acik || !bekliyor)
            return
        if (defter.hata.length > 0) {
            beklemeyiBirak(true)
            return
        }
        // Bitmemiş yazı (ölü tuş, giriş yöntemi) sürerken odak değişmez, harf bozulurdu; bitince yeniden denenir.
        if (tutucu.inputMethodComposing)
            return
        if (bekleyenTaslak !== null) {
            const a = defter.notAl(bekleyenTaslak)
            if (a.length === 0)
                return
            bekleyenTaslak = null
            // Aynı sayfanın notuna yönlendi: taslak açılmadı, okuma sayfasının geçici 📓'ü kalkar.
            if (bekleyenTaslakAnahtari.length > 0 && a !== bekleyenTaslakAnahtari)
                taslakBitti(bekleyenTaslakAnahtari, false)
            bekleyenNot = a
        }
        if (!notaGit(bekleyenNot) || tutucu.activeFocus)
            return   // satır daha kurulmadı
        bekleyenNot = ""
        notBeklemeSaati.stop()
        const yazi = tutucu.text, alan = Window.activeFocusItem
        tutucu.clear()
        if (yazi.length > 0 && alan && alan.objectName === "defterNotAlani" && !alan.readOnly)
            alan.insert(alan.cursorPosition, yazi)
    }
    // Gelmeyen satır (not o arada silindi) sonradan odağı çalmasın.
    Timer {
        id: notBeklemeSaati
        interval: panel.beklemeSuresi
        onTriggered: panel.beklemeyiBirak(true)
    }
    Connections {
        target: defter
        function onHazirDegisti() { Qt.callLater(panel.bekleyeniDene) }
        function onSatirlarDegisti() { Qt.callLater(panel.bekleyeniDene) }
        function onTaslakBitti(anahtar, kaydedildi) { panel.taslakBitti(anahtar, kaydedildi) }
    }
    // Odak kapsamından çıkar; yoksa ekrana verilen odak yine son yazılan alana dönerdi.
    function odagiBirak() { kapsam.focus = false }
    onAcikChanged: {
        if (acik && bekliyor)
            beklemeyeBasla()
        if (!acik) {
            notBilgisi.close()
            notYeri = ""
            kapanacak = false
            odagiBirak()
        }
    }
    // Notun satırına kayar ve alanına odaklanır (imleç `yer`de, verilmezse sonda); not Defter'de değilse false.
    function notaGit(anahtar, yer) {
        const s = defter.notaKay(anahtar)
        if (s < 0)
            return false
        liste.positionViewAtIndex(s, ListView.Contain)
        liste.forceLayout()
        const oge = liste.itemAtIndex(s)
        if (oge)
            oge.odakla(false, yer)
        return true
    }

    // Odaktaki yazının satırı: grubunun çerçevesi bütün parçalarıyla birlikte vurgulanır.
    readonly property Item odakSatiri: {
        for (let o = odakta ? Window.activeFocusItem : null; o && o !== panel; o = o.parent)
            if (o.grupSonu !== undefined)
                return o
        return null
    }
    // Yazılan notun sayfası: odak okumaya dönünce de kalır (panel açıkken hangi sayfanın notu olduğu görünür).
    property string notYeri: ""
    onOdakSatiriChanged: {
        if (odakSatiri && odakSatiri.notAnahtari.length > 0)
            notYeri = defter.notYeri(odakSatiri.notAnahtari)
    }
    // Balon işaretin altında açılır: notu ve panelin başlığını örtmesin (8c düzeltme turu 1, M6). Altta yer yoksa liste önce
    // gerektiği kadar kayar (işaret görünür kalarak); kayma bitince açılır (kayma açık balonu kapatır). Liste kayamıyorsa
    // NotBilgisi yeri çok olan yana açar; sınır listenin alanıdır.
    function bilgiAc(isaret, satir) {
        const l = liste.mapToItem(panel, 0, 0)
        const alan = Qt.rect(ic, l.y + 4, width - 2 * ic, liste.height - 8)
        notBilgisi.close()
        notBilgisi.hazirla(satir, alan)
        // Değişken boylu satırlarda ListView'un contentY'si kaydırılan piksel kadar kaymayabilir (originY yeniden hesaplanır):
        // ölçülür, gerekirse en çok üç kez daha kaydırılır.
        const yerAc = (deneme) => {
            if (!isaret.visible)
                return
            const ust = isaret.mapToItem(panel, 0, 0).y
            const eksik = notBilgisi.gerekenBoy() - (alan.y + alan.height - (ust + isaret.height) - 4)
            const pay = ust - alan.y - 40   // işaretin satırı görünür kalır
            if (eksik > 0 && pay > 0.5 && !liste.atYEnd && deneme < 4) {
                liste.kaydir(Math.min(Math.ceil(eksik) + 1, pay))
                Qt.callLater(yerAc, deneme + 1)
                return
            }
            notBilgisi.ac(isaret, alan)
        }
        yerAc(0)
    }
    // Satırdaki notun çerçevesi (panel koordinatında); sayfanın notuysa grubun bütün (kurulmuş) parçalarıyla.
    // Boş devamı odaksız (ince) olan gruplar: kartın görünen sonu devamın önündeki parçadır.
    property var sakinDevamlar: ({})
    function devamSakin(grup, sakin) {
        if ((sakinDevamlar[grup] === true) === sakin)
            return
        const s = Object.assign({}, sakinDevamlar)
        if (sakin)
            s[grup] = true
        else
            delete s[grup]
        sakinDevamlar = s
    }
    // Farenin üstünde durduğu grup (kart). Parçalar arasında geçerken giriş/çıkış sırası belirsiz: sayaçla.
    property string ustundekiGrup: ""
    property var ustundekiSayaci: ({})
    function grupUstunde(grup, ustunde) {
        const n = Math.max(0, (ustundekiSayaci[grup] || 0) + (ustunde ? 1 : -1))
        ustundekiSayaci[grup] = n
        if (n > 0)
            ustundekiGrup = grup
        else if (ustundekiGrup === grup)
            ustundekiGrup = ""
    }
    function grupKutusu(index) {
        const s = liste.itemAtIndex(index)
        if (!s || !s.notKutusu())
            return null
        let a = index, b = index
        if (s.grup.length > 0) {
            while (liste.itemAtIndex(a - 1) && liste.itemAtIndex(a - 1).grup === s.grup && liste.itemAtIndex(a - 1).notKutusu())
                --a
            while (liste.itemAtIndex(b + 1) && liste.itemAtIndex(b + 1).grup === s.grup && liste.itemAtIndex(b + 1).notKutusu())
                ++b
        }
        const ilk = liste.itemAtIndex(a).notKutusu(), son = liste.itemAtIndex(b).notKutusu()
        return Qt.rect(ilk.x, ilk.y, ilk.width, son.y + son.height - ilk.y)
    }
    // İşaretin ipucu notun yazısını örtmez (8c düzeltme turu 2, G1): çerçevenin altında, yer yoksa üstünde; sağ kenarı
    // işaretle hizalı, panelin içinde. İkisine de sığmazsa yeri çok olan yanda, listenin içine kırpılır.
    function ipucuYeri(kutu, isaret, w, h) {
        if (!kutu)
            return null
        const l = liste.mapToItem(panel, 0, 0)
        const ust = l.y + liste.topMargin, alt = l.y + liste.height
        const altta = kutu.y + kutu.height + 6, ustte = kutu.y - 6 - h
        let y = altta + h <= alt ? altta
              : ustte >= ust ? ustte
              : alt - (kutu.y + kutu.height) >= kutu.y - ust ? Math.max(ust, alt - h) : ust
        const i = isaret.mapToItem(panel, 0, 0)
        const x = Math.max(ic, Math.min(i.x + isaret.width - w, width - ic - w))
        return isaret.mapFromItem(panel, x, y)
    }
    NotBilgisi {
        id: notBilgisi
        palet: panel.palet
        onKitaptaGoster: (h) => panel.kitaptaGoster(h.bolum, h.ham, h.uzunluk)
    }
    Connections {
        target: liste
        function onContentYChanged() { notBilgisi.close() }
    }

    DefterModeli {
        id: defter
        onOncekiSaklandi: Bildirim.goster("Bu not başka bir yerde de değişmiş. O hâli saklandı: notun sonundaki işarete bas.", 4500)
        onYenidenEklendi: Bildirim.goster("Bu not başka bir yerde silinmişti. Yazdığın yeni not olarak saklandı.", 4500)
        onSilmedenDegisti: Bildirim.goster("Bu not bu sırada başka bir yerde değişti, silinmedi.", 4500)
    }
    onKitapChanged: {
        if (bekliyor)
            beklemeyiBirak(true)   // önceki kitabın notu
        if (kitap.length > 0)
            defter.kitapAyarla(kitap)
    }
    Component.onCompleted: if (kitap.length > 0) defter.kitapAyarla(kitap)

    // Eşitleme durumu: üst çubuktaki Anytype göstergesinin simgesi (AnytypeVekili.gosterge, §7.11; tek yerde hesaplanır) ve
    // Defter'e göre sade açıklaması. Defter'in henüz Okur'a yazılmamış metni (bekleyenMetin; silme sorusunu bekleyen boş not
    // sayılmaz) "Kaydediliyor…" der.
    readonly property var esitleme: {
        const g = AnytypeVekili.gosterge
        if (kaydetmiyor)
            return { durum: g, metin: "Kaydedilmiyor · Okur " + AnytypeVekili.acikCihazAdi + " cihazında açık" }
        if (g === "kurulmadi")
            return { durum: g, metin: defter.bekleyenMetin > 0 ? "Kaydediliyor…" : "Yalnız bu cihazda" }
        if (g === "bagliDegil" && AnytypeVekili.guncellemeGerekli && AnytypeVekili.durum !== AnytypeVekili.Hata
                && AnytypeVekili.alanSorunu !== 1)
            return { durum: g, metin: "Okur'u güncelle; bir kitabın Anytype sayfası bekliyor" }
        // Dar denetim m-a: kapı 4 (Okur sunucusu) ve 5 (Anytype eşitleme hatası) nedenleri Ayarlar'daki sözlerle.
        if (g === "bagliDegil")
            return { durum: g, metin: AnytypeVekili.alanSorunu === 1 ? "Anytype'ta Kitaplar bulunamadı, notlar bu cihazda"
                                    : AnytypeVekili.durum !== AnytypeVekili.Hata && AnytypeVekili.yazmaKapisi === 5
                                      ? "Anytype eşitlenemiyor, notlar bu cihazda"
                                    : AnytypeVekili.durum !== AnytypeVekili.Hata && AnytypeVekili.yazmaKapisi === 6
                                      ? "Okur eşitlemesi kapalı, Anytype'a yazılmıyor"
                                      : "Anytype'a ulaşılamıyor, notlar bu cihazda" }
        if (g === "cevrimdisi")
            return { durum: g, metin: AnytypeVekili.yazmaKapisi === 4 && !AnytypeVekili.cevrimdisi
                                      ? "Okur sunucusuyla eşitlenemiyor, notlar bu cihazda"
                                      : "Çevrimdışı, notlar bu cihazda" }
        if (g === "esitleniyor")
            return { durum: g, metin: AnytypeVekili.aktarimMetni.length > 0 ? AnytypeVekili.aktarimMetni
                                    : AnytypeVekili.durum === AnytypeVekili.Baslatiliyor ? "Anytype'a bağlanıyor…"
                                    : "Kaydediliyor…" }
        return defter.bekleyenMetin > 0 ? { durum: "esitleniyor", metin: "Kaydediliyor…" }
                                        : { durum: "esitli", metin: "Anytype'a kaydedildi" }
    }

    // Panelin boş yerine basmak ve tekerlek alttaki sayfaya geçmez.
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        onWheel: (olay) => olay.accepted = true
    }

    FocusScope {
        id: kapsam
        anchors.fill: parent
        Keys.onEscapePressed: panel.escIstendi()
        // Okuma kısayolları (ok tuşları, Boşluk) panelde odak varken sayfayı çevirmez.
        Keys.onPressed: (olay) => {
            if (tutucu.activeFocus) {
                olay.accepted = true
                return
            }
            const sayfa = liste.height - 60
            if (olay.key === Qt.Key_PageDown) liste.kaydir(sayfa)
            else if (olay.key === Qt.Key_PageUp) liste.kaydir(-sayfa)
            else if (olay.key === Qt.Key_Down || olay.key === Qt.Key_Up) {
                const ileri = olay.key === Qt.Key_Down
                const oge = panel.Window.activeFocusItem.nextItemInFocusChain(ileri)
                let ust = oge
                while (ust && ust !== kapsam)
                    ust = ust.parent
                if (ust)
                    oge.forceActiveFocus(ileri ? Qt.TabFocusReason : Qt.BacktabFocusReason)
            } else if (olay.modifiers & Qt.ControlModifier) {
                return
            }
            olay.accepted = true
        }

        // Notun alanı gelene kadar yazılan (Defter ilk açılışta kitabı okur). Gerçek yazı alanıdır: Türkçe harfler, ölü tuşlar ve
        // giriş yöntemleri olağan yoldan çalışır; almadığı tuşları kapsam yutar. Görünmez.
        TextEdit {
            id: tutucu
            objectName: "defterTutucu"
            x: panel.ic
            y: liste.y + 28
            width: panel.width - 2 * panel.ic
            height: 20
            opacity: 0
            enabled: panel.bekliyor
            activeFocusOnTab: false
            textFormat: TextEdit.PlainText
            font.family: Tema.arayuzAilesi
            font.pixelSize: 14
            Accessible.name: "Not açılıyor"
            onInputMethodComposingChanged: if (!inputMethodComposing) Qt.callLater(panel.bekleyeniDene)
            Keys.onPressed: (olay) => {
                if (olay.key === Qt.Key_Escape) {
                    panel.beklemeyiBirak(false)
                    panel.escIstendi()
                    olay.accepted = true
                } else if (olay.key === Qt.Key_Tab || olay.key === Qt.Key_Backtab || (olay.isAutoRepeat && length === 0)) {
                    olay.accepted = true   // sekme yazı değildir; basılı kalan N de
                }
            }
        }

        Item {
            id: ust
            x: panel.ic
            y: panel.ic
            width: panel.width - 2 * panel.ic
            height: notSeridi.y + notSeridi.height
            Simge {
                id: simge
                anchors.verticalCenter: baslik.verticalCenter
                ad: "defter"
                boyut: 20
                renk: panel.palet.vurgu
            }
            Yazi {
                id: baslik
                objectName: "defterBasligi"
                x: simge.width + 10
                y: Math.max(0, Math.round((28 - height) / 2))
                width: parent.width - x - kapatDugmesi.width - 8
                elide: Text.ElideRight
                text: defter.kitapBasligi
                baslik: true
                punto: 20
                color: panel.palet.murekkep
                Accessible.role: Accessible.Heading
                Accessible.name: "Defter, " + text
            }
            AbstractButton {
                id: kapatDugmesi
                objectName: "defterKapat"
                anchors.right: parent.right
                anchors.verticalCenter: baslik.verticalCenter
                width: 28
                height: 28
                hoverEnabled: true
                focusPolicy: Qt.TabFocus
                Accessible.name: "Defteri kapat"
                Keys.onReturnPressed: click()
                Keys.onEnterPressed: click()
                onClicked: panel.kapatIstendi()
                background: Item {
                    Rectangle {
                        anchors.fill: parent
                        radius: 14
                        color: panel.palet.murekkep
                        opacity: kapatDugmesi.down ? 0.12 : kapatDugmesi.hovered ? 0.06 : 0
                    }
                    Rectangle {
                        anchors.fill: parent
                        radius: 14
                        color: "transparent"
                        border.width: 2
                        border.color: panel.palet.vurgu
                        visible: kapatDugmesi.visualFocus
                    }
                }
                contentItem: Item {
                    Simge {
                        anchors.centerIn: parent
                        ad: "kapat"
                        boyut: 16
                        renk: kapatDugmesi.hovered ? panel.palet.murekkep : panel.palet.soluk
                    }
                }
            }
            EsitlemeNoktasi {
                id: durum
                objectName: "defterEsitlemeNoktasi"
                x: 1   // simge ve yazı başlığınkilerle aynı hizada
                y: baslik.y + baslik.height + 6
                width: parent.width - x
                yaziAdi: "defterDurumu"
                durum: panel.esitleme.durum
                metin: panel.esitleme.metin
                punto: 12
                agirlik: 500
                yaziRengi: panel.palet.soluk
                simgeRengi: panel.palet.soluk
                // Kaydetmeyen kipte "Kaydedilmiyor"un yanında eşitlik simgesi durmaz (çelişmesin).
                simgeGorunur: !panel.kaydetmiyor
                spacing: 13
            }
            Item {
                id: notSeridi
                y: durum.y + durum.height + 8
                width: parent.width
                height: 28
                Simge {
                    id: notYeriSimgesi
                    x: 2
                    anchors.verticalCenter: parent.verticalCenter
                    visible: panel.notYeri.length > 0
                    ad: "kalem"
                    boyut: 14
                    renk: panel.palet.vurgu
                }
                Yazi {
                    objectName: "defterNotYeri"
                    x: 30
                    anchors.verticalCenter: parent.verticalCenter
                    width: butunNotlar.x - x - 8
                    elide: Text.ElideRight
                    text: panel.notYeri.length > 0 ? "Not · " + panel.notYeri : ""
                    punto: 13
                    agirlik: 600
                    color: panel.palet.murekkep
                }
                AbstractButton {
                    id: butunNotlar
                    objectName: "defterButunNotlar"
                    anchors.right: parent.right
                    anchors.rightMargin: -8
                    height: parent.height
                    leftPadding: 8
                    rightPadding: 8
                    hoverEnabled: true
                    focusPolicy: Qt.TabFocus
                    text: "Bütün notlar"
                    Accessible.name: text
                    Accessible.description: "Notlar, vurgular ve yer imleri listesi"
                    Keys.onReturnPressed: click()
                    Keys.onEnterPressed: click()
                    onClicked: panel.notlarIstendi()
                    background: Rectangle {
                        radius: 14
                        color: butunNotlar.down || butunNotlar.hovered
                               ? Qt.alpha(panel.palet.murekkep, butunNotlar.down ? 0.12 : 0.06) : "transparent"
                        border.width: butunNotlar.visualFocus ? 2 : 0
                        border.color: panel.palet.vurgu
                    }
                    contentItem: Yazi {
                        verticalAlignment: Text.AlignVCenter
                        text: butunNotlar.text + " ›"
                        punto: 13
                        agirlik: 600
                        color: panel.palet.vurgu
                    }
                }
            }
        }
        Rectangle {
            x: panel.ic
            y: ust.y + ust.height + 14
            width: panel.width - 2 * panel.ic
            height: Tema.kalin
            color: panel.palet.yumusakCizgi
        }

        // Önceki sürümün (kitap ekleme k5) kaydedilmemiş not taslağı (birleşme k5, I-1): listenin üstünde, yumuşak vurgu
        // zeminli kart. Başlık, açıklama, seçilebilir metin; "Kopyala" panoya yazar, "Taslağı at" atar, yerine "Taslak atıldı."
        // ve "Geri al" çıkar (panel kapanana dek). Kendiliğinden silinmez.
        Item {
            id: eskiKart
            objectName: "eskiTaslakKarti"
            // eskiSurum bağımlılık için okunur (virgül işleci derlenince okuma atılabiliyor: bağ yenilenmiyordu).
            readonly property string metin: DefterBekleyenleri.eskiSurum >= 0 ? DefterBekleyenleri.eskiTaslak(panel.kitap) : ""
            property string atilan: ""
            readonly property bool atildi: metin.length === 0 && atilan.length > 0
            x: panel.ic
            y: ust.y + ust.height + 14 + Tema.kalin + 14
            width: panel.width - 2 * panel.ic
            height: visible ? kartSutunu.height + 2 * 14 : 0
            visible: panel.kitap.length > 0 && (metin.length > 0 || atilan.length > 0)
            Connections {
                target: panel
                function onAcikChanged() { if (!panel.acik) eskiKart.atilan = "" }
                function onKitapChanged() { eskiKart.atilan = "" }
            }
            Rectangle {
                anchors.fill: parent
                radius: 12
                color: panel.palet.yumusakVurgu
                border.width: Tema.kalin
                border.color: panel.palet.vurguCizgisi
            }
            Column {
                id: kartSutunu
                x: 16
                y: 14
                width: parent.width - 2 * x
                spacing: 6
                Item {
                    width: parent.width
                    height: 22
                    Simge {
                        anchors.verticalCenter: parent.verticalCenter
                        ad: "defter"
                        boyut: 14
                        renk: panel.palet.vurgu
                    }
                    Yazi {
                        objectName: "eskiTaslakBasligi"
                        x: 22
                        width: parent.width - x
                        anchors.verticalCenter: parent.verticalCenter
                        elide: Text.ElideRight
                        text: KitapVekili.metinler.ESKI_TASLAK_BASLIGI
                        punto: 14
                        agirlik: 600
                        color: panel.palet.murekkep
                        Accessible.role: Accessible.Heading
                        Accessible.name: text
                    }
                }
                Yazi {
                    width: parent.width
                    visible: !eskiKart.atildi
                    wrapMode: Text.Wrap
                    text: KitapVekili.metinler.ESKI_TASLAK_ACIKLAMASI
                    punto: 12
                    satirAraligi: 1.4
                    color: panel.palet.soluk
                }
                Flickable {
                    width: parent.width
                    height: Math.min(eskiMetin.implicitHeight, 160)
                    visible: !eskiKart.atildi
                    contentHeight: eskiMetin.implicitHeight
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    interactive: contentHeight > height
                    TextEdit {
                        id: eskiMetin
                        objectName: "eskiTaslakMetni"
                        width: parent.width
                        readOnly: true
                        selectByMouse: true
                        wrapMode: TextEdit.Wrap
                        textFormat: TextEdit.PlainText
                        text: eskiKart.metin
                        color: panel.palet.govde
                        selectionColor: panel.palet.vurguCizgisi
                        selectedTextColor: panel.palet.murekkep
                        font.family: Tema.arayuzAilesi
                        font.pixelSize: 14
                        Accessible.role: Accessible.StaticText
                        Accessible.name: KitapVekili.metinler.ESKI_TASLAK_BASLIGI
                        Accessible.description: text
                    }
                }
                Row {
                    spacing: 18
                    visible: !eskiKart.atildi
                    GosterBaglantisi {
                        objectName: "eskiTaslakKopyala"
                        palet: panel.palet
                        text: KitapVekili.metinler.KOPYALA
                        Accessible.role: Accessible.Button
                        Accessible.name: KitapVekili.metinler.KOPYALA + ", " + KitapVekili.metinler.ESKI_TASLAK_BASLIGI
                        onClicked: {
                            if (KitapVekili.panoyaKopyala(eskiKart.metin))
                                Bildirim.goster(KitapVekili.metinler.KOPYALANDI)
                        }
                    }
                    GosterBaglantisi {
                        objectName: "eskiTaslagiAt"
                        palet: ({ vurgu: panel.palet.vurgulu })
                        text: KitapVekili.metinler.TASLAGI_AT
                        Accessible.role: Accessible.Button
                        Accessible.name: text
                        onClicked: {
                            eskiKart.atilan = eskiKart.metin
                            DefterBekleyenleri.eskiTaslagiAt(panel.kitap)
                            eskiGeriAl.forceActiveFocus(Qt.TabFocusReason)
                            eskiAtildiSatiri.Accessible.announce(KitapVekili.metinler.TASLAK_ATILDI)
                        }
                    }
                }
                Row {
                    id: eskiAtildiSatiri
                    objectName: "eskiTaslakAtildi"
                    spacing: 14
                    visible: eskiKart.atildi
                    Accessible.role: Accessible.StaticText
                    Accessible.name: KitapVekili.metinler.TASLAK_ATILDI
                    Yazi {
                        objectName: "eskiTaslakAtildiMetni"
                        anchors.verticalCenter: parent.verticalCenter
                        text: KitapVekili.metinler.TASLAK_ATILDI
                        punto: 12
                        color: panel.palet.soluk
                    }
                    GosterBaglantisi {
                        id: eskiGeriAl
                        objectName: "eskiTaslakGeriAl"
                        palet: panel.palet
                        text: KitapVekili.metinler.GERI_AL
                        Accessible.role: Accessible.Button
                        Accessible.name: text
                        onClicked: {
                            DefterBekleyenleri.eskiTaslagiGeriKoy(panel.kitap, eskiKart.atilan)
                            eskiKart.atilan = ""
                        }
                    }
                }
            }
        }

        KenarSolmasi {
            objectName: "defterSolmasi"
            hedef: liste
            bosluk: liste.topMargin   // çizginin hemen altında yarım satır kalmasın
        }

        ListView {
            id: liste
            objectName: "defterListesi"
            x: panel.ic - 12   // odak halkası ve satır zemini kırpılmasın
            y: ust.y + ust.height + 14 + Tema.kalin + (eskiKart.visible ? eskiKart.height + 14 : 0)
            width: panel.width - 2 * x
            height: panel.height - Tema.kalin - y
            topMargin: 10
            bottomMargin: 20
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            interactive: contentHeight + topMargin + bottomMargin > height
            cacheBuffer: 400
            currentIndex: -1
            highlightFollowsCurrentItem: false
            keyNavigationEnabled: false
            model: defter
            visible: defter.hazir && !defter.bos
            ScrollIndicator.vertical: ScrollIndicator {
                parent: liste.parent
                x: liste.x + liste.width - 2
                y: liste.y
                height: liste.height
                visible: liste.visible && size < 1
                contentItem: Rectangle {
                    implicitWidth: 4
                    radius: 2
                    color: panel.palet.soluk
                    opacity: 0.35
                }
            }
            function kaydir(fark) {
                const ustSinir = originY - topMargin
                const altSinir = Math.max(ustSinir, originY + contentHeight + bottomMargin - height)
                contentY = Math.max(ustSinir, Math.min(altSinir, contentY + fark))
            }
            // Öğedeki kutuyu (öğe koordinatı) görünür kılar; kenarda 28 px pay (solan kenarın dışında).
            function gorunurKil(oge, kutu) {
                const pay = 30
                const r = oge.mapToItem(liste, kutu.x, kutu.y, kutu.width, kutu.height)
                if (r.y < pay)
                    kaydir(r.y - pay)
                else if (r.y + r.height > height - pay)
                    kaydir(Math.min(r.y - pay, r.y + r.height - height + pay))
            }

            // Odak alanı: liste geçerli satıra odak verir; satırdaki yazı alanının odağı böylece bozulmaz.
            delegate: FocusScope {
                id: satir
                required property int index
                required property string tur
                required property string baslik
                required property string soz   // notun bağlı olduğu söz (bölüm başlığında görünüyorsa `baslik` boştur)
                required property string sozErisim   // sözün ekran okuyucu biçimi (hücreler ", "; erişim adlarında)
                required property string notAnahtari
                required property string duzenlemeMetni
                required property bool saltOkunur
                required property string tarih
                required property var hedef
                required property bool acik
                required property string html
                required property var oncekiler
                required property string grup          // sayfanın notları (P27); renkli vurgunun notunda boş
                required property bool grupBasi
                required property bool grupSonu
                required property string isaretMetni
                required property bool devam
                required property bool ardindaDevam
                required property bool taslak          // "Not al"ın henüz yazılmamış notu (Görev 9)
                required property int renkYuvasi       // vurgu notunun rengi (Görev 9b; vurgusuzda -1)
                // Kartın görünen sonu: grubun sonu ya da ardındaki boş devam odaksızken incedir (G2').
                readonly property bool gorselSon: grupSonu || (ardindaDevam && panel.sakinDevamlar[grup] === true)

                width: ListView.view.width
                height: yukleyici.height + altPay
                readonly property real altPay: tur === "not" ? (grupSonu || grup.length === 0 ? 18 : 0) : tur === "metin" ? 2 : 0
                function odakla(basta, yer) { if (yukleyici.item && yukleyici.item.odakla) yukleyici.item.odakla(basta, yer) }
                function silmeyiSor() { return !!yukleyici.item && !!yukleyici.item.silmeyiSor && yukleyici.item.silmeyiSor() }
                // Aynı sayfanın komşu not parçasına geçer.
                function komsuyaGec(yon) {
                    const o = liste.itemAtIndex(index + yon)
                    if (!o || o.grup !== grup)
                        return false
                    o.odakla(yon > 0)
                    return true
                }
                // Başka cihazın notunun sonuna yazılan bu cihazın parçasına gider; öteki kayıt değişmez (§7.9). Grubun sonundaysa
                // boş devam parçasına; ortadaysa ve ardından bu cihazın parçası geliyorsa onun başına yeni satır olarak.
                function devamaYaz(alan, ek) {
                    const d = defter.bosDevam(notAnahtari)
                    const basa = d.length === 0 ? defter.basinaYazilacak(notAnahtari) : ""
                    if (d.length === 0 && basa.length === 0)
                        return false
                    alan.metniAl()
                    const yazi = ek.replace(/^\s+/, "")
                    if (basa.length > 0) {
                        const sonraki = liste.itemAtIndex(index + 1)
                        const metin = sonraki ? sonraki.duzenlemeMetni : ""
                        if (yazi.length > 0)
                            defter.notYaz(basa, yazi.replace(/\n+$/, "") + "\n" + metin)
                        else if (ek.indexOf("\n") >= 0)
                            defter.notYaz(basa, "\n" + metin)
                        return panel.notaGit(basa, yazi.replace(/\n+$/, "").length)
                    }
                    if (yazi.length > 0)
                        defter.notYaz(d, yazi)
                    return panel.notaGit(d)
                }
                function goster() { panel.kitaptaGoster(hedef.bolum, hedef.ham, hedef.uzunluk) }
                function notKutusu() { return yukleyici.item && yukleyici.item.kutu ? yukleyici.item.kutu() : null }

                Loader {
                    id: yukleyici
                    focus: true
                    x: 12
                    width: satir.width - 24
                    sourceComponent: satir.tur === "bolum" || satir.tur === "yerimi_baslik" ? bolumBileseni
                                   : satir.tur === "metin" ? metinBileseni
                                   : satir.tur === "not" ? (satir.grup.length > 0 ? grupBileseni : notBileseni)
                                   : satir.tur === "yerimi" ? yerImiBileseni : okunmadiBileseni
                }

                Component {
                    id: bolumBileseni
                    DefterBolumu {
                        palet: panel.palet
                        text: satir.baslik
                        acik: satir.acik
                        gosterilir: satir.tur === "bolum"
                        onClicked: defter.acKapa(satir.index)
                        onKitaptaGoster: satir.goster()
                        onActiveFocusChanged: if (activeFocus) liste.gorunurKil(this, Qt.rect(0, 0, width, height))
                    }
                }
                Component {
                    id: okunmadiBileseni
                    Item {
                        objectName: "okunmadiSatiri"
                        height: okunmadi.height + 16
                        Yazi {
                            id: okunmadi
                            x: 20
                            y: 8
                            width: parent.width - x
                            wrapMode: Text.Wrap
                            text: satir.baslik
                            punto: 13
                            satirAraligi: 1.4
                            color: panel.palet.soluk
                        }
                    }
                }
                Component {
                    id: yerImiBileseni
                    AbstractButton {
                        id: yerImi
                        objectName: "defterYerImi"
                        implicitHeight: yerImiAdi.height + 14
                        hoverEnabled: true
                        focusPolicy: Qt.TabFocus
                        text: satir.baslik
                        Accessible.name: "Yer imi, " + text
                        Accessible.description: "Kitapta göster"
                        Keys.onReturnPressed: click()
                        Keys.onEnterPressed: click()
                        onClicked: satir.goster()
                        onActiveFocusChanged: if (activeFocus) liste.gorunurKil(this, Qt.rect(0, 0, width, height))
                        background: Rectangle {
                            radius: 10
                            color: yerImi.hovered ? Qt.alpha(panel.palet.murekkep, 0.045) : "transparent"
                            border.width: yerImi.visualFocus ? 2 : 0
                            border.color: panel.palet.vurgu
                        }
                        contentItem: Item {
                            Simge {
                                x: 20
                                y: Math.round(yerImiAdi.y + 9 - height / 2)
                                ad: "yerimi"
                                boyut: 13
                                renk: panel.palet.vurgu
                                dolgu: panel.palet.vurgu
                            }
                            Yazi {
                                id: yerImiAdi
                                x: 42
                                anchors.verticalCenter: parent.verticalCenter
                                width: parent.width - x - yerImiTarihi.width - 12
                                wrapMode: Text.Wrap
                                maximumLineCount: 2
                                elide: Text.ElideRight
                                text: yerImi.text
                                punto: 13
                                satirAraligi: 1.4
                                color: panel.palet.govde
                            }
                            Yazi {
                                id: yerImiTarihi
                                anchors.right: parent.right
                                anchors.rightMargin: 4
                                anchors.baseline: yerImiAdi.baseline
                                text: satir.tarih
                                punto: 12
                                color: panel.palet.soluk
                            }
                        }
                    }
                }
                Component {
                    id: metinBileseni
                    Item {
                        id: metin
                        objectName: "defterMetni"
                        readonly property alias yazi: yazi
                        readonly property alias susler: susler
                        height: yazi.height
                        MetinSusleri {
                            id: susler
                            objectName: "metinSusleri"
                            anchors.fill: yazi
                            belge: yazi.textDocument
                            hapRengi: panel.palet.yumusakVurgu
                            cizgiRengi: panel.palet.anlamCizgisi
                        }
                        TextEdit {
                            id: yazi
                            objectName: "defterMetinYazisi"
                            x: 20
                            width: metin.width - x
                            readOnly: true
                            activeFocusOnPress: false
                            selectByMouse: false
                            wrapMode: TextEdit.Wrap
                            textFormat: TextEdit.RichText
                            horizontalAlignment: TextEdit.AlignLeft   // yoksa ilk harfi Arapça olan metin bütünüyle sağa yaslanır
                            text: satir.html
                            color: panel.palet.govde
                            font.family: Tema.govdeAilesi
                            Accessible.role: Accessible.StaticText
                            // Ad kısa: ekran okuyucu metnin kendisini satır satır okur.
                            Accessible.name: "Kitap metni, " + getText(0, Math.min(length, 120)).replace(/\s+/g, " ").trim()
                                             + (length > 120 ? "…" : "")
                        }
                        MouseArea {
                            anchors.fill: yazi
                            hoverEnabled: true
                            function baglanti(m) { return yazi.linkAt(m.x, m.y) }
                            onPositionChanged: (m) => cursorShape = baglanti(m).length > 0 ? Qt.PointingHandCursor
                                                                                           : Qt.ArrowCursor
                            onClicked: (m) => {
                                const b = baglanti(m)
                                if (b.length === 0)
                                    return
                                const konum = yazi.positionAt(m.x, m.y)
                                const kutu = yazi.mapToItem(null, susler.baglantiKutusu(konum, b))
                                if (b.startsWith("dipnot:")) {
                                    const d = defter.dipnot(satir.index, parseInt(b.slice(7)))
                                    if (d.html !== undefined)   // notu bulunmayan işaret pencere açmaz
                                        panel.dipnot(d.html, kutu, d.numara)
                                } else {
                                    const d = defter.kelimeDokunusu(satir.index, susler.baglantiHarfi(konum, b), kutu)
                                    if (d.kelime !== undefined)
                                        panel.kelime(d)
                                }
                            }
                        }
                    }
                }
                // Sayfanın not parçası (P27): çerçeve grubundur, her satır kendi payını çizer (taşan kenarlar kırpılır).
                Component {
                    id: grupBileseni
                    Item {
                        objectName: "defterNotu"
                        // Fare kartın hangi parçasında olursa olsun kart "üstünde" sayılır (boş devamın ipucu).
                        HoverHandler {
                            id: kartUstu
                            onHoveredChanged: panel.grupUstunde(satir.grup, hovered)
                        }
                        // Fare üstündeyken kaldırılan parça (silinen not) sayacı azaltır: ipucu takılı kalmaz (Mi-2).
                        Component.onDestruction: if (kartUstu.hovered) panel.grupUstunde(satir.grup, false)
                        height: parcaAlani.y + parcaAlani.height
                        function odakla(basta, yer) { parcaAlani.odakla(basta, yer) }
                        function silmeyiSor() { return parcaAlani.silmeyiSor() }
                        function kutu() { return parcaAlani.mapToItem(panel, 0, 0, parcaAlani.width, parcaAlani.height) }
                        Item {
                            x: parcaAlani.x
                            y: parcaAlani.y
                            width: parcaAlani.width
                            height: parcaAlani.height
                            clip: !satir.grupBasi || !satir.gorselSon
                            Rectangle {
                                objectName: "defterNotCercevesi"
                                readonly property bool odakta: panel.odakSatiri !== null && panel.odakSatiri.grup === satir.grup
                                readonly property real tasma: Tema.yaricap + 4
                                y: satir.grupBasi ? 0 : -tasma
                                width: parent.width
                                height: parent.height + (satir.grupBasi ? 0 : tasma) + (satir.gorselSon ? 0 : tasma)
                                radius: Tema.yaricap
                                color: panel.kaydetmiyor ? panel.palet.ic : panel.palet.yuzey   // bütün parçalarda aynı
                                border.width: odakta ? Tema.kalin + 1 : Tema.kalin
                                // Yazılamayan not odakta yazılır gibi görünmez: soluk çerçeve.
                                border.color: !odakta ? panel.palet.cizgi
                                            : panel.kaydetmiyor || panel.odakSatiri.saltOkunur ? panel.palet.soluk : panel.palet.vurgu
                                antialiasing: true
                            }
                        }
                        NotAlani {
                            id: parcaAlani
                            x: 20
                            y: satir.grupBasi ? 6 : 0
                            width: parent.width - x
                            grupta: true
                            ilk: satir.grupBasi
                            son: satir.gorselSon
                            onSakinChanged: if (devam) panel.devamSakin(satir.grup, sakin)
                            Component.onCompleted: if (devam) panel.devamSakin(satir.grup, sakin)
                            Component.onDestruction: if (devam) panel.devamSakin(satir.grup, false)
                            devam: satir.devam
                            taslak: satir.taslak
                            kartUstunde: panel.ustundekiGrup === satir.grup
                            palet: panel.palet
                            metin: satir.duzenlemeMetni
                            saltOkunur: satir.saltOkunur
                            kaydetmiyor: panel.kaydetmiyor
                            bilgi: satir.isaretMetni
                            cakisma: satir.oncekiler.length > 0
                            erisimAdi: satir.taslak ? "Yeni not" + (satir.soz.length > 0 ? ", " + satir.sozErisim : "")
                                     : satir.devam ? "Notun devamı"
                                     : "Not, " + satir.isaretMetni + (satir.soz.length > 0 ? ", " + satir.sozErisim : "")
                            komsuyaGec: (yon) => satir.komsuyaGec(yon)
                            devamaYaz: (ek) => satir.devamaYaz(parcaAlani, ek)
                            ipucuYeri: (w, h) => panel.ipucuYeri(panel.grupKutusu(satir.index), parcaAlani.isaret, w, h)
                            onBilgiIstendi: panel.bilgiAc(isaret, satir)
                            onYazildi: (m) => panel.notYazildi(satir.notAnahtari, m)
                            onSilinsin: panel.soruSilindi(satir.notAnahtari)
                            onVazgecildi: panel.sorudanVazgecildi(satir.notAnahtari, parcaAlani)
                            onOdakBirakildi: panel.escIstendi()   // Esc
                            onImlecOynadi: (k) => { if (liste) liste.gorunurKil(parcaAlani, k) }
                            onActiveFocusChanged: {
                                if (activeFocus) {
                                    liste.currentIndex = satir.index
                                } else {
                                    defter.yazimlariBosalt()
                                    if (satir.taslak)
                                        panel.taslagiBirak(satir.notAnahtari)   // boş bırakılan "Not al": kayıt doğmaz
                                }
                            }
                        }
                    }
                }
                Component {
                    id: notBileseni
                    Item {
                        id: notu
                        objectName: "defterNotu"
                        height: sutun.height + 6
                        // Vurgu notu (Görev 9b, §7.10): vurgunun renginde. Simge ve alıntının çizgisi doygun renkte, alıntı
                        // tek satır, yazı alanı aynı rengin kenarı ve açık zemininde; ekran okuyucu rengi adıyla söyler.
                        readonly property bool vurguNotu: satir.renkYuvasi >= 0
                        readonly property color kenar: vurguNotu ? panel.palet.vurguKenarlari[satir.renkYuvasi] : panel.palet.vurgu
                        readonly property string renkAdi: vurguNotu ? panel.palet.vurguAdlari[satir.renkYuvasi] : ""
                        function odakla() { alan.odakla() }
                        function silmeyiSor() { return alan.silmeyiSor() }
                        function kutu() { return alan.mapToItem(panel, 0, 0, alan.width, alan.height) }
                        Column {
                            id: sutun
                            x: 20
                            y: 6
                            width: parent.width - x
                            spacing: 6
                            Item {
                                width: parent.width
                                height: 24
                                Simge {
                                    objectName: "notSimgesi"
                                    anchors.verticalCenter: parent.verticalCenter
                                    ad: "defter"
                                    boyut: 14
                                    renk: notu.kenar
                                }
                                Yazi {
                                    objectName: "notTarihi"
                                    x: 22
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: satir.tarih
                                    punto: 12
                                    color: panel.palet.soluk
                                }
                                GosterBaglantisi {
                                    objectName: "notuKitaptaGoster"
                                    palet: panel.palet
                                    anchors.right: parent.right
                                    anchors.verticalCenter: parent.verticalCenter
                                    gorunur: notUstunde.hovered || hovered || visualFocus || alan.gorunenAlan.activeFocus
                                    Accessible.description: "Notun yeri"
                                    onClicked: satir.goster()
                                }
                            }
                            NotAlintisi {
                                objectName: "notAlintisi"
                                visible: text.length > 0
                                width: parent.width
                                palet: panel.palet
                                cizgiRengi: notu.vurguNotu ? notu.kenar : panel.palet.vurguCizgisi
                                satirSayisi: notu.vurguNotu ? 1 : 2
                                text: notu.vurguNotu ? satir.soz : satir.baslik   // vurgunun sözü hep görünür (hangi vurgu)
                            }
                            NotAlani {
                                id: alan
                                width: parent.width
                                palet: panel.palet
                                kenar: notu.vurguNotu ? notu.kenar : "transparent"
                                zemin: notu.vurguNotu ? panel.palet.vurguZeminleri[satir.renkYuvasi] : "transparent"
                                metin: satir.duzenlemeMetni
                                saltOkunur: satir.saltOkunur
                                kaydetmiyor: panel.kaydetmiyor
                                devam: satir.taslak   // vurgunun notu henüz yok: boşalınca silme sorulmaz
                                taslak: satir.taslak
                                erisimAdi: (notu.vurguNotu ? notu.renkAdi + " vurgunun notu, " : "Not, ") + satir.tarih
                                           + (satir.soz.length > 0 ? ", " + satir.sozErisim : "")
                                bilgi: satir.oncekiler.length > 0 ? satir.isaretMetni : ""   // tarihi üstünde
                                cakisma: satir.oncekiler.length > 0
                                ipucuYeri: (w, h) => panel.ipucuYeri(panel.grupKutusu(satir.index), alan.isaret, w, h)
                                onBilgiIstendi: panel.bilgiAc(isaret, satir)
                                onYazildi: (m) => panel.notYazildi(satir.notAnahtari, m)
                                onSilinsin: panel.soruSilindi(satir.notAnahtari)
                                onVazgecildi: panel.sorudanVazgecildi(satir.notAnahtari, alan)
                                onOdakBirakildi: panel.escIstendi()   // Esc
                                onImlecOynadi: (k) => { if (liste) liste.gorunurKil(alan, k) }   // ekran yıkılırken liste yok
                                onActiveFocusChanged: {
                                    if (activeFocus) {
                                        liste.currentIndex = satir.index   // kaydırılınca odaktaki alan yok edilmesin
                                    } else {
                                        defter.yazimlariBosalt()
                                        if (satir.taslak)
                                            panel.taslagiBirak(satir.notAnahtari)
                                    }
                                }
                            }
                        }
                        HoverHandler { id: notUstunde }
                    }
                }
            }
        }

        // Kitap okunurken (büyük kitapta bir an), boş Defter ve hata.
        Column {
            objectName: "defterBosluk"
            x: panel.ic
            y: liste.y + Math.max(40, Math.round((liste.height - height) * 0.4))
            width: panel.width - 2 * panel.ic
            spacing: 10
            visible: defter.hata.length > 0 || (defter.hazir && defter.bos)
            Simge {
                anchors.horizontalCenter: parent.horizontalCenter
                ad: "defter"
                boyut: 36
                kalinlik: 1.5
                renk: panel.palet.silik
            }
            Yazi {
                objectName: "defterBosBasligi"
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                text: defter.hata.length > 0 ? "Defter açılamadı" : "Bu kitabın defteri henüz boş"
                punto: 16
                agirlik: 600
                color: panel.palet.murekkep
            }
            Yazi {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                text: defter.hata.length > 0 ? defter.hata
                                             : "Okudukça bölümler buraya eklenir. Aldığın notlar da yerlerinde görünür."
                punto: 14
                satirAraligi: 1.5
                color: panel.palet.soluk
            }
        }
        Yazi {
            objectName: "defterHazirlaniyor"
            x: panel.ic
            y: liste.y + 20
            visible: !defter.hazir && defter.hata.length === 0 && beklemeSaati.gecti
            text: "Defter hazırlanıyor…"
            punto: 14
            color: panel.palet.soluk
            Timer {
                id: beklemeSaati
                property bool gecti: false
                interval: 250   // hemen açılan Defter'de yazı yanıp sönmez
                running: panel.acik && !defter.hazir
                onRunningChanged: if (running) gecti = false
                onTriggered: gecti = true
            }
        }
    }
}
