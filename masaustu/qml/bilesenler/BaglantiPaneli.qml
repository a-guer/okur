import QtQuick
import QtQuick.Controls.Basic
import KelamOkur

// "Bağlantıdan ekle"nin son düzenleme paneli (MD9, tasarım eki §9; Android BaglantiPaneli'nin eşi). Kütüphane açar
// (Kitap ekle penceresindeki adres, bırakılan https adresi); akış BaglantiVekili'ndedir, panel yalnız gösterir ve
// sorar. Büyük cam pencere: genişlik min(880, pencere × 0.92), yükseklik pencerenin %90'ı. Yüklenirken iskelet ve
// aşama satırı; hazırken başlık/yazar alanları, bilgi satırı, uyarılar ve parçalar okuma kâğıdında (okuma temasının
// renkleri, okuyucunun ölçüleri); hata görünümünde Kapat ve Yeniden dene.
// Klavye: Tab sırası başlık → yazar → parçalar → Vazgeç → Ekle (panelde döner); Ctrl+Enter Ekle, Ctrl+Z son çıkarmayı
// geri alır, Esc kapatır (değişiklik ya da açık taslak varsa sorar, I2). Açık taslak varken Ekle kapalıdır (Android).
// Ekran okuyucu: aşamalar, hazır olunca başlık ve bilgi satırı, resimler bitince bilgi satırı, çıkarma/geri koyma ve
// hata duyurulur (`duyuruYapildi` sınamaya da gider).
Popup {
    id: panel
    objectName: "baglantiPaneli"

    readonly property var m: KitapVekili.metinler
    readonly property string durum: BaglantiVekili.durum
    readonly property alias atOnayi: atOnayiOgesi

    // Açık taslaklar: kimlik → yazılan metin; taslakIlk: açıldığındaki Markdown.
    property var taslaklar: ({})
    property var taslakIlk: ({})
    readonly property bool taslakVar: Object.keys(taslaklar).length > 0
    readonly property bool ekleEtkin: PanelKurallari.ekleEtkin(durum, BaglantiVekili.eklenebilir, taslakVar)
    // Odak için parça olayının işareti (OnizlemeParcasi okur).
    property string odakSeride: ""
    // Çıkarılan parçaların sırası (vekilin geri yığınının eşi): Ctrl+Z/Geri al'da hangi parçanın geri geldiğini bilir;
    // temsilcisi görünüm dışında olsa da görünüme getirilir, odaklanır, duyurulur.
    property var cikarilanlar: []
    // Pencere kapanışı sorulurken "At"ın sürdüreceği kapanış; panel açıkken bırakılan, sorulmayı bekleyen adres.
    property var pencereDevam: null
    property string bekleyenAdres: ""

    property bool basladi: false          // boş olmayan bir durum görüldü (kapanma "boş"a dönünce)
    property bool yenidenBasliyor: false  // Yeniden dene: vekil önce "boş"a döner, panel kapanmaz
    property bool eklemeIstendi: false
    property bool hazirDuyuruldu: false
    property bool resimDuyuruldu: false
    property string sonDurum: ""
    property string sonAsama: ""
    property Item oncekiOdak: null

    signal duyuruYapildi(string metin)

    function duyur(metin) {
        if (!metin)
            return
        duyuruOgesi.Accessible.announce(metin)
        duyuruYapildi(metin)
    }

    // ---- durum ----
    function durumIsle() {
        if (!opened && !visible)
            return
        const d = BaglantiVekili.durum   // `durum` bağlaması bu işleyiciden sonra güncellenebilir
        if (d !== "bos") {
            basladi = true
            yenidenBasliyor = false
        }
        if (d === "bos") {
            if (basladi && !yenidenBasliyor) {
                if (eklemeIstendi)
                    Bildirim.goster(m.EKLENIYOR_BILDIRIMI, 4000)
                close()
            }
        } else if (d === "indiriliyor" || d === "ayiklaniyor") {
            if (BaglantiVekili.asamaMetni !== sonAsama) {
                sonAsama = BaglantiVekili.asamaMetni
                duyur(sonAsama)
            }
            if (sonDurum !== d && !govde.icindeOdak())
                vazgecDugmesi.forceActiveFocus(Qt.TabFocusReason)
        } else if (d === "hazir") {
            eklemeIstendi = false
            if (sonDurum === "ekleniyor") {   // Ekle olmadı: uyarı söylenir, odak kapanmış Ekle'den düşmez
                duyur(BaglantiVekili.hataMetni || (BaglantiVekili.cokUzun ? m.YAZI_COK_UZUN : ""))
                // B33: yeniden çizim önce gösterilir; değişen ilk parça görünmüyorsa görünüme gelir (odak Ekle'de kalır).
                const g = BaglantiVekili.parcalar.ilkGuncellenen()
                if (g >= 0)
                    Qt.callLater(() => parcaListesi.positionViewAtIndex(g, ListView.Contain))
                Qt.callLater(() => (ekleDugmesi.enabled ? ekleDugmesi : vazgecDugmesi).forceActiveFocus(Qt.TabFocusReason))
            }
            if (!hazirDuyuruldu) {
                hazirDuyuruldu = true
                duyur(m.DUZENLEME_BASLIK + ". " + BaglantiVekili.bilgiSatiri)
                Qt.callLater(ilkOdak)
            }
            if (BaglantiVekili.asamaMetni === "" && !resimDuyuruldu) {   // resimler bitti (ya da hiç yoktu)
                resimDuyuruldu = true
                if (BaglantiVekili.resimToplam > 0)
                    duyur(BaglantiVekili.bilgiSatiri)
            }
        } else if (d === "hata" && sonDurum !== "hata") {
            eklemeIstendi = false
            hazirDuyuruldu = false
            resimDuyuruldu = false
            sonAsama = ""
            duyur(BaglantiVekili.hataMetni)
            Qt.callLater(() => yenidenDeneDugmesi.forceActiveFocus(Qt.TabFocusReason))
        }
        sonDurum = d
    }

    Connections {
        target: BaglantiVekili
        function onGuncellendi() { panel.durumIsle() }
    }

    function ilkOdak() {
        if (durum === "hazir")
            baslikAlani.forceActiveFocus(Qt.TabFocusReason)
        else if (durum === "hata")
            yenidenDeneDugmesi.forceActiveFocus(Qt.TabFocusReason)
        else
            vazgecDugmesi.forceActiveFocus(Qt.TabFocusReason)
    }
    // Üstteki bir pencere (kitap onayı, at onayı) kapanınca odak panele döner; kapanış geçişi bitince (odağı geri
    // veren Popup'tan sonra).
    function odakGeriVerGec() { odakSayaci.restart() }
    Timer { id: odakSayaci; interval: 180; onTriggered: panel.odakGeriVer() }
    function odakGeriVer() {
        if (!opened)
            return
        if (oncekiOdak && oncekiOdak.visible && oncekiOdak.enabled) {
            const o = oncekiOdak
            oncekiOdak = null
            o.forceActiveFocus(Qt.TabFocusReason)
        } else {
            ilkOdak()
        }
    }

    // ---- taslaklar ----
    function taslakAc(kimlik, md) {
        const t = Object.assign({}, taslaklar), i = Object.assign({}, taslakIlk)
        t[kimlik] = md
        i[kimlik] = md
        taslakIlk = i
        taslaklar = t
    }
    function taslakYaz(kimlik, metin) {
        if (taslaklar[kimlik] === undefined)
            return
        const t = Object.assign({}, taslaklar)
        t[kimlik] = metin
        taslaklar = t
    }
    function taslakKapat(kimlik) {
        const t = Object.assign({}, taslaklar), i = Object.assign({}, taslakIlk)
        delete t[kimlik]
        delete i[kimlik]
        taslaklar = t
        taslakIlk = i
    }
    function taslaklariKapat() {
        taslaklar = ({})
        taslakIlk = ({})
    }
    function taslakDegisti(kimlik) {
        if (kimlik === undefined)
            return PanelKurallari.taslakDegisti(taslaklar, taslakIlk)
        const t = {}
        t[kimlik] = taslaklar[kimlik]
        return PanelKurallari.taslakDegisti(t, taslakIlk)
    }
    // Düzenleyicide Esc: yalnız bu taslak (yazılmışsa sorulur).
    function taslakEsc(kimlik) {
        const k = PanelKurallari.kapatmaKarari("esc", durum, BaglantiVekili.degisti, true, taslakDegisti(kimlik))
        if (k === "sorTaslak") {
            sor("taslak", kimlik)
        } else if (k === "taslagiKapat") {
            const i = parcaSirasi(kimlik)
            taslakKapat(kimlik)
            Qt.callLater(() => parcaOdakla(i, false))
        }
    }

    // ---- parça işlemleri ----
    function parcaSirasi(kimlik) {
        const model = BaglantiVekili.parcalar
        for (let i = 0; i < parcaListesi.count; ++i) {
            const o = parcaListesi.itemAtIndex(i)
            if (o && o.kimlik === kimlik)
                return i
        }
        return Math.max(0, parcaListesi.currentIndex)
    }
    // Ekle sürerken vekil çıkarmayı yok sayar: panelin yığını değişmez, "Çıkarıldı" duyurulmaz (B39).
    function cikar(i) {
        if (durum !== "hazir")
            return
        const o = parcaListesi.itemAtIndex(i)
        if (!o || o.durum === "cikarildi")
            return
        odakSeride = o.kimlik
        cikarilanlar = cikarilanlar.concat([i])
        BaglantiVekili.parcaCikar(i)
        duyur(m.CIKARILDI)
    }
    // Ekle sürerken vekil çıkarma/geri koymayı yok sayar: panelin yığını da değişmez (son denetim M1).
    function geriKoy(i) {
        if (durum !== "hazir")
            return
        const k = cikarilanlar.indexOf(i)
        if (k < 0)
            return
        cikarilanlar = cikarilanlar.slice(0, k).concat(cikarilanlar.slice(k + 1))
        BaglantiVekili.geriKoy(i)
        geriGeldi(i)
    }
    function geriAl() {
        if (durum !== "hazir" || !BaglantiVekili.geriAlinabilir || cikarilanlar.length === 0)
            return
        const i = cikarilanlar[cikarilanlar.length - 1]
        cikarilanlar = cikarilanlar.slice(0, -1)
        BaglantiVekili.geriAl()
        geriGeldi(i)
    }
    // Geri gelen parça görünüme getirilir, odaklanır, adı duyurulur (temsilcisi önbellekten düşmüş olsa da).
    function geriGeldi(i) {
        Qt.callLater(() => {
            if (!parcaOdakla(i, false))
                return
            const o = parcaListesi.itemAtIndex(i)
            if (o)
                duyur(o.erisilebilirAd)
        })
    }
    function parcaOdakla(i, sondan) {
        if (parcaListesi.count === 0)
            return false
        i = Math.max(0, Math.min(parcaListesi.count - 1, i))
        parcaListesi.currentIndex = i
        parcaListesi.positionViewAtIndex(i, ListView.Contain)
        parcaListesi.forceLayout()
        const o = parcaListesi.itemAtIndex(i)
        if (!o)
            return false
        o.odakla(sondan)
        return true
    }

    // ---- Tab sırası (panelde döner) ----
    // Duraklar: hazırken başlık, yazar, parçalar, Vazgeç, Ekle (etkinse); hata görünümünde Kapat, Yeniden dene;
    // yüklenirken Vazgeç.
    function duraklar() {
        if (durum === "hata")
            return [kapatDugmesi, yenidenDeneDugmesi]
        const l = []
        if (durum === "hazir" || durum === "ekleniyor") {
            l.push(baslikAlani, yazarAlani)
            if (parcaListesi.count > 0)
                l.push("parcalar")
        }
        l.push(vazgecDugmesi)
        if (ekleDugmesi.enabled)
            l.push(ekleDugmesi)
        return l
    }
    function durakla(d, sondan) {
        if (d === "parcalar")
            parcaOdakla(sondan ? parcaListesi.count - 1 : 0, sondan)
        else
            d.forceActiveFocus(sondan ? Qt.BacktabFocusReason : Qt.TabFocusReason)
    }
    function ileri(kaynak) {
        const l = duraklar()
        const parca = kaynak && kaynak.kimlik !== undefined
        if (parca && kaynak.index < parcaListesi.count - 1) {
            parcaOdakla(kaynak.index + 1, false)
            return
        }
        let i = l.indexOf(parca ? "parcalar" : kaynak)
        durakla(l[(i + 1) % l.length], false)
    }
    function geri(kaynak) {
        const l = duraklar()
        const parca = kaynak && kaynak.kimlik !== undefined
        if (parca && kaynak.index > 0) {
            parcaOdakla(kaynak.index - 1, true)
            return
        }
        let i = l.indexOf(parca ? "parcalar" : kaynak)
        if (i < 0)
            i = 0
        durakla(l[(i - 1 + l.length) % l.length], true)
    }

    // ---- kapatma ve ekleme ----
    function kapatIste(neden) {
        const k = PanelKurallari.kapatmaKarari(neden, durum, BaglantiVekili.degisti, taslakVar, taslakDegisti())
        if (k === "kapat") {
            BaglantiVekili.vazgec()   // "boş" → panel kapanır
            if (opened && durum === "bos")
                close()
        } else if (k === "sorPanel") {
            sor("panel", "")
        } else if (k === "sorTaslak") {
            sor("taslak", "")
        } else if (k === "taslagiKapat") {
            const i = Math.max(0, parcaListesi.currentIndex)
            taslaklariKapat()
            Qt.callLater(() => parcaOdakla(i, false))
        }
    }
    // Uygulama penceresi kapanıyor (Main.onClosing → Kütüphane): değişiklik ya da açık taslak varsa (eklenirken de)
    // kapanış durur ve sorulur; "At" işi bırakıp `devam`ı çağırır, "Düzenlemeye dön" panelde bırakır.
    function kapanisiDurdur(devam) {
        if (!visible || BaglantiVekili.durum === "bos")
            return false
        if (atOnayiOgesi.opened) {   // zaten soruluyor: yanıt kapanışı sürdürsün
            atOnayiOgesi.kip = "pencere"
            pencereDevam = devam
            return true
        }
        if (PanelKurallari.kapatmaKarari("pencere", BaglantiVekili.durum, BaglantiVekili.degisti, taslakVar,
                                          taslakDegisti()) !== "sorPanel")
            return false
        pencereDevam = devam
        sor("pencere", "")
        return true
    }
    // Panel açıkken yeni adres bırakıldı: değişiklik varsa sorulur ("At" yeni adresi açar), eklenirken yok sayılır,
    // yoksa yeni adres doğrudan açılır. Dönen: bırakma kabul edildi mi.
    function adresBirak(adres) {
        const k = PanelKurallari.kapatmaKarari("birakma", BaglantiVekili.durum, BaglantiVekili.degisti, taslakVar,
                                               taslakDegisti())
        if (k === "yoksay" || atOnayiOgesi.opened)
            return false
        if (k === "sorPanel") {
            bekleyenAdres = adres
            sor("birakma", "")
        } else {
            adresiAc(adres)
        }
        return true
    }
    // Panel açık kalırken yeni adres: eski iş vekilde bırakılır (önizleme silinir), panel baştan başlar.
    function adresiAc(adres) {
        taslaklariKapat()
        cikarilanlar = []
        odakSeride = ""
        oncekiOdak = null
        hazirDuyuruldu = false
        resimDuyuruldu = false
        eklemeIstendi = false
        sonAsama = ""
        yenidenBasliyor = true   // vekil önce "boş"a döner: panel kapanmaz
        BaglantiVekili.al(adres)
        durumIsle()
        if (BaglantiVekili.durum !== "bos")
            Qt.callLater(ilkOdak)
    }
    function sor(kip, kimlik) {
        oncekiOdak = govde.odaktaki()
        atOnayiOgesi.kip = kip
        atOnayiOgesi.kimlik = kimlik
        atOnayiOgesi.open()
    }
    function ekle() {
        if (!ekleEtkin)
            return
        eklemeIstendi = true
        BaglantiVekili.ekle()
    }
    function yenidenDene() {
        yenidenBasliyor = true
        hazirDuyuruldu = false
        resimDuyuruldu = false
        sonAsama = ""
        BaglantiVekili.yenidenDene()
    }

    onAboutToShow: {
        taslaklariKapat()
        basladi = false
        yenidenBasliyor = false
        eklemeIstendi = false
        hazirDuyuruldu = false
        resimDuyuruldu = false
        sonDurum = ""
        sonAsama = ""
        odakSeride = ""
        cikarilanlar = []
        pencereDevam = null
        bekleyenAdres = ""
        oncekiOdak = null
    }
    onOpened: {
        durumIsle()
        Qt.callLater(ilkOdak)
    }
    onClosed: {
        taslaklariKapat()
        if (atOnayiOgesi.visible)
            atOnayiOgesi.close()
        // Başka yoldan kapanan panel (ör. kütüphaneden çıkış) işi bırakır; eklenirken bırakmaz.
        if (durum !== "bos" && durum !== "ekleniyor")
            BaglantiVekili.vazgec()
    }

    parent: Overlay.overlay
    width: Math.min(880, Math.floor((parent ? parent.width : 880) * 0.92))
    height: Math.round((parent ? parent.height : 700) * 0.9)
    x: parent ? Math.round((parent.width - width) / 2) : 0
    y: parent ? Math.round((parent.height - height) / 2) : 0
    padding: 0
    modal: true
    focus: true
    closePolicy: Popup.NoAutoClose
    enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 150 } }
    exit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 150 } }
    Overlay.modal: Rectangle {
        color: Tema.koyu ? Qt.rgba(0, 0, 0, 0.45) : Qt.rgba(20 / 255, 32 / 255, 43 / 255, 0.22)
        Behavior on opacity { NumberAnimation { duration: 150 } }
    }
    background: CamPanel {}

    contentItem: FocusScope {
        id: govde
        Accessible.role: Accessible.Dialog
        Accessible.name: durum === "hata" ? m.BAGLANTIDAN_EKLE : m.DUZENLEME_BASLIK

        readonly property real ic: panel.width >= 700 ? 32 : 20   // iç boşluk
        function icindeOdak() {
            return govde.activeFocus
        }
        function odaktaki() {
            const w = panel.contentItem.Window.window
            return w ? w.activeFocusItem : null
        }

        Keys.onEscapePressed: (e) => { panel.kapatIste("esc"); e.accepted = true }
        Keys.onPressed: (e) => {
            if ((e.key === Qt.Key_Return || e.key === Qt.Key_Enter) && (e.modifiers & Qt.ControlModifier)) {
                panel.ekle()
                e.accepted = true
            } else if (e.key === Qt.Key_Z && (e.modifiers & Qt.ControlModifier)
                       && !(e.modifiers & Qt.ShiftModifier)) {
                panel.geriAl()
                e.accepted = true
            }
        }

        Item {   // ekran okuyucu duyuruları
            id: duyuruOgesi
            Accessible.role: Accessible.StaticText
            Accessible.name: ""
        }

        // ---- üst: başlık, alanlar, bilgi ve uyarılar ----
        Column {
            id: ust
            x: govde.ic
            y: govde.ic - 4
            width: parent.width - 2 * govde.ic
            spacing: 14

            Yazi {
                id: panelBasligi
                objectName: "panelBasligi"
                width: parent.width
                text: panel.durum === "hata" ? panel.m.BAGLANTIDAN_EKLE : panel.m.DUZENLEME_BASLIK
                baslik: true
                punto: 20
                wrapMode: Text.Wrap
                Accessible.role: Accessible.Heading
            }

            Flow {
                id: alanlar
                width: parent.width
                spacing: 14
                visible: panel.durum === "hazir" || panel.durum === "ekleniyor"
                readonly property bool yanYana: width >= 560
                Alan {
                    width: alanlar.yanYana ? (alanlar.width - alanlar.spacing) * 0.62 : alanlar.width
                    etiket: panel.m.BASLIK_ETIKETI
                    girdi: baslikAlani
                    GirdiAlani {
                        id: baslikAlani
                        objectName: "baslikAlani"
                        panelOgesi: panel
                        ad: panel.m.BASLIK_ETIKETI
                        placeholderText: panel.m.ADSIZ_YAZI
                        kaynak: BaglantiVekili.baslik
                        onYazildi: (metin) => BaglantiVekili.baslikYaz(metin)
                    }
                }
                Alan {
                    width: alanlar.yanYana ? (alanlar.width - alanlar.spacing) * 0.38 : alanlar.width
                    etiket: panel.m.YAZAR_ETIKETI
                    girdi: yazarAlani
                    GirdiAlani {
                        id: yazarAlani
                        objectName: "yazarAlani"
                        panelOgesi: panel
                        ad: panel.m.YAZAR_ETIKETI
                        kaynak: BaglantiVekili.yazar
                        onYazildi: (metin) => BaglantiVekili.yazarYaz(metin)
                    }
                }
            }

            Column {
                width: parent.width
                spacing: 6
                visible: alanlar.visible
                Yazi {
                    id: bilgiSatiri
                    objectName: "bilgiSatiri"
                    width: parent.width
                    text: BaglantiVekili.bilgiSatiri
                    punto: 13
                    color: Tema.soluk
                    elide: Text.ElideRight
                }
                UyariSatiri {
                    objectName: "uyariSatiri"
                    metin: panel.durum === "hazir" ? BaglantiVekili.hataMetni : ""
                    simge: metin === panel.m.ONIZLEME_GUNCELLENDI ? "esitle" : "kalkan"
                }
                UyariSatiri {
                    objectName: "cokUzunSatiri"
                    metin: BaglantiVekili.cokUzun ? panel.m.YAZI_COK_UZUN : ""
                    guclu: true
                }
                UyariSatiri {
                    objectName: "alinamayanSatiri"
                    metin: BaglantiVekili.alinamayanResim > 0
                           ? panel.m.RESIMLER_ALINAMADI.replace("%1", BaglantiVekili.alinamayanResim) : ""
                }
            }
        }

        // ---- okuma kâğıdı ----
        OkumaKagidi {
            id: kagit
            objectName: "onizlemeKagidi"
            x: govde.ic
            y: ust.y + ust.height + 18
            width: parent.width - 2 * govde.ic
            height: alt.y - y - 16
            visible: panel.durum !== "hata"
            clip: true

            ListView {
                id: parcaListesi
                objectName: "parcaListesi"
                readonly property real olcu: Math.min(width - 2 * kenar, 46 * Ayarlar.punto)   // okuma ölçüsü
                readonly property real kenar: kagit.width >= 640 ? 44 : 22
                anchors.fill: parent
                anchors.topMargin: 1
                anchors.bottomMargin: 1
                leftMargin: Math.round((width - olcu) / 2)
                rightMargin: width - olcu - leftMargin
                topMargin: 24
                bottomMargin: 28
                visible: panel.durum === "hazir" || panel.durum === "ekleniyor"
                model: BaglantiVekili.parcalar
                Accessible.role: Accessible.List
                Accessible.name: panel.m.DUZENLEME_BASLIK
                spacing: 6
                clip: true
                interactive: true
                keyNavigationEnabled: false
                highlightFollowsCurrentItem: false
                flickableDirection: Flickable.VerticalFlick
                boundsBehavior: Flickable.StopAtBounds
                reuseItems: false
                cacheBuffer: 800
                activeFocusOnTab: false
                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
                readonly property QtObject panelOgesi: panel   // temsilcide "panel" kendi özelliğine çözülürdü
                delegate: OnizlemeParcasi {
                    panel: parcaListesi.panelOgesi
                    width: parcaListesi.olcu
                }
            }

            // İskelet: aşama sürerken kâğıtta yazının yeri.
            Column {
                id: yukleniyorGorunumu
                objectName: "yukleniyorGorunumu"
                visible: panel.durum === "indiriliyor" || panel.durum === "ayiklaniyor" || panel.durum === "bos"
                readonly property real olcu: parcaListesi.olcu
                x: Math.round((parent.width - olcu) / 2)
                y: 32
                width: olcu
                spacing: 14
                Accessible.ignored: true
                Repeater {
                    model: [0.55, 1, 0.96, 1, 0.72, 0, 1, 0.98, 0.9, 1, 0.64]
                    Rectangle {
                        required property var modelData
                        required property int index
                        width: yukleniyorGorunumu.width * modelData
                        height: index === 0 ? 22 : modelData === 0 ? 6 : 12
                        radius: height / 2
                        color: Tema.okuyucu.cizgi   // kâğıt üstünde seçilsin (iç rengi açık temada kayboluyordu)
                        opacity: modelData === 0 ? 0 : 1
                    }
                }
            }
        }

        // ---- hata ----
        Item {
            id: hataGorunumu
            objectName: "hataGorunumu"
            x: govde.ic
            y: ust.y + ust.height + 18
            width: parent.width - 2 * govde.ic
            height: alt.y + alt.height - y
            visible: panel.durum === "hata"
            Column {
                anchors.centerIn: parent
                width: Math.min(parent.width, 480)
                spacing: 18
                Rectangle {
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: 56
                    height: 56
                    radius: 28
                    color: Tema.yuzey2
                    border.width: Tema.kalin
                    border.color: Tema.cizgi
                    Simge {
                        anchors.centerIn: parent
                        ad: "kalkan"
                        boyut: 24
                        renk: Tema.hata
                    }
                }
                Yazi {
                    id: hataMetni
                    objectName: "hataMetni"
                    width: parent.width
                    text: BaglantiVekili.hataMetni
                    punto: 15
                    satirAraligi: 1.5
                    wrapMode: Text.Wrap
                    horizontalAlignment: Text.AlignHCenter
                }
                Row {
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: 10
                    IkinciDugme {
                        id: kapatDugmesi
                        objectName: "kapatDugmesi"
                        text: panel.m.KAPAT
                        punto: 14
                        Keys.onReturnPressed: clicked()
                        Keys.onEnterPressed: clicked()
                        Keys.onTabPressed: (e) => { panel.ileri(kapatDugmesi); e.accepted = true }
                        Keys.onBacktabPressed: (e) => { panel.geri(kapatDugmesi); e.accepted = true }
                        onClicked: panel.kapatIste("vazgec")
                    }
                    Dugme {
                        id: yenidenDeneDugmesi
                        objectName: "yenidenDeneDugmesi"
                        text: panel.m.YENIDEN_DENE
                        simge: "esitle"
                        simgeBoyu: 16
                        punto: 14
                        Keys.onReturnPressed: clicked()
                        Keys.onEnterPressed: clicked()
                        Keys.onTabPressed: (e) => { panel.ileri(yenidenDeneDugmesi); e.accepted = true }
                        Keys.onBacktabPressed: (e) => { panel.geri(yenidenDeneDugmesi); e.accepted = true }
                        onClicked: panel.yenidenDene()
                    }
                }
            }
        }

        // ---- alt çubuk: aşama ve düğmeler ----
        Item {
            id: alt
            x: govde.ic
            y: parent.height - govde.ic - height + 4
            width: parent.width - 2 * govde.ic
            height: 40

            Column {
                anchors.left: parent.left
                anchors.right: dugmeler.left
                anchors.rightMargin: 20
                anchors.verticalCenter: parent.verticalCenter
                spacing: 8
                visible: panel.durum !== "hata"
                Yazi {
                    id: asamaSatiri
                    objectName: "asamaSatiri"
                    width: parent.width
                    text: BaglantiVekili.asamaMetni
                    visible: text.length > 0
                    punto: 13
                    color: Tema.soluk
                    elide: Text.ElideRight
                }
                IlerlemeCubugu {
                    id: resimIlerlemesi
                    objectName: "resimIlerlemesi"
                    width: Math.min(parent.width, 280)
                    visible: panel.durum === "hazir" && BaglantiVekili.resimToplam > 0 && asamaSatiri.text.length > 0
                    deger: BaglantiVekili.resimToplam > 0 ? BaglantiVekili.resimBitti / BaglantiVekili.resimToplam : 0
                    ad: asamaSatiri.text
                }
            }

            Row {
                id: dugmeler
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                spacing: 10
                visible: panel.durum !== "hata"
                IkinciDugme {
                    id: vazgecDugmesi
                    objectName: "vazgecDugmesi"
                    text: panel.m.VAZGEC
                    punto: 14
                    kapali: panel.durum === "ekleniyor"
                    Keys.onReturnPressed: clicked()
                    Keys.onEnterPressed: clicked()
                    Keys.onTabPressed: (e) => { panel.ileri(vazgecDugmesi); e.accepted = true }
                    Keys.onBacktabPressed: (e) => { panel.geri(vazgecDugmesi); e.accepted = true }
                    onClicked: panel.kapatIste("vazgec")
                }
                Dugme {
                    id: ekleDugmesi
                    objectName: "ekleDugmesi"
                    text: panel.m.EKLE
                    punto: 14
                    simge: panel.durum === "ekleniyor" ? "esitle" : ""
                    simgeBoyu: 16
                    simgeDonuyor: panel.durum === "ekleniyor"
                    mesgul: panel.durum === "ekleniyor"
                    kapali: !panel.ekleEtkin
                    implicitWidth: Math.max(96, implicitContentWidth + leftPadding + rightPadding)
                    Keys.onReturnPressed: clicked()
                    Keys.onEnterPressed: clicked()
                    Keys.onTabPressed: (e) => { panel.ileri(ekleDugmesi); e.accepted = true }
                    Keys.onBacktabPressed: (e) => { panel.geri(ekleDugmesi); e.accepted = true }
                    onClicked: panel.ekle()
                }
            }
        }
    }

    // Değişiklikler atılsın mı (panel) / yazılmış taslak atılsın mı (taslak). Güvenli seçenek odakta.
    IletiPenceresi {
        id: atOnayiOgesi
        objectName: "atOnayi"
        property string kip: "panel"
        property string kimlik: ""
        property bool yanitlandi: false
        baslik: panel.m.DEGISIKLIKLER_ATILSIN_MI
        onAboutToShow: yanitlandi = false
        onOpened: Qt.callLater(() => atDuzenlemeyeDon.forceActiveFocus(Qt.TabFocusReason))
        onClosed: {
            if (yanitlandi)
                return
            panel.pencereDevam = null
            panel.bekleyenAdres = ""
            panel.odakGeriVerGec()
        }
        function at() {
            yanitlandi = true
            close()
            if (kip === "panel" || kip === "pencere") {
                const devam = kip === "pencere" ? panel.pencereDevam : null
                panel.pencereDevam = null
                panel.taslaklariKapat()
                BaglantiVekili.vazgec()
                if (panel.opened && BaglantiVekili.durum === "bos")
                    panel.close()
                if (devam)
                    Qt.callLater(devam)
            } else if (kip === "birakma") {
                const adres = panel.bekleyenAdres
                panel.bekleyenAdres = ""
                panel.adresiAc(adres)
            } else {
                const i = kimlik ? panel.parcaSirasi(kimlik) : Math.max(0, parcaListesi.currentIndex)
                if (kimlik)
                    panel.taslakKapat(kimlik)
                else
                    panel.taslaklariKapat()
                panel.oncekiOdak = null
                Qt.callLater(() => panel.parcaOdakla(i, false))
            }
        }
        dugmeler: [
            IkinciDugme {
                id: atDugmesi
                objectName: "atDugmesi"
                text: panel.m.AT
                punto: 14
                Keys.onReturnPressed: clicked()
                Keys.onEnterPressed: clicked()
                onClicked: atOnayiOgesi.at()
            },
            Dugme {
                id: atDuzenlemeyeDon
                objectName: "duzenlemeyeDonDugmesi"
                text: panel.m.DUZENLEMEYE_DON
                punto: 14
                Keys.onReturnPressed: clicked()
                Keys.onEnterPressed: clicked()
                onClicked: atOnayiOgesi.close()
            }
        ]
    }

    // ================= bileşenler =================

    component Alan: Column {
        id: alan
        property string etiket
        property Item girdi
        default property alias icerik: kutu.data
        spacing: 6
        Yazi {
            width: parent.width
            text: alan.etiket
            punto: 13
            agirlik: 600
            elide: Text.ElideRight
            Accessible.ignored: true   // ad girdinin kendisinde
        }
        Rectangle {
            id: kutu
            readonly property bool odakta: alan.girdi !== null && alan.girdi.activeFocus
            width: parent.width
            height: 42
            radius: Tema.yaricap
            color: Tema.yuzey
            border.width: odakta ? Tema.kalin + 1 : Tema.kalin
            border.color: odakta ? Tema.vurgu : Tema.cizgi
            antialiasing: true
        }
    }

    // Kütüphanedeki bilgi alanları gibi: 200 bayt sınırı (KitapVekili.bilgiAlaniSigdir), yön içerikten. Ekle sürerken
    // salt okunur (Android gibi; son denetim I1): vekil o sırada yazılanı almaz, gösterilen = eklenen. Odak kalır.
    component GirdiAlani: TextField {
        id: girdi
        property QtObject panelOgesi   // satır içi bileşen dış kimliklere erişemez
        property string ad
        property string kaynak
        property string oncekiMetin: ""
        signal yazildi(string metin)
        anchors.fill: parent
        leftPadding: 14
        rightPadding: 14
        topPadding: 0
        bottomPadding: 0
        verticalAlignment: TextInput.AlignVCenter
        readOnly: panelOgesi !== null && panelOgesi.durum !== "hazir"
        color: readOnly ? Tema.soluk : Tema.murekkep
        placeholderTextColor: Tema.soluk
        selectionColor: Tema.boya
        selectedTextColor: Tema.murekkep
        font.family: Tema.arayuzAilesi
        font.pixelSize: 15
        font.variableAxes: { "wght": 400 }
        selectByMouse: true
        background: null
        Accessible.name: ad
        Component.onCompleted: { oncekiMetin = kaynak; text = kaynak }
        onKaynakChanged: if (!activeFocus && kaynak !== text) { oncekiMetin = kaynak; text = kaynak }
        onTextChanged: {
            if (text === oncekiMetin)
                return
            const s = KitapVekili.bilgiAlaniSigdir(oncekiMetin, text)
            oncekiMetin = s.metin
            if (s.metin !== text) {
                text = s.metin
                if (s.imlec >= 0)
                    cursorPosition = s.imlec
            }
        }
        onTextEdited: girdi.yazildi(text)
        Keys.onTabPressed: (e) => { panelOgesi.ileri(girdi); e.accepted = true }
        Keys.onBacktabPressed: (e) => { panelOgesi.geri(girdi); e.accepted = true }
    }

    component UyariSatiri: Row {
        id: us
        property string metin
        readonly property string text: metin
        property bool guclu: false
        property string simge: "kalkan"
        width: parent ? parent.width : 0
        spacing: 8
        visible: metin.length > 0
        Simge {
            id: usSimge
            y: 1
            ad: us.simge
            boyut: 15
            renk: us.guclu ? Tema.hata : Tema.soluk
        }
        Yazi {
            width: us.width - usSimge.width - us.spacing
            text: us.metin
            punto: 13
            agirlik: us.guclu ? 600 : 400
            color: us.guclu ? Tema.hata : Tema.soluk
            wrapMode: Text.Wrap
        }
    }
}
