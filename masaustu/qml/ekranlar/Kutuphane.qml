import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts
import KelamOkur

// Kütüphane (tuvaldeki EkranKutuphane): üst çubuk (Okur, menü, arama, Ayarlar), "Okumaya devam et" cam paneli,
// "Rafım" + süzgeçler, raf başlıklı kapak ızgarası (grid-template-columns: repeat(auto-fill, minmax(150px, 1fr));
// gap 24). Tuvalde olmayan eklemeler (K14): raf başlıkları, Ayarlar düğmesi, gerçek kapak resimleri, sonda Kitaplarım
// rafı (eklenen kitaplar: kartta biçim rozeti; açılamayan kitabın kapağı perdeli, durum satırında hazırlığı).
//
// Izgara sanallaştırılmıştır: ListView, KutuphaneModeli.satirlar'ın (raf başlığı / `sutun`'luk kitap satırı)
// yalnız görünen satırlarını kurar; "Okumaya devam et" ve "Rafım" ListView başlığındadır (sayfa gibi kayar).
// Üst çubuk sabittir; liste onun altından başlar (cam yalnız arka planı bulanıklaştırır, içeriği değil).
// Kitap ekleme (Task 9): üst çubukta "Kitap ekle", ekranın her yerine dosya bırakma, KitapEklemeSeridi, onay penceresi,
// eklenen kitabın kart menüsü. "Kitap ekle" önce Kitap ekle penceresini açar (Markdown M11: "Dosya seç…" + yapay zekâ
// yönergesi); bırakılan dosyalar pencere açılmadan doğrudan eklenir. KitapVekili'nin bildirimleri burada gösterilir: Kütüphane uygulama boyunca yığının
// dibindedir, öbür ekranlar üstüne açılır.
// Grupla paylaşma (Aşama 4): Kitaplarım'dan sonra "Gruptan" rafı (başkalarının paylaştığı kitaplar; kartta "Kitaplığıma
// ekle", karta basmak okumayı açmaz), kart menüsünde "Grupla paylaş" / "Paylaşmayı bırak", paylaşılan kartta rozet.
// Ekran açılınca (ve yığında yeniden öne gelince) Gruptan listesi istenir (servis en çok 10 sn'de bir sunucuya gider).
// Listenin başında, kitap aramasından ayrı "Sözlüğe sor" alanı (SozlugeSorAlani; Ctrl+K): okuma ekranındaki sözlük kutusu, maddeyi bu
// ekranın büyük penceresi açar.
// Ekran adları (aramaEkrani, okumaEkrani, ayarlarEkrani) Gezgin'e gider; sınamalar Component verebilir.
Item {
    id: ekran
    objectName: "kutuphaneEkrani"

    property var aramaEkrani: "Arama"
    property var okumaEkrani: "Okuma"
    property var ayarlarEkrani: "AyarlarEkrani"
    property var kelimelerEkrani: "Kelimeler"
    property var notlarEkrani: "Notlar"
    property var planEkrani: "Plan"
    property var ormanEkrani: "Orman"
    readonly property alias model: kutuphane
    readonly property alias kitapSecici: kitapSeciciOgesi
    readonly property alias kitapEklePenceresi: kitapEklePenceresiOgesi
    readonly property alias baglantiPaneli: baglantiPaneliOgesi
    readonly property alias kitapOnayPenceresi: kitapOnayPenceresiOgesi
    readonly property alias kitapMenusu: kitapMenusuOgesi
    readonly property alias kitapSilPenceresi: kitapSilPenceresiOgesi
    readonly property alias asilKaydetPenceresi: asilKaydetPenceresiOgesi
    readonly property alias uzerineYazPenceresi: uzerineYazPenceresiOgesi
    readonly property alias paylasPenceresi: paylasPenceresiOgesi
    readonly property alias birakPenceresi: birakPenceresiOgesi
    readonly property alias bilgiPenceresi: bilgiPenceresiOgesi
    readonly property alias buyukPencere: buyukPencereOgesi

    Component.onCompleted: KitapVekili.grubuYenile()
    StackView.onActivated: {
        KitapVekili.grubuYenile()
        Qt.callLater(ekran.eklenenKitabaGec)
    }

    // Gruptan klavyeyle eklenen kitap: kartı raftan kalkınca odak Kitaplarım'daki yeni kartına geçer (pencere köküne
    // düşmez). Kayıt eşitlemeyle gelir; model güncellendikten sonra (callLater) bakılır.
    property string eklenenOdak: ""
    function eklenenOdagiVer() {
        const kimlik = eklenenOdak
        if (kimlik.length === 0)
            return
        const satir = kutuphane.kitapSatiri(kimlik)
        if (satir < 0)
            return
        liste.positionViewAtIndex(satir, ListView.Contain)
        liste.konumla(satir, ListView.Contain)
        const ara = (o) => {
            if (o.havuzda === true)
                return null
            if (o.objectName === "kart_" + kimlik)
                return o
            for (let i = 0; i < o.children.length; ++i) {
                const b = ara(o.children[i])
                if (b)
                    return b
            }
            return null
        }
        const kart = liste.itemAtIndex(satir) ? ara(liste.itemAtIndex(satir)) : null
        if (!kart)
            return   // kayıt henüz gelmedi (kart Gruptan'da)
        eklenenOdak = ""
        kart.forceActiveFocus(Qt.TabFocusReason)
    }
    Connections {
        target: KitapVekili
        enabled: ekran.eklenenOdak.length > 0
        function onOgelerDegisti() { Qt.callLater(ekran.eklenenOdagiVer) }
        function onGrupKitaplariDegisti() { Qt.callLater(ekran.eklenenOdagiVer) }
        // A4 I1 (T6 N1): ekleme düştüyse (ağ, 404, onay reddi) hedef kalmaz; kitap sonra başka yoldan gelince odak atlamaz.
        function onGruptanEklemeBitti(kimlik, eklendi) {
            if (!eklendi && kimlik === ekran.eklenenOdak)
                ekran.eklenenOdak = ""
        }
    }

    // Tuval ölçüleri: main padding 36px 40px; bölümler arası 32; ızgara aralığı 24, en az 150 px sütun.
    readonly property real yanBosluk: 40
    readonly property real izgaraAraligi: 24
    readonly property real enAzSutun: 150
    readonly property real icGenislik: Math.max(enAzSutun, width - 2 * yanBosluk)
    readonly property int sutun: Math.max(1, Math.floor((icGenislik + izgaraAraligi) / (enAzSutun + izgaraAraligi)))
    readonly property real hucreGenisligi: (icGenislik - (sutun - 1) * izgaraAraligi) / sutun

    function kitapAc(kimlik) {
        const neden = KitapVekili.acilmazNedeni(kimlik)   // ör. "Okumaya devam et"teki kitabın açılış denetimi sürüyor
        if (neden.length > 0)
            Bildirim.goster(neden, 4000)
        else
            Gezgin.ac(okumaEkrani, { kitap: kimlik })
    }
    // Karta basıldı: eklenen kitap bu cihazda hazır değilse nedeni söylenir.
    function kartAc(kitap) {
        if (kitap.acilabilir)
            kitapAc(kitap.kimlik)
        else
            Bildirim.goster(kitap.hata || KitapVekili.metinler.HENUZ_HAZIR_DEGIL, kitap.hata ? 4000 : 0)
    }
    // Kitap ekleme. Eşitleme kapalıyken Kitap ekle penceresi de dosya seçici de hiç açılmaz.
    function eklenebilir() {
        if (!KitapVekili.eklenebilir)
            Bildirim.goster(KitapVekili.metinler.ESITLEME_KAPALI, 4000)
        return KitapVekili.eklenebilir
    }
    function kitapSec() {
        if (eklenebilir())
            kitapEklePenceresiOgesi.open()
    }
    // Bağlantıdan ekle (MD9): adres Kitap ekle penceresinden ya da bırakılan https adresinden; akış BaglantiVekili'nde,
    // son düzenleme paneli gösterir.
    function baglantiAc(adres) {
        if (!eklenebilir())
            return
        BaglantiVekili.al(adres)
        baglantiPaneliOgesi.open()
    }
    // Pencere kapanıyor (Main.onClosing): açık panelde değişiklik varsa kapanış durur, panel sorar; `devam` kapanışı
    // sürdürür.
    function kapanisiDurdur(devam) {
        return baglantiPaneliOgesi.kapanisiDurdur(devam)
    }
    // Seçilen ya da bırakılan dosyalar sırayla kuyruğa girer; desteklenmeyen her dosya bildirilir. PDF'i yalnız sunucu
    // sahibi ekler (S37): bırakılanlarda PDF varsa bir kez, adsız söylenir; öteki dosyalar yüklenir.
    function kitaplariEkle(adresler) {
        if (adresler.length === 0 || !eklenebilir())
            return
        let pdfSoylendi = false
        for (const a of adresler) {
            if (/^file:.*\.(epub|txt|md|markdown|textpack|zip)$/i.test(String(a))) {
                KitapVekili.ekle(a)
            } else if (/^file:.*\.pdf$/i.test(String(a))) {
                if (!pdfSoylendi)
                    Bildirim.goster(KitapVekili.metinler.PDF_YALNIZ_SAHIP, 5000)
                pdfSoylendi = true
            } else {
                Bildirim.goster(KitapVekili.dosyaHatasi(a, KitapVekili.metinler.BICIM_DESTEKLENMIYOR), 4000)
            }
        }
    }
    // Silme ve aslını indirme sunucu ister; eklemedekinden ayrı metin.
    function sunucuVar() {
        if (!KitapVekili.eklenebilir)
            Bildirim.goster(KitapVekili.metinler.ESITLEME_GEREKLI, 4000)
        return KitapVekili.eklenebilir
    }
    // Kaydetme penceresinin sonucu: uzantısı silinmiş ada uzantı eklenir; o adda dosya varsa önce sorulur.
    function asilSecildi(secilen) {
        const hedef = KitapVekili.asilHedefi(kitapMenusuOgesi.kitap.kimlik, secilen)
        if (!hedef.uzerineYazar)
            return asliniKaydet(hedef.adres)
        uzerineYazPenceresiOgesi.hedef = hedef.adres
        uzerineYazPenceresiOgesi.dosyaAdi = hedef.ad
        uzerineYazPenceresiOgesi.open()
    }
    function asliniKaydet(dosya) { KitapVekili.asliniIndir(kitapMenusuOgesi.kitap.kimlik, dosya) }
    function ara(sorgu) {
        const s = sorgu.trim()
        if (s.length > 0)
            Gezgin.ac(aramaEkrani, { sorgu: s })
    }
    function ayarlariAc() { Gezgin.ac(ayarlarEkrani) }
    function kelimeleriAc() { Gezgin.ac(kelimelerEkrani) }
    // Notlar: kitap verilmez (varsayılan: işaretli kitaplardan son okunan).
    function notlariAc() { Gezgin.ac(notlarEkrani, { kitap: "" }) }
    function planiAc() { Gezgin.ac(planEkrani) }
    function ormaniAc() { Gezgin.ac(ormanEkrani) }
    function sozlukteAra() { sozlukAramaKutusu.ac() }

    KutuphaneModeli {
        id: kutuphane
        sutun: ekran.sutun
        // Sütun, eşitleme ve raf değişiklikleri satırları artımlı değiştirir; en üstte görünen kitap yerinde tutulur.
        onSatirlarDegisecek: liste.capaAl()
        onSatirlarDegisti: {
            liste.capaUygula()
            Qt.callLater(ekran.eklenenKitabaGec)
        }
    }

    Connections {
        target: KitapVekili
        function onBildirim(metin) { Bildirim.goster(metin, 4000) }   // KitapVekili::ILETI_SURESI_MS
        function onSonEklenenDegisti() { Qt.callLater(ekran.eklenenKitabaGec) }
    }
    // Ekrandaki ileti değişti (her kaynaktan: vekil, yer imi, eşitleme, işaret): "eklendi" iletisinin yerini başka ileti
    // aldıysa sonraki birleşik ileti eski adları anmaz (eşlik düzeltme m7).
    Connections {
        target: Bildirim
        function onMetinChanged() { KitapVekili.iletiGosterildi(Bildirim.metin) }
    }

    // M13 (Android'de Kitaplarım sekmesine geçiş): az önce eklenen kitabın kartı rafta görününce liste ona kayar ve
    // bekleyenlerin hepsi görülmüş sayılır. Kütüphane önde değilken, bir pencere ya da menü açıkken ya da kitap bu
    // süzgeçte yokken geçilmez; süre dolunca KitapVekili "Kitaplarım'a eklendi" der.
    function pencereAcik() {
        return kitapMenusuOgesi.visible || kitapOnayPenceresiOgesi.visible || kitapSilPenceresiOgesi.visible
               || paylasPenceresiOgesi.visible || birakPenceresiOgesi.visible || uzerineYazPenceresiOgesi.visible
               || bilgiPenceresiOgesi.visible || kitapEklePenceresiOgesi.visible
               || kitapSeciciOgesi.visible || asilKaydetPenceresiOgesi.visible || birakma.containsDrag
               || baglantiPaneliOgesi.visible || sozlukAramaKutusu.visible || buyukPencereOgesi.visible
    }
    function eklenenKitabaGec() {
        const kimlik = KitapVekili.sonEklenen
        if (kimlik.length === 0 || pencereAcik()
                || (ekran.StackView.view !== null && ekran.StackView.status !== StackView.Active))
            return
        const satir = kutuphane.kitapSatiri(kimlik)
        if (satir < 0)
            return
        // Uzaktaki satırların yüksekliği tahmindir: satır kurulunca konum bir kez daha düzeltilir.
        liste.positionViewAtIndex(satir, ListView.Center)
        liste.forceLayout()
        liste.positionViewAtIndex(satir, ListView.Center)
        liste.konumla(satir, ListView.Center)
        KitapVekili.sonEklenenGoruldu()
    }

    Shortcut {
        // StandardKey.Preferences Linux'ta çoğu masaüstünde boş (GNOME) ya da Ctrl+Shift+, (KDE): Ctrl+, eklenir.
        sequences: Qt.platform.os === "osx" ? [StandardKey.Preferences] : [StandardKey.Preferences, "Ctrl+,"]
        enabled: ekran.StackView.view === null || ekran.StackView.status === StackView.Active
        onActivated: ekran.ayarlariAc()
    }
    Shortcut {
        sequence: "Ctrl+K"
        enabled: ekran.visible && (ekran.StackView.view === null || ekran.StackView.status === StackView.Active)
        onActivated: ekran.sozlukteAra()
    }

    // ---- Üst çubuk ----
    UstCubuk {
        id: ust
        z: 2
        width: parent.width
        ustBosluk: 18
        yanBosluk: 40

        RowLayout {
            width: parent.width
            spacing: 24

            Yazi {
                text: "Okur"
                baslik: true
                punto: 26
                color: Tema.ustYazi
                Accessible.role: Accessible.Heading
            }

            Row {
                // tuvalde <nav>: öğeler üstten hizalı, aralık 20, 15 px
                spacing: 20
                Layout.alignment: Qt.AlignVCenter
                Accessible.role: Accessible.MenuBar
                Accessible.name: "Ana menü"

                Column {
                    spacing: 3   // padding-bottom 3 + border-bottom 2 vurgu
                    Accessible.role: Accessible.MenuItem
                    Accessible.name: "Kütüphane"
                    Accessible.selected: true
                    Yazi { id: etkinMenu; text: "Kütüphane"; punto: 15; agirlik: 700; color: Tema.ustYazi }
                    Rectangle { width: etkinMenu.width; height: 2; color: Tema.vurgu }
                }
                // Kelimeler ekranı (Task 9).
                Item {
                    id: kelimelerMenusu
                    objectName: "kelimelerMenusu"
                    implicitWidth: kelimelerYazisi.implicitWidth
                    implicitHeight: kelimelerYazisi.implicitHeight
                    activeFocusOnTab: true
                    Accessible.role: Accessible.MenuItem
                    Accessible.name: "Kelimeler"
                    Accessible.onPressAction: ekran.kelimeleriAc()
                    Keys.onReturnPressed: ekran.kelimeleriAc()
                    Keys.onEnterPressed: ekran.kelimeleriAc()
                    Keys.onSpacePressed: ekran.kelimeleriAc()
                    Yazi {
                        id: kelimelerYazisi
                        text: "Kelimeler"
                        punto: 15
                        color: kelimelerFare.containsMouse ? Tema.vurgu : Tema.ustYazi
                    }
                    MouseArea {
                        id: kelimelerFare
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: ekran.kelimeleriAc()
                    }
                    Rectangle {   // klavye odağı
                        anchors.fill: parent
                        anchors.margins: -3
                        radius: 4
                        color: "transparent"
                        border.width: 2
                        border.color: Tema.vurgu
                        visible: kelimelerMenusu.activeFocus
                    }
                }
                // Notlar ekranı (okuma araçları Task 7).
                Item {
                    id: notlarMenusu
                    objectName: "notlarMenusu"
                    implicitWidth: notlarYazisi.implicitWidth
                    implicitHeight: notlarYazisi.implicitHeight
                    activeFocusOnTab: true
                    Accessible.role: Accessible.MenuItem
                    Accessible.name: "Notlar"
                    Accessible.onPressAction: ekran.notlariAc()
                    Keys.onReturnPressed: ekran.notlariAc()
                    Keys.onEnterPressed: ekran.notlariAc()
                    Keys.onSpacePressed: ekran.notlariAc()
                    Yazi {
                        id: notlarYazisi
                        text: "Notlar"
                        punto: 15
                        color: notlarFare.containsMouse ? Tema.vurgu : Tema.ustYazi
                    }
                    MouseArea {
                        id: notlarFare
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: ekran.notlariAc()
                    }
                    Rectangle {   // klavye odağı
                        anchors.fill: parent
                        anchors.margins: -3
                        radius: 4
                        color: "transparent"
                        border.width: 2
                        border.color: Tema.vurgu
                        visible: notlarMenusu.activeFocus
                    }
                }
                // Plan ekranı (okuma araçları Task 11).
                Item {
                    id: planMenusu
                    objectName: "planMenusu"
                    implicitWidth: planYazisi.implicitWidth
                    implicitHeight: planYazisi.implicitHeight
                    activeFocusOnTab: true
                    Accessible.role: Accessible.MenuItem
                    Accessible.name: "Plan"
                    Accessible.onPressAction: ekran.planiAc()
                    Keys.onReturnPressed: ekran.planiAc()
                    Keys.onEnterPressed: ekran.planiAc()
                    Keys.onSpacePressed: ekran.planiAc()
                    Yazi {
                        id: planYazisi
                        text: "Plan"
                        punto: 15
                        color: planFare.containsMouse ? Tema.vurgu : Tema.ustYazi
                    }
                    MouseArea {
                        id: planFare
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: ekran.planiAc()
                    }
                    Rectangle {   // klavye odağı
                        anchors.fill: parent
                        anchors.margins: -3
                        radius: 4
                        color: "transparent"
                        border.width: 2
                        border.color: Tema.vurgu
                        visible: planMenusu.activeFocus
                    }
                }
                // Orman ekranı (masaüstü Orman Task 12).
                MenuOgesi {
                    objectName: "ormanMenusu"
                    metin: "Orman"
                    onSecildi: ekran.ormaniAc()
                }
            }

            Item { Layout.fillWidth: true }

            AramaAlani {
                id: arama
                objectName: "kutuphaneAramasi"
                Layout.preferredWidth: 350
                Layout.maximumWidth: 350
                Layout.minimumWidth: 200
                Layout.fillWidth: true   // dar pencerede düğmelere yer açar
                yerTutucu: "Kitap ya da cümle ara"
                ad: "Kütüphanede ara"
                onKabul: (metin) => ekran.ara(metin)
            }

            IkinciDugme {
                id: kitapEkleDugmesi
                objectName: "kitapEkleDugmesi"
                readonly property string ad: KitapVekili.metinler.KITAP_EKLE
                simge: "ekle"
                text: ekran.width >= 1120 ? ad : ""   // dar pencerede yalnız simge
                yukseklik: arama.height
                punto: 14
                Accessible.name: ad
                ToolTip.visible: hovered && text.length === 0
                ToolTip.delay: 600
                ToolTip.text: ad
                onClicked: ekran.kitapSec()
            }

            IkinciDugme {
                objectName: "ayarlarDugmesi"
                simge: "ayarlar"
                yukseklik: arama.height
                Accessible.name: "Ayarlar"
                ToolTip.visible: hovered
                ToolTip.delay: 600
                ToolTip.text: "Ayarlar"
                onClicked: ekran.ayarlariAc()
            }
        }
    }

    KitapEklemeSeridi {
        id: serit
        anchors.top: ust.bottom
        width: parent.width
        yanBosluk: ekran.yanBosluk
        z: 1
    }

    // ---- İçerik ----
    ListView {
        id: liste
        objectName: "kitapListesi"
        anchors.top: serit.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        clip: true
        model: kutuphane.satirlar
        reuseItems: true
        // Önbellek tamponu yok: tampondaki satırlar eşzamansız kurulur ve Qt 6.8'de süzgeç değişince (model
        // sıfırlanırken) kurulumu iptal edilen satır "DelegateModel::cancel: index out range" uyarısı veriyordu
        // (ev sunucusunda yeniden üretildi). Kaydırma ölçüsü tamponsuz da akıcı (rapor).
        cacheBuffer: 0
        boundsBehavior: Flickable.StopAtBounds
        keyNavigationEnabled: false

        // Başlık (devam paneli) yüklemeden sonra büyüyünce ListView eski contentY'de kalır ve başlığın üstü
        // kesilir: görünümün üstü başlığın içindeyse başa dönülür (aşağıdaysa içerik zaten yerinde kalır).
        function basaDon() {
            if (headerItem && contentY < originY + headerItem.height)
                positionViewAtBeginning()
        }
        // Başlık [fark] kadar kısaldı (ipucu kapanıyor; canlandırmanın her karesinde). Başlık ilk satıra göre konumlanır:
        // kısalınca üstü içerikte aşağı kayar. Kısalma başında görünümün üstü başlığın içindeyse (en üstte değil: orada
        // ListView görünümü kendisi başta tutar) başlığın üstü görünüme göre yerinde tutulur ("Rafım" atlamaz, altındaki
        // raflar yukarı gelir). Görünüm başlığın altındaysa satırlar yerinden oynamaz, dokunulmaz. Karar kısalmanın
        // başında bir kez verilir; konum her karede başlığın üstünden yeniden hesaplanır (yuvarlama birikmez).
        // ListView başlığın boy değişimine bizden önce tepki verir (görünüm başlığın yeni üstünün üstünde kalırsa onu
        // oraya çeker): değişimden önceki uzaklık, başlık boyu sabitken izlenir.
        property real kisalmaUstu: NaN   // kısalma sürerken görünümün başlığın üstüne uzaklığı; < 0: tutulmuyor
        property real ustUzak: 0          // contentY - başlığın üstü (başlık boyu değişmezken)
        property real izlenenBaslik: -1   // ustUzak ölçülürken başlığın boyu
        function ustUzakOlc() {
            if (headerItem) {
                izlenenBaslik = headerItem.height
                ustUzak = contentY - headerItem.y
            }
        }
        onContentYChanged: {
            if (headerItem && headerItem.height === izlenenBaslik && isNaN(kisalmaUstu))
                ustUzak = contentY - headerItem.y
        }
        function baslikKisaldi(fark) {
            if (isNaN(kisalmaUstu)) {
                const eskiBoy = headerItem.height + fark
                kisalmaUstu = izlenenBaslik === eskiBoy && ustUzak > 0.5 && ustUzak < eskiBoy ? ustUzak : -1
            }
            kisalmaBitti.restart()
            if (kisalmaUstu >= 0)
                contentY = Math.max(originY, Math.min(headerItem.y + kisalmaUstu, originY + contentHeight - height))
        }
        Timer {
            id: kisalmaBitti
            interval: 300
            onTriggered: {
                liste.kisalmaUstu = NaN
                liste.ustUzakOlc()
            }
        }
        // Az önce bir karta konumlanıldıysa (eklenen kitaba geçiş, Gruptan'dan eklenen kartın odağı) başlık boyu
        // değişince konum bir kez daha uygulanır (A1 kapanış m1(b)); kullanıcı kaydırınca ya da kısa süre sonra unutulur.
        property int konumSatiri: -1
        property int konumKipi: ListView.Contain
        function konumla(satir, kip) {
            konumSatiri = satir
            konumKipi = kip
            konumUnutma.restart()
        }
        function konumuYinele() {
            if (konumSatiri >= 0 && konumSatiri < count)
                positionViewAtIndex(konumSatiri, konumKipi)
        }
        onMovementStarted: konumSatiri = -1
        Timer {
            id: konumUnutma
            interval: 1000
            onTriggered: liste.konumSatiri = -1
        }

        // Kaydırma çapası: en üstte görünen satırın (başlıksa sonrakinin) ilk kitabı, görünümün o satıra göre kayması
        // ve çapa kitabı kaybolursa yerine geçecek adaylar (o satırın ve sonraki iki satırın kitapları). Satırlar
        // değişince ilk görünen adayın satırı aynı kaymayla en üste getirilir; satır ve konum değişmediyse görünüme
        // dokunulmaz (süren kaydırma durmaz).
        property var capa: null
        function capaAl() {
            capa = null
            const satir = indexAt(1, contentY + 1)
            if (satir < 0)
                return   // üstte başlık (devam paneli / Rafım) var: içerik yerinde kalır
            const kimlik = kutuphane.satirKitabi(satir)
            const kitapSatiri = kutuphane.kitapSatiri(kimlik)
            const oge = itemAtIndex(kitapSatiri)
            if (kimlik.length > 0 && oge)
                capa = { adaylar: kutuphane.satirKitaplari(kitapSatiri, 3), satir: kitapSatiri, y: oge.y,
                         kayma: contentY - oge.y }
        }
        function capaUygula() {
            const c = capa
            capa = null
            if (!c)
                return
            let satir = -1
            for (let i = 0; i < c.adaylar.length && satir < 0; ++i)
                satir = kutuphane.kitapSatiri(c.adaylar[i])
            if (satir < 0)
                return   // adayların hiçbiri görünmüyor
            const once = itemAtIndex(satir)
            if (satir === c.satir && once && once.y === c.y)
                return   // yerinde
            positionViewAtIndex(satir, ListView.Beginning)
            const oge = itemAtIndex(satir)
            if (oge)
                contentY = Math.max(originY, Math.min(oge.y + c.kayma, originY + contentHeight - height))
        }

        ScrollBar.vertical: ScrollBar {
            id: kaydirma
            policy: ScrollBar.AsNeeded
            contentItem: Rectangle {
                implicitWidth: 6
                radius: 3
                color: Tema.soluk
                opacity: kaydirma.pressed ? 0.6 : kaydirma.active ? 0.4 : 0
                Behavior on opacity { NumberAnimation { duration: 200 } }
            }
        }

        header: Column {
            readonly property alias sozlugeSor: sozlugeSorAlani
            width: liste.width
            // Büyüyünce başa dönülür (devam paneli yüklendi); kısalınca (ipucu kapandı) görünüm yerinde tutulur ve
            // az önce konumlanan kart yeniden konumlanır (A1 kapanış m1).
            property real oncekiYukseklik: 0
            onHeightChanged: {
                const fark = height - oncekiYukseklik
                oncekiYukseklik = height
                if (fark > 0)
                    Qt.callLater(liste.basaDon)
                else if (fark < 0)
                    liste.baslikKisaldi(-fark)
                if (isNaN(liste.kisalmaUstu))
                    Qt.callLater(liste.ustUzakOlc)
                Qt.callLater(liste.konumuYinele)
            }
            topPadding: 28
            bottomPadding: 18   // Rafım bölümünün içi: başlık satırı ile ızgara arası
            spacing: 32

            SozlugeSorAlani {
                id: sozlugeSorAlani
                x: ekran.yanBosluk
                width: liste.width - 2 * ekran.yanBosluk
                onClicked: ekran.sozlukteAra()
            }

            // "Okumaya devam et" (section style panel; padding 28, gap 28; content-box: 172 + 56 + 2 = 230)
            CamPanel {
                id: devamPaneli
                objectName: "devamPaneli"
                readonly property var devam: kutuphane.devam
                x: ekran.yanBosluk
                width: liste.width - 2 * ekran.yanBosluk
                height: 172 + 56 + 2 * Tema.kalin
                visible: devam.kimlik !== undefined
                Accessible.role: Accessible.Grouping
                Accessible.name: "Okumaya devam et"

                RowLayout {
                    x: 28 + Tema.kalin
                    y: 28 + Tema.kalin
                    width: parent.width - 2 * x
                    height: 172
                    spacing: 28

                    Kapak {
                        Layout.preferredWidth: 120
                        Layout.preferredHeight: 172
                        kaynak: devamPaneli.devam.kapak || ""
                        baslik: devamPaneli.devam.baslik || ""
                        yazar: devamPaneli.devam.yazar || ""
                        yazarSatiri: 2
                        sira: 0   // tuvalde kapak0
                        baslikPunto: 22
                        dikeyBosluk: 16
                        yatayBosluk: 14
                    }

                    ColumnLayout {
                        // İç düzen varsayılanı fillHeight: true; 172'ye gerilip boşluğu satırlar arasına dağıtıyordu.
                        Layout.fillWidth: true
                        Layout.fillHeight: false
                        Layout.alignment: Qt.AlignVCenter
                        Layout.minimumWidth: 200
                        spacing: 10
                        Yazi {
                            text: "OKUMAYA DEVAM ET"
                            punto: 13
                            agirlik: 700
                            harfAraligi: 0.08
                            color: Tema.soluk
                            Accessible.role: Accessible.Heading
                        }
                        Yazi {
                            objectName: "devamBasligi"
                            Layout.fillWidth: true
                            text: devamPaneli.devam.satir1 || ""
                            baslik: true
                            punto: 34
                            satirAraligi: 1.1
                            elide: Text.ElideRight
                        }
                        Yazi {
                            objectName: "devamSatiri"
                            Layout.fillWidth: true
                            text: devamPaneli.devam.satir2 || ""
                            punto: 14
                            color: Tema.soluk
                            elide: Text.ElideRight
                        }
                        IlerlemeCubugu {
                            Layout.fillWidth: true
                            Layout.maximumWidth: 420
                            kalinlik: 6
                            deger: devamPaneli.devam.ilerleme || 0
                            ad: "İlerleme"
                        }
                    }

                    Dugme {
                        objectName: "devamDugmesi"
                        text: "Devam et"
                        yukseklik: 48
                        yatayBosluk: 26
                        punto: 15
                        agirlik: 700
                        onClicked: ekran.kitapAc(devamPaneli.devam.kimlik)
                    }
                }
            }

            Column {   // Rafım satırı ve altında (boş rafta) ipucu; ipucunun üst boşluğu kendisinde (kapalıyken yer yok)
                width: liste.width

                // "Rafım" + süzgeçler (gap 10; başlığın sağ boşluğu 12; düğmeler 34 px, 0 14px, 13 px)
                Row {
                    x: ekran.yanBosluk
                    spacing: 10

                    Yazi {
                        anchors.verticalCenter: parent.verticalCenter
                        width: implicitWidth + 12
                        text: "Rafım"
                        baslik: true
                        punto: 26
                        Accessible.role: Accessible.Heading
                    }
                    Repeater {
                        model: [{ ad: "Tümü", suzgec: "tumu" }, { ad: "Okunuyor", suzgec: "okunuyor" },
                                { ad: "Bitenler", suzgec: "bitenler" }]
                        DugmeTemeli {
                            required property var modelData
                            objectName: "suzgec_" + modelData.suzgec
                            birincil: kutuphane.suzgec === modelData.suzgec
                            text: modelData.ad
                            yukseklik: 34
                            Accessible.role: Accessible.RadioButton
                            Accessible.checked: birincil
                            onClicked: kutuphane.suzgec = modelData.suzgec
                        }
                    }
                    SolukOge {
                        objectName: "solukSirada"
                        IkinciDugme { text: "Sırada"; yukseklik: 34 }
                    }
                }

                KitaplarimIpucu {
                    x: ekran.yanBosluk
                    width: liste.width - 2 * ekran.yanBosluk
                    acik: KitapVekili.rafIpucu && kutuphane.suzgec === "tumu"
                    onEkle: ekran.kitapSec()
                    onOdakBirakilmali: kitapEkleDugmesi.forceActiveFocus(Qt.TabFocusReason)   // A1 kapanış m2
                }
            }
        }

        delegate: Item {
            id: satir
            required property string tur
            required property string etiket
            required property var kitaplar
            required property int index
            readonly property bool raf: tur === "raf"
            readonly property bool grupSatiri: !raf && kitaplar.length > 0 && kitaplar[0].gruptan === true
            // Gruptan satırında paylaşan metni en uzun karttaki kadar satır alır (1–2): düğmeler hizada kalır.
            readonly property int grupMetinSatiri: {
                let n = 1
                for (let i = 0; i < kartlar.children.length; ++i)
                    if (kartlar.children[i].paylasanSatirSayisi !== undefined)
                        n = Math.max(n, kartlar.children[i].paylasanSatirSayisi)
                return n
            }
            // reuseItems: havuza alınan satır görünmez ama yaşar (eski kitaplarıyla); döngüsü durur.
            property bool havuzda: false
            ListView.onPooled: havuzda = true
            ListView.onReused: havuzda = false

            width: liste.width
            height: raf ? rafBasligi.height + (index > 0 ? 12 : 0) + 14 : kartlar.height + ekran.izgaraAraligi

            Yazi {
                id: rafBasligi
                objectName: "rafBasligi"
                visible: satir.raf
                x: ekran.yanBosluk
                y: satir.index > 0 ? 12 : 0
                text: satir.etiket
                punto: 13
                agirlik: 700
                harfAraligi: 0.08
                color: Tema.soluk
                Accessible.role: Accessible.Heading
            }

            Row {
                id: kartlar
                visible: !satir.raf
                x: ekran.yanBosluk
                spacing: ekran.izgaraAraligi
                Repeater {
                    model: satir.raf || satir.grupSatiri ? 0 : satir.kitaplar.length
                    KitapKarti {
                        id: kartOgesi
                        required property int index
                        objectName: "kart_" + (kitap.kimlik || "")
                        width: ekran.hucreGenisligi
                        kitap: satir.kitaplar[index]
                        acikMenu: kitapMenusuOgesi.visible ? kitapMenusuOgesi.kitap.kimlik || "" : ""
                        onAc: ekran.kartAc(kitap)
                        onMenuIstendi: (oge, x, y) => oge === kartOgesi ? kitapMenusuOgesi.ac(kitap, oge, x, y)
                                                                         : kitapMenusuOgesi.dugmedenAc(kitap, oge)
                    }
                }
                Repeater {
                    model: satir.grupSatiri ? satir.kitaplar.length : 0
                    GrupKarti {
                        required property int index
                        objectName: "grupKarti_" + (kitap.kimlik || "")
                        width: ekran.hucreGenisligi
                        kitap: satir.kitaplar[index]
                        canli: !satir.havuzda
                        metinSatiri: satir.grupMetinSatiri
                    }
                }
            }
        }

        footer: Item {
            width: liste.width
            height: bosMetin.visible ? bosMetin.height + 36 + 12 : 12
            Yazi {
                id: bosMetin
                objectName: "bosMetin"
                x: ekran.yanBosluk
                y: 12
                width: parent.width - 2 * ekran.yanBosluk
                visible: kutuphane.yuklendi && liste.count === 0
                wrapMode: Text.Wrap
                punto: 15
                color: Tema.soluk
                text: kutuphane.hata.length > 0 ? "Kitaplar okunamadı: " + kutuphane.hata
                      : kutuphane.suzgec === "okunuyor" ? "Okumakta olduğun kitap yok."
                      : kutuphane.suzgec === "bitenler" ? "Bitirdiğin kitap yok."
                      : "Rafında kitap yok."
            }
        }
    }

    // ---- Dosya bırakma ----
    DropArea {
        id: birakma
        objectName: "birakmaAlani"
        // Qt 6.11.1'den beri modal pencere, altındaki alanlara giden sürükle-bırakı keser (QQuickOverlay::eventFilter);
        // pencere katmanındaki alan kesilmez. Panel ya da Kitap ekle penceresi açıkken alan oraya, pencerelerin altına
        // geçer. Sürekli orada durmaz: çocuğu olan katman hep görünür kalır.
        readonly property bool pencereAltinda: baglantiPaneliOgesi.visible || kitapEklePenceresiOgesi.visible
        parent: pencereAltinda && ekran.Overlay.overlay ? ekran.Overlay.overlay : ekran
        anchors.fill: parent
        z: pencereAltinda ? -1 : 3
        // Dosya adresleri doğrudan eklenir; bırakılan web adresi (tarayıcıdan sürüklenen bağlantı ya da adres
        // çubuğundaki metin) Bağlantıdan ekle panelini açar (B15). Adres olmayan düz metin kabul edilmez.
        // Yalnız web adresi bırakıldıysa (dosya yoksa) ilki; dosyalı bırakma eskisi gibi kitaplariEkle'ye gider.
        function webAdresi(olay) {
            if (olay.hasUrls) {
                const l = olay.urls.map((a) => String(a))
                return l.length > 0 && l.every((a) => /^https?:\/\//i.test(a)) ? l[0] : ""
            }
            return olay.hasText ? PanelKurallari.birakilanAdres(olay.text) : ""
        }
        // Panel açıkken yalnız web adresi kabul edilir ve panele gider: eski işte değişiklik varsa sorulur, eklenirken
        // yok sayılır (I2). Kitap ekle penceresi açıksa önce kapanır.
        readonly property bool panelAcik: baglantiPaneliOgesi.visible
        onEntered: (drag) => {
            drag.accepted = panelAcik ? webAdresi(drag).length > 0 : drag.hasUrls || webAdresi(drag).length > 0
        }
        onDropped: (drop) => {
            const web = webAdresi(drop)
            if (panelAcik) {
                if (web.length > 0 && baglantiPaneliOgesi.adresBirak(web))
                    drop.accept(Qt.CopyAction)
                return
            }
            if (!drop.hasUrls && web.length === 0)
                return
            drop.accept(Qt.CopyAction)
            if (web.length > 0) {
                if (kitapEklePenceresiOgesi.visible)
                    kitapEklePenceresiOgesi.close()
                ekran.baglantiAc(web)
            } else {
                ekran.kitaplariEkle(drop.urls)
            }
        }
    }

    // Ekranda kalır: alan pencere katmanına geçse de perde pencerenin altındadır.
    Item {
        id: birakmaPerdesi
        objectName: "birakmaPerdesi"
        anchors.fill: parent
        z: 3
        visible: opacity > 0
        opacity: birakma.containsDrag && !birakma.panelAcik ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 120 } }

        Rectangle {
            anchors.fill: parent
            color: Tema.zemin
            opacity: 0.72
        }
        Rectangle {
            anchors.fill: parent
            anchors.margins: 14
            radius: Tema.yaricap
            color: "transparent"
            border.width: 2
            border.color: KitapVekili.eklenebilir ? Tema.vurgu : Tema.cizgi
            antialiasing: true
        }
        CamPanel {
            anchors.centerIn: parent
            width: Math.max(360, birakmaSutunu.implicitWidth + 2 * 40)
            height: birakmaSutunu.implicitHeight + 2 * 32
            Column {
                id: birakmaSutunu
                anchors.centerIn: parent
                spacing: 8
                Simge {
                    anchors.horizontalCenter: parent.horizontalCenter
                    ad: "dosya"
                    boyut: 34
                    kalinlik: 1.6
                    renk: KitapVekili.eklenebilir ? Tema.vurgu : Tema.soluk
                }
                Item { width: 1; height: 4 }
                Yazi {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: KitapVekili.eklenebilir ? KitapVekili.metinler.BIRAKINCA_EKLENIR
                                                  : KitapVekili.metinler.ESITLEME_KAPALI
                    baslik: KitapVekili.eklenebilir
                    punto: KitapVekili.eklenebilir ? 20 : 15
                }
                Yazi {
                    anchors.horizontalCenter: parent.horizontalCenter
                    visible: KitapVekili.eklenebilir
                    text: KitapVekili.metinler.EKLENEBILEN_BICIMLER
                    punto: 14
                    color: Tema.soluk
                }
            }
        }
    }

    // ---- Pencereler ----
    BuyukPencere {
        id: buyukPencereOgesi
        onClosed: if (sozlukAramaKutusu.visible) sozlukAramaKutusu.odaklan(); else liste.headerItem.sozlugeSor.forceActiveFocus()
    }
    SozlukAramaKutusu {
        id: sozlukAramaKutusu
        onSecildi: (site, maddeId) => buyukPencereOgesi.ac(site, maddeId, true)
        onYerSecildi: (yer) => buyukPencereOgesi.ac("tdv", yer.slug, false, yer)   // okur açmadı: sayılmaz
        onClosed: if (buyukPencereOgesi.visible) buyukPencereOgesi.forceActiveFocus(); else liste.headerItem.sozlugeSor.forceActiveFocus()
    }
    FileDialog {
        id: kitapSeciciOgesi
        title: KitapVekili.metinler.KITAP_EKLE
        fileMode: FileDialog.OpenFiles
        nameFilters: [KitapVekili.metinler.KITAP_DOSYALARI + " (*.epub *.txt *.md *.markdown *.textpack *.zip)"]
        rejectLabel: KitapVekili.metinler.VAZGEC
        onAccepted: ekran.kitaplariEkle(selectedFiles)
    }

    KitapEklePenceresi {
        id: kitapEklePenceresiOgesi
        onDosyaSecIstendi: {
            close()
            kitapSeciciOgesi.open()
        }
        onBaglantiIstendi: (adres) => {
            close()
            ekran.baglantiAc(adres)
        }
    }

    BaglantiPaneli { id: baglantiPaneliOgesi }

    // Paylaşma ve Gruptan'dan ekleme de bu onayı sorar (G2, G30): açık paylaşma penceresinin üstünde durur. Bağlantıdan
    // ekle de (önizleme 403 kitap_onayi_gerekli): panelin üstünde açılır, yanıt BaglantiVekili'ne gider.
    KitapOnayPenceresi {
        id: kitapOnayPenceresiOgesi
        z: 10
        onBaglantiYanitlandi: baglantiPaneliOgesi.odakGeriVerGec()
    }

    KitapMenusu {
        id: kitapMenusuOgesi
        onAsliIstendi: (kitap) => {
            if (!ekran.sunucuVar())
                return
            const adres = String(KitapVekili.asilKayitAdresi(kitap.kimlik))
            asilKaydetPenceresiOgesi.nameFilters = [/\.txt$/i.test(adres) ? KitapVekili.metinler.DUZ_METIN + " (*.txt)"
                                                    : /\.(md|markdown)$/i.test(adres) ? "Markdown (*.md *.markdown)"
                                                    : /\.(textpack|zip)$/i.test(adres) ? "Markdown paketi (*.textpack *.zip)"
                                                    : /\.pdf$/i.test(adres) ? "PDF (*.pdf)" : "EPUB (*.epub)"]
            asilKaydetPenceresiOgesi.selectedFile = adres
            asilKaydetPenceresiOgesi.open()
        }
        onSilIstendi: if (ekran.sunucuVar()) kitapSilPenceresiOgesi.open()
        onPaylasIstendi: (kitap) => { if (ekran.sunucuVar()) paylasPenceresiOgesi.ac(kitap) }
        onBirakIstendi: (kitap) => { if (ekran.sunucuVar()) birakPenceresiOgesi.ac(kitap) }
        onBilgiIstendi: (kitap) => { if (ekran.sunucuVar()) bilgiPenceresiOgesi.ac(kitap) }
    }

    PaylasPenceresi { id: paylasPenceresiOgesi }
    BilgiDuzenlePenceresi { id: bilgiPenceresiOgesi }

    // Paylaşmayı bırakma sorusu: istek sürerken meşgul (kapanmaz); başarıda kapanır, hata içinde söylenir. Kitabı başkası
    // da paylaşıyorsa vekil HALA_GRUPTA bildirimini yayar (onBildirim).
    IletiPenceresi {
        id: birakPenceresiOgesi
        objectName: "birakPenceresi"
        property var kitap: ({})
        property bool mesgul: false
        property string hata: ""
        function ac(yeniKitap) {
            kitap = yeniKitap
            mesgul = false
            hata = ""
            open()
        }
        function birak() {
            if (mesgul || !opened)
                return
            hata = ""
            mesgul = true   // sonuç çağrının içinde de gelebilir
            KitapVekili.birak(kitap.kimlik)
        }
        kapatilabilir: !mesgul
        baslik: KitapVekili.metinler.PAYLASMAYI_BIRAK

        Connections {
            target: KitapVekili
            function onPaylasimBitti(kimlik, hataMetni) {
                if (!birakPenceresiOgesi.mesgul || kimlik !== birakPenceresiOgesi.kitap.kimlik)
                    return
                birakPenceresiOgesi.mesgul = false
                if (hataMetni.length === 0)
                    birakPenceresiOgesi.close()
                else
                    birakPenceresiOgesi.hata = hataMetni
            }
        }

        Yazi {
            objectName: "birakKitapAdi"
            width: parent.width
            text: birakPenceresiOgesi.kitap.baslik || ""
            textFormat: Text.PlainText
            visible: text.length > 0
            punto: 15
            agirlik: 600
            wrapMode: Text.Wrap
            maximumLineCount: 2
            elide: Text.ElideRight
        }
        Yazi {
            objectName: "birakMetni"
            width: parent.width
            text: KitapVekili.metinler.BIRAK_METNI
            punto: 14
            satirAraligi: 1.5
            wrapMode: Text.Wrap
        }
        Yazi {
            objectName: "birakHataMetni"
            width: parent.width
            visible: birakPenceresiOgesi.hata.length > 0
            text: birakPenceresiOgesi.hata
            textFormat: Text.PlainText
            punto: 13
            satirAraligi: 1.4
            color: Tema.hata
            wrapMode: Text.Wrap
            Accessible.role: Accessible.AlertMessage
            Accessible.name: text
        }

        dugmeler: [
            IkinciDugme {
                objectName: "birakVazgecDugmesi"
                text: KitapVekili.metinler.VAZGEC
                punto: 14
                kapali: birakPenceresiOgesi.mesgul
                onClicked: birakPenceresiOgesi.close()
            },
            Dugme {
                objectName: "birakDugmesi"
                text: KitapVekili.metinler.PAYLASMAYI_BIRAK
                simge: birakPenceresiOgesi.mesgul ? "esitle" : ""
                simgeBoyu: 16
                simgeDonuyor: birakPenceresiOgesi.mesgul
                punto: 14
                kapali: birakPenceresiOgesi.mesgul
                onClicked: birakPenceresiOgesi.birak()
            }
        ]
    }

    // defaultSuffix verilmez: Qt uzantıyı sistem penceresi kapandıktan sonra ekler, var olan dosya sorulmadan ezilirdi.
    FileDialog {
        id: asilKaydetPenceresiOgesi
        title: KitapVekili.metinler.ASLINI_INDIR
        fileMode: FileDialog.SaveFile
        acceptLabel: KitapVekili.metinler.KAYDET
        rejectLabel: KitapVekili.metinler.VAZGEC
        onAccepted: ekran.asilSecildi(selectedFile)
    }

    IletiPenceresi {
        id: uzerineYazPenceresiOgesi
        objectName: "uzerineYazPenceresi"
        property url hedef
        property string dosyaAdi: ""
        baslik: KitapVekili.metinler.UZERINE_YAZ_BASLIK

        Yazi {
            objectName: "uzerineYazMetni"
            width: parent.width
            text: KitapVekili.metinler.UZERINE_YAZ_METNI.split("%1").join(uzerineYazPenceresiOgesi.dosyaAdi)
            textFormat: Text.PlainText
            punto: 14
            satirAraligi: 1.5
            wrapMode: Text.Wrap
        }

        dugmeler: [
            IkinciDugme {
                objectName: "uzerineYazVazgecDugmesi"
                text: KitapVekili.metinler.VAZGEC
                punto: 14
                onClicked: uzerineYazPenceresiOgesi.close()
            },
            Dugme {
                objectName: "uzerineYazDugmesi"
                text: KitapVekili.metinler.UZERINE_YAZ
                renk: Tema.hata
                punto: 14
                onClicked: {
                    ekran.asliniKaydet(uzerineYazPenceresiOgesi.hedef)
                    uzerineYazPenceresiOgesi.close()
                }
            }
        ]
    }

    IletiPenceresi {
        id: kitapSilPenceresiOgesi
        objectName: "kitapSilPenceresi"
        baslik: KitapVekili.metinler.SIL_BASLIK

        Yazi {
            objectName: "kitapSilAdi"
            width: parent.width
            text: kitapMenusuOgesi.kitap.baslik || ""
            visible: text.length > 0
            punto: 15
            agirlik: 600
            wrapMode: Text.Wrap
            maximumLineCount: 2
            elide: Text.ElideRight
        }
        Yazi {
            objectName: "kitapSilMetni"
            width: parent.width
            // PDF artık eklenemez: silme sorusu, Gruptan rafında olmayan kitabın geri gelmeyeceğini söyler.
            text: kitapMenusuOgesi.yalnizBurada ? KitapVekili.metinler.SIL_YALNIZ_BURADA_METNI
                  : kitapMenusuOgesi.pdf ? KitapVekili.metinler.SIL_PDF_METNI : KitapVekili.metinler.SIL_METNI
            punto: 14
            satirAraligi: 1.5
            wrapMode: Text.Wrap
        }
        Yazi {
            objectName: "kitapSilPaylasilanEk"
            width: parent.width
            visible: kitapMenusuOgesi.kayit.paylasildi === true
            text: KitapVekili.metinler.SIL_PAYLASILAN_EK
            punto: 14
            satirAraligi: 1.5
            wrapMode: Text.Wrap
        }

        dugmeler: [
            IkinciDugme {
                objectName: "kitapSilVazgecDugmesi"
                text: KitapVekili.metinler.VAZGEC
                punto: 14
                onClicked: kitapSilPenceresiOgesi.close()
            },
            Dugme {
                objectName: "kitapSilDugmesi"
                text: KitapVekili.metinler.SIL
                renk: Tema.hata
                punto: 14
                onClicked: {
                    KitapVekili.sil(kitapMenusuOgesi.kitap.kimlik)
                    kitapSilPenceresiOgesi.close()
                }
            }
        ]
    }

    // Izgara hücresi: kapak (2:3) + ad (14 px, 700) + durum (12 px, soluk); aralık 8. Eklenen kitapta durumun önünde
    // biçim rozeti. (Satır içi bileşen dış dosyanın kimliklerini göremez: genişlik ve açma dışarıdan.)
    component KitapKarti: Item {
        id: kart
        property var kitap: ({})
        readonly property bool acilabilir: kitap.acilabilir === undefined || kitap.acilabilir
        readonly property string durum: kitap.hazirlik || kitap.durumMetni || ""
        // Durum satırının tam hâli kısa metinden başkaysa (A3-45: taranmış PDF) ipucunda ve ekran okuyucuda söylenir.
        readonly property string uzunDurum: (kitap.hazirlikAciklamasi || "") !== (kitap.hazirlik || "")
                                            ? kitap.hazirlikAciklamasi : ""
        readonly property bool menulu: kitap.eklenen === true   // menü yalnız kullanıcının kitabında
        property string acikMenu: ""                            // menüsü açık olan kitap
        signal ac()
        signal menuIstendi(var oge, real x, real y)

        height: kolon.height
        activeFocusOnTab: true
        Accessible.role: Accessible.Button
        Accessible.name: (kitap.baslik || "") + ", " + (kitap.bicim ? kitap.bicim + ", " : "") + durum
                         + (kitap.paylasildi ? ", " + KitapVekili.metinler.GRUPTA_PAYLASIYORSUN : "")
        Accessible.description: [uzunDurum, menulu ? KitapVekili.metinler.KITAP_MENUSU_IPUCU : ""]
                                .filter((s) => s.length > 0).join(". ")
        Accessible.onPressAction: kart.ac()
        Keys.onReturnPressed: kart.ac()
        Keys.onEnterPressed: kart.ac()
        Keys.onSpacePressed: kart.ac()
        Keys.onPressed: (olay) => {
            if (!menulu || !(olay.key === Qt.Key_Menu || (olay.key === Qt.Key_F10 && (olay.modifiers & Qt.ShiftModifier))))
                return
            olay.accepted = true
            kart.menuIstendi(menuDugmesi, 0, 0)
        }

        HoverHandler { id: uzeri; enabled: kart.menulu }

        Column {
            id: kolon
            width: parent.width
            spacing: 8
            Kapak {
                id: kartKapagi
                objectName: "kartKapagi"
                width: parent.width
                height: Math.round(width * 1.5)
                kaynak: kart.kitap.kapak || ""
                baslik: kart.kitap.baslik || ""
                yazar: kart.kitap.yazar || ""
                sira: kart.kitap.sira === undefined ? 0 : kart.kitap.sira
                yazarSagBosluk: kart.menulu ? menuDugmesi.width : 0
                perde: !kart.acilabilir && (kart.kitap.hazirlik || "") !== ""
            }
            Yazi {
                width: parent.width
                text: kart.kitap.baslik || ""
                punto: 14
                agirlik: 700
                elide: Text.ElideRight
            }
            Item {
                width: parent.width
                height: durumYazisi.height
                Rectangle {
                    id: rozet
                    objectName: "bicimRozeti"
                    readonly property string text: kart.kitap.bicim || ""
                    visible: text.length > 0
                    width: rozetYazisi.implicitWidth + 10
                    height: 16
                    y: Math.round((durumYazisi.height / durumYazisi.lineCount - height) / 2)   // ilk satırla ortalı
                    radius: 4
                    color: "transparent"
                    border.width: 1
                    border.color: Tema.cizgi
                    antialiasing: true
                    Yazi {
                        id: rozetYazisi
                        anchors.centerIn: parent
                        text: rozet.text
                        punto: 10
                        agirlik: 700
                        harfAraligi: 0.04
                        color: Tema.soluk
                    }
                }
                Yazi {
                    id: durumYazisi
                    objectName: "kartDurumu"
                    x: rozet.visible ? rozet.width + 8 : 0
                    width: parent.width - x
                    text: kart.durum
                    punto: 12
                    // Yalnız dönüştürülemeyen kitap ve PDF'in kalıcı indirme hatası kırmızı (KartMetni kartHatali).
                    color: kart.kitap.hazirlikHatasi === true ? Tema.hata : Tema.soluk
                    wrapMode: kart.kitap.hazirlik ? Text.Wrap : Text.NoWrap
                    maximumLineCount: 2
                    elide: Text.ElideRight
                    // Tam metin (A3-45) ya da kesilmiş satırın tamamı üstüne gelince.
                    ToolTip.text: kart.uzunDurum || (truncated ? text : "")
                    ToolTip.visible: durumUzeri.hovered && ToolTip.text.length > 0
                    ToolTip.delay: 600
                    HoverHandler { id: durumUzeri }
                }
            }
            // Paylaşılan kitap (Aşama 4): vurgu renginde simge + "Grupta paylaşıyorsun".
            Item {
                id: paylasimRozeti
                objectName: "paylasimRozeti"
                readonly property string text: KitapVekili.metinler.GRUPTA_PAYLASIYORSUN
                visible: kart.kitap.paylasildi === true
                width: parent.width
                height: visible ? paylasimYazisi.height : 0
                Simge {
                    anchors.verticalCenter: parent.verticalCenter
                    ad: "paylas"
                    boyut: 13
                    kalinlik: 2.2
                    renk: Tema.vurgu
                }
                Yazi {
                    id: paylasimYazisi
                    x: 13 + 6
                    width: parent.width - x
                    text: paylasimRozeti.text
                    punto: 12
                    agirlik: 600
                    color: Tema.vurgu
                    elide: Text.ElideRight
                }
            }
        }

        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            acceptedButtons: kart.menulu ? Qt.LeftButton | Qt.RightButton : Qt.LeftButton
            onClicked: (fare) => fare.button === Qt.RightButton ? kart.menuIstendi(kart, fare.x, fare.y) : kart.ac()
        }

        // Kart menüsü: kapağın sağ altında (başlık örtülmez), üstüne gelince ya da kart odaktayken görünür; menü
        // açıkken yalnız o kitabınki görünür.
        AbstractButton {
            id: menuDugmesi
            objectName: "kartMenusuDugmesi"
            x: kartKapagi.width - width - 8
            y: kartKapagi.height - height - 8
            width: 32
            height: 32
            visible: kart.menulu && (kart.acikMenu !== "" ? kart.acikMenu === kart.kitap.kimlik : uzeri.hovered || kart.activeFocus)
            focusPolicy: Qt.NoFocus
            hoverEnabled: true
            Accessible.name: KitapVekili.metinler.KITAP_MENUSU
            onClicked: kart.menuIstendi(menuDugmesi, 0, 0)
            background: Rectangle {   // her kapakta seçilsin: koyu hap, beyaz noktalar
                radius: 16
                color: "#0B1020"
                opacity: menuDugmesi.down ? 0.85 : menuDugmesi.hovered ? 0.75 : 0.6
                antialiasing: true
            }
            contentItem: Item {
                Simge { anchors.centerIn: parent; ad: "ucnokta"; boyut: 18; kalinlik: 3; renk: "#FFFFFF" }
            }
        }

        Rectangle {   // klavye odağı
            x: -3
            y: -3
            width: kartKapagi.width + 6
            height: kartKapagi.height + 6
            radius: Tema.yaricap + 3
            color: "transparent"
            border.width: 2
            border.color: Tema.vurgu
            visible: kart.activeFocus
            antialiasing: true
        }
    }

    // Gruptan rafının kartı (Aşama 4, G18): kapak, başlık, biçim rozeti + paylaşan metni, "Kitaplığıma ekle". Kitap
    // henüz kitaplıkta değil: karta basmak ya da Enter okumayı açmaz, düğmeye odak verir; menü yok. Ekleme sürerken
    // (ve kayıt eşitlemeyle gelene dek) düğme meşgul: kayıt gelince kart raftan kalkar, kitap Kitaplarım'da belirir.
    // Başlık, yazar ve paylaşan metni düz metindir (başkasının yazdığı ad).
    component GrupKarti: Item {
        id: gkart
        property var kitap: ({})
        property bool canli: true   // satırı havuzda değil
        property int metinSatiri: 1   // satırdaki en uzun paylaşan metninin satır sayısı
        readonly property int paylasanSatirSayisi: paylasanYazisi.lineCount
        readonly property bool ekleniyor: kitap.ekleniyor === true
        function dugmeyeOdak() { ekleDugmesi.forceActiveFocus(Qt.TabFocusReason) }

        height: gkolon.height
        activeFocusOnTab: true
        Accessible.role: Accessible.Grouping
        Accessible.name: (kitap.baslik || "") + ", " + (kitap.paylasan || "")
        Keys.onReturnPressed: dugmeyeOdak()
        Keys.onEnterPressed: dugmeyeOdak()
        Keys.onSpacePressed: dugmeyeOdak()

        Column {
            id: gkolon
            width: parent.width
            spacing: 8
            Kapak {
                id: grupKapagi
                width: parent.width
                height: Math.round(width * 1.5)
                kaynak: gkart.kitap.kapak || ""
                baslik: gkart.kitap.baslik || ""
                yazar: gkart.kitap.yazar || ""
                sira: gkart.kitap.sira === undefined ? 0 : gkart.kitap.sira
            }
            Yazi {
                width: parent.width
                text: gkart.kitap.baslik || ""
                textFormat: Text.PlainText
                punto: 14
                agirlik: 700
                elide: Text.ElideRight
            }
            // Dar hücrede paylaşan metni iki satıra sarılır (fiil kesilmez); satırdaki kartlar aynı yüksekliği alır.
            Item {
                readonly property real tekSatir: paylasanYazisi.height / Math.max(1, paylasanYazisi.lineCount)
                width: parent.width
                height: tekSatir * Math.max(gkart.metinSatiri, paylasanYazisi.lineCount)
                Rectangle {
                    id: grupRozeti
                    objectName: "bicimRozeti"
                    readonly property string text: gkart.kitap.bicim || ""
                    visible: text.length > 0
                    width: grupRozetYazisi.implicitWidth + 10
                    height: 16
                    y: Math.round((parent.tekSatir - height) / 2)
                    radius: 4
                    color: "transparent"
                    border.width: 1
                    border.color: Tema.cizgi
                    antialiasing: true
                    Yazi {
                        id: grupRozetYazisi
                        anchors.centerIn: parent
                        text: grupRozeti.text
                        punto: 10
                        agirlik: 700
                        harfAraligi: 0.04
                        color: Tema.soluk
                    }
                }
                Yazi {
                    id: paylasanYazisi
                    objectName: "paylasanMetni"
                    x: grupRozeti.visible ? grupRozeti.width + 8 : 0
                    width: parent.width - x
                    text: gkart.kitap.paylasan || ""
                    textFormat: Text.PlainText
                    punto: 12
                    color: Tema.soluk
                    wrapMode: Text.Wrap
                    maximumLineCount: 2
                    elide: Text.ElideRight
                }
            }
            Item { width: 1; height: 2 }
            IkinciDugme {
                id: ekleDugmesi
                objectName: "kitapligimaEkleDugmesi"
                width: parent.width
                // Sürerken "Ekleniyor…" (Android GrupKitaplariIzgarasi): ekran okuyucu düğmenin neden kapalı olduğunu duyar.
                text: gkart.ekleniyor ? KitapVekili.metinler.GRUPTAN_EKLENIYOR : KitapVekili.metinler.KITAPLIGIMA_EKLE
                simge: gkart.ekleniyor ? "esitle" : "ekle"
                simgeBoyu: 15
                simgeDonuyor: gkart.ekleniyor && gkart.canli
                yukseklik: 34
                yatayBosluk: 8
                punto: 13
                agirlik: 600
                kapali: gkart.ekleniyor
                mesgul: gkart.ekleniyor
                Accessible.description: (gkart.kitap.baslik || "") + ", " + (gkart.kitap.paylasan || "")
                onClicked: {
                    if (visualFocus)   // klavyeyle: kayıt gelince odak yeni karta
                        ekran.eklenenOdak = gkart.kitap.kimlik
                    KitapVekili.gruptanEkle(gkart.kitap.kimlik)
                }
            }
        }

        // Kapağa ve yazılara basmak: düğmeye odak (okuma açılmaz). Düğme bunun üstündedir.
        MouseArea {
            anchors.fill: parent
            z: -1
            cursorShape: Qt.ArrowCursor
            onClicked: gkart.dugmeyeOdak()
        }

        Rectangle {   // klavye odağı (kart)
            x: -3
            y: -3
            width: grupKapagi.width + 6
            height: grupKapagi.height + 6
            radius: Tema.yaricap + 3
            color: "transparent"
            border.width: 2
            border.color: Tema.vurgu
            visible: gkart.activeFocus
            antialiasing: true
        }
    }
}
