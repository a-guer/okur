import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Window
import KelamOkur

// Okuma ekranında bir ekran sayfası (SayfaOgesi) ve etkileşimi. Fare hareketi okuma oturumunda etkinlik sayılır.
//   - Sürükleme (basıp 4 px'ten çok): metin seçimi bu sayfa öğesinde (hamAt → denetleyici.secimAyarla; uçlar kelime
//     sınırına genişler). Bırakınca seçim varsa `secimBitti(sinir)` (sayfa koordinatı; ekran seçim çubuğunu açar).
//   - Sürüklemesiz tıklama: dipnot işareti → `dipnot` (cam açılır pencere); eklenen kitabın bağlantısı → `baglanti(hedef)`
//     (iç "#b_…" ya da güvenli dış adres; güvensiz bağlantı düz metindir); resim → `resim(yol, alt)` (tam ekran; yer
//     tutucu değil); çizilen işaret → `isaretTiklandi(anahtar, sinir)` (vurgu menüsü); değilse kelime → `kelime`
//     (SayfaOgesi.kelimeAt dokunuşu; Lügat paneli).
//   - PDF sayfa denetim işareti ("Bu sayfa aslıyla tam eşleşmedi"; Görev 14) → `asil(sayfa)` (Aslını göster paneli;
//     Lügat açılmaz). Üstünde el imleci ve ASLINI_GOSTER ipucu.
//   - `bekliyor` (paket v3'ün henüz dönüştürülmemiş bölümü): sayfanın ortasında bölüm başlığı, kum saati ve
//     BOLUM_BEKLIYOR (Android BekleyenBolumSayfasi ile aynı).
//   - `aracAcik` (ekranın seçim çubuğu/menüsü açık) iken basış önce `araciKapat` ister; o tıklama başka iş yapmaz
//     (sürükleme yeni seçim başlatır).
//   - Not işaretleri (📓, Görev 9): sayfanın notIsaretleri'nin üstünde DefterIsareti; basınca `notIsaretiTiklandi(anahtar)`.
//     İpuçları `ipucuAlani`nda (ipucuKabi koordinatı; okuma ekranında kâğıt) kalır.
// Kelimenin, dipnotun, bağlantının ve resmin üstünde el imleci (dış bağlantıda ipucu: gidilecek ana makine ↗), sürüklerken metin imleci; üstüne gelinen dipnot hapı vurgulanır;
// lügat anlamı olan sözün üstünde, farenin girdiği yerde, okuma temasının renklerinde (`palet`) anlam ipucu.
SayfaOgesi {
    id: sayfa

    property bool aracAcik: false
    property var palet: Tema.okuyucu
    property Item ipucuKabi: null
    property rect ipucuAlani: Qt.rect(0, 0, 0, 0)
    property bool bekliyor: false
    property string bekleyenBaslik

    vurguluHap: fare.containsMouse && !fare.surukleniyor ? fare.alti.hap : -1
    onIcerikDegisti: fare.alti = fare.bos   // fare kımıldamadan sayfa değişti: eski sayfanın sözü ve hapı kalmasın

    signal dipnot(string html, rect yer, string numara)   // html: NotMetni gövdesi; yer: hapın eni, satırının boyu (sayfa koordinatı)
    signal kelime(var dokunus)
    signal baglanti(string hedef)
    signal resim(string yol, string alt)
    signal secimBitti(rect sinir)
    signal isaretTiklandi(string anahtar, rect sinir)
    signal araciKapat()
    signal notIsaretiTiklandi(string anahtar)
    signal asil(int kaynakSayfa)

    // Basış: dipnot işareti → bağlantı → resim → çizilen işaret → kelime. Düz işlev (türsüz parametre, yerel nokta
    // değişkeni ve erken dönüş yok): Qt 6.12.1 qmlcachegen önceki biçimde (yerel QPointF + erken dönüşlü ok işlevi)
    // çöktü (CI).
    function basildi(x, y) {
        let n = sayfa.noktadaki(Qt.point(x, y))
        if (n.tur === "dipnot") {
            sayfa.dipnot(n.html, n.hapYeri, n.numara)   // pencere hapa göre açılır, basılan piksele göre değil
        } else if (n.tur === "baglanti") {
            sayfa.baglanti(n.hedef)
        } else if (n.tur === "resim") {
            sayfa.resim(n.yol, n.alt)
        } else if (n.tur === "asil") {
            sayfa.asil(n.sayfa)
        } else {
            let i = sayfa.isaretAt(Qt.point(x, y))
            if (i.anahtar) {
                sayfa.isaretTiklandi(i.anahtar, i.sinir)
            } else {
                let d = sayfa.kelimeAt(Qt.point(x, y))
                if (d.kelime)
                    sayfa.kelime(d)
            }
        }
    }

    // Sürükleme: başlangıç ofseti sabit, uç farenin satırındaki en yakın karakter (satır dışında son geçerli uç kalır).
    function surukle(x, y) {
        let h = sayfa.hamAt(Qt.point(x, y))
        if (h >= 0)
            fare.sonHam = h
        if (fare.sonHam >= 0 && sayfa.denetleyici)
            sayfa.denetleyici.secimAyarla(sayfa.bolum, fare.basHam, fare.sonHam)
    }
    function suruklemeBitti() {
        let s = sayfa.denetleyici ? sayfa.denetleyici.secim : {}
        if (s.sinir !== undefined && s.sira === sayfa.sira)
            sayfa.secimBitti(s.sinir)
    }

    MouseArea {
        id: fare
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton
        objectName: "sayfaFaresi"
        readonly property var bos: ({ tur: "", metin: "", anlam: "", kelime: false, hap: -1, anlamBas: -1 })
        property var alti: bos
        property point anlamNoktasi   // farenin anlamlı söze girdiği yer (ipucu orada durur, fareyi izlemez)
        property point basis
        property int basHam: -1
        property int sonHam: -1
        property bool surukleniyor: false
        property bool suruklendi: false   // bu basışta sürüklendi (bırakıştan sonraki clicked tıklama sayılmaz)
        property bool yut: false
        // Farenin altı yenilenir; anlamlı başka bir söze girildiyse ipucunun yeri de.
        function bak(x, y) {
            let n = sayfa.noktadaki(Qt.point(x, y))
            if (n.anlamBas !== alti.anlamBas || n.hedef !== alti.hedef || n.tur !== alti.tur)
                anlamNoktasi = Qt.point(x, y)
            alti = n
        }
        // Dış bağlantının üstünde gidilecek ana makine ipucu ("ornek.org ↗"); iç bağlantıda yok.
        readonly property string disHedef: alti.tur === "baglanti" && alti.hedef !== undefined && !alti.hedef.startsWith("#")
                                           ? KitapVekili.baglantiBilgisi(alti.hedef).anaMakine : ""
        readonly property string ipucuMetni: alti.tur === "asil" ? KitapVekili.metinler.ASLINI_GOSTER
                                             : alti.anlam.length > 0 ? alti.anlam
                                             : disHedef.length > 0 ? disHedef + " \u2197" : ""
        // Dipnot işareti ve kelime tıklanır (kelime Lügat'ı açar): el imleci; sürüklerken metin imleci.
        cursorShape: surukleniyor ? Qt.IBeamCursor
                                  : alti.tur === "dipnot" || alti.tur === "baglanti" || alti.tur === "resim"
                                    || alti.tur === "asil" || alti.kelime
                                    ? Qt.PointingHandCursor : Qt.ArrowCursor
        onPressed: (m) => {
            basis = Qt.point(m.x, m.y)
            surukleniyor = false
            suruklendi = false
            yut = sayfa.aracAcik
            if (yut)
                sayfa.araciKapat()
            basHam = sayfa.hamAt(Qt.point(m.x, m.y))
            sonHam = -1
        }
        onPositionChanged: (m) => {
            // Basılıyken düğmesiz konum sürükleme değildir: dokunuş (fareye çevrilmiş) sürerken pencere farenin eski yerini
            // her karede yineler (hover); yoksa dokunulan yerden farenin durduğu yere seçim olur, dokunuş yutulurdu (R2-m3).
            if (pressed && !(m.buttons & Qt.LeftButton))
                return
            if (pressed) {
                if (!surukleniyor && basHam >= 0 && Math.hypot(m.x - basis.x, m.y - basis.y) > 4) {
                    surukleniyor = true
                    suruklendi = true
                }
                if (surukleniyor)
                    sayfa.surukle(m.x, m.y)
            } else {
                bak(m.x, m.y)
            }
            if (sayfa.denetleyici)
                sayfa.denetleyici.etkinlik()
        }
        onReleased: (m) => {
            if (surukleniyor)
                sayfa.suruklemeBitti()
            surukleniyor = false
            // Basılıyken yenilenmez: bırakışta fare altındaki söze (eski sözün anlamı ipucunda kalmasın).
            bak(m.x, m.y)
        }
        onCanceled: surukleniyor = false
        onExited: alti = bos
        onClicked: (m) => {
            if (!suruklendi && !yut)
                sayfa.basildi(m.x, m.y)
        }
        // Seçim çubuğu ya da vurgu menüsü açıkken ipucu yok (çubukla üst üste binmesin).
        readonly property bool ipucuGorunur: ipucuMetni.length > 0 && containsMouse && !pressed && !sayfa.aracAcik
        ToolTip {
            id: ipucu
            objectName: "anlamIpucu"
            readonly property int punto: Math.round(Ayarlar.punto * 0.875)
            visible: fare.ipucuGorunur
            delay: 400
            text: fare.ipucuMetni
            margins: 8
            padding: 10
            leftPadding: 14
            rightPadding: 14
            x: fare.anlamNoktasi.x - width / 2
            y: fare.anlamNoktasi.y - height - 16
            width: Math.min(352, Math.ceil(olcu.advanceWidth) + leftPadding + rightPadding + 1)
            TextMetrics { id: olcu; font: anlamYazisi.font; text: ipucu.text }
            contentItem: Text {
                id: anlamYazisi
                objectName: "anlamYazisi"
                text: ipucu.text
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                lineHeight: 1.45 * font.pixelSize
                lineHeightMode: Text.FixedHeight
                color: sayfa.palet.govde
                font.family: Tema.govdeAilesi
                font.pixelSize: ipucu.punto
                font.variableAxes: Tema.govdeOptikBoy ? { "wght": 400, "opsz": ipucu.punto }
                                                     : Tema.govdeEksenli ? { "wght": 400 } : {}
            }
            background: Item {
                KartGolgesi { anchors.fill: parent; yaricap: 8 }
                Rectangle {
                    objectName: "ipucuZemini"
                    anchors.fill: parent
                    radius: 8
                    color: sayfa.palet.yuzey
                    border.width: Tema.kalin
                    border.color: sayfa.palet.cizgi
                    antialiasing: true
                }
            }
        }
    }

    // 📓 işaretleri metnin üstünde (sayfanın faresinin de üstünde: basış sayfaya geçmez).
    Repeater {
        objectName: "defterIsaretleri"
        model: sayfa.notIsaretleri
        delegate: DefterIsareti {
            required property var modelData
            veri: modelData
            palet: sayfa.palet
            ipucuKabi: sayfa.ipucuKabi
            ipucuAlani: sayfa.ipucuAlani
            onAcildi: (anahtar) => sayfa.notIsaretiTiklandi(anahtar)
        }
    }

    // Denetim işaretleri klavye ve ekran okuyucu için (T14 m8): her işaretin isabet kutusunda odaklanabilir bir düğme.
    // Fareyi almaz (basış sayfanın kendi yolundan: basildi → asil). Tab ile gelinir; Enter, Boşluk ve erişilebilirlik
    // basma eylemi `asil(sayfa)`; Esc odağı ekrana geri verir. Görünmeyen (kaydırılmış) işaret sekme sırasına girmez.
    // Odaktaki işaret kaybolursa (sayfa çevrildi, kaydırıldı) `odakBirakildi` (ekran odağı geri alır: klavye ölü kalmaz).
    signal odakBirakildi()
    function odagiDenetle() {
        const w = sayfa.Window.window
        if (w && (!w.activeFocusItem || w.activeFocusItem === w.contentItem))
            sayfa.odakBirakildi()
    }
    // A2 m4: eklenen kitabın resimleri (alt metniyle), bağlantıları ve tablo hücreleri erişilebilirlik ağacında. Ekran
    // okuyucu okur; resim ve bağlantı erişilebilirlik eylemiyle (fareyle basmanın aynısı) açılır. Tab sırasına girmezler
    // (sayfanın klavye gezintisi değişmez); fareyi tutmazlar.
    Repeater {
        model: sayfa.erisilebilirOgeler
        delegate: Item {
            required property var modelData
            objectName: "erisilebilir_" + modelData.tur
            x: modelData.x
            y: modelData.y
            width: modelData.width
            height: modelData.height
            visible: !sayfa.bekliyor
            Accessible.role: modelData.tur === "resim" ? Accessible.Graphic
                           : modelData.tur === "baglanti" ? Accessible.Link : Accessible.Cell
            Accessible.name: modelData.ad
            Accessible.description: modelData.aciklama || ""
            Accessible.onPressAction: {
                if (modelData.tur === "baglanti")
                    sayfa.baglanti(modelData.hedef)
                else if (modelData.tur === "resim" && modelData.yol.length > 0)
                    sayfa.resim(modelData.yol, modelData.alt)
            }
        }
    }
    Repeater {
        model: sayfa.asilIsaretleri
        delegate: Item {
            id: isaretOdagi
            objectName: "asilIsareti"
            required property var modelData
            readonly property int kaynakSayfa: modelData.sayfa
            readonly property bool gorunur: sayfa.gorunurAralik.y < 0
                                            || (y + height > sayfa.gorunurAralik.x && y < sayfa.gorunurAralik.y)
            x: modelData.x
            y: modelData.y
            width: modelData.width
            height: modelData.height
            visible: gorunur && !sayfa.bekliyor
            activeFocusOnTab: true
            Accessible.role: Accessible.Button
            Accessible.name: modelData.denetim === "kontrol" ? KitapVekili.metinler.SAYFA_KONTROL
                                                             : KitapVekili.metinler.SAYFA_DENETLENEMEDI
            Accessible.description: KitapVekili.metinler.ASLINI_GOSTER
            Accessible.focusable: true
            Accessible.onPressAction: sayfa.asil(kaynakSayfa)
            Keys.onReturnPressed: sayfa.asil(kaynakSayfa)
            Keys.onEnterPressed: sayfa.asil(kaynakSayfa)
            Keys.onSpacePressed: sayfa.asil(kaynakSayfa)
            Keys.onEscapePressed: sayfa.odakBirakildi()
            onActiveFocusChanged: if (!activeFocus) Qt.callLater(sayfa.odagiDenetle)
            Component.onDestruction: Qt.callLater(sayfa.odagiDenetle)
            // Görünür odak halkası (okuma temasının vurgusu; yalnız klavyeyle gelinince: fare odak vermez).
            Rectangle {
                objectName: "asilIsaretiOdagi"
                anchors.fill: parent
                anchors.margins: -3
                radius: 6
                color: "transparent"
                border.width: 2
                border.color: sayfa.palet.vurgu
                antialiasing: true
                visible: isaretOdagi.activeFocus
            }
        }
    }

    // Bekleyen bölüm (Görev 14): metni yok; ortada başlık, kum saati ve BOLUM_BEKLIYOR. Ekran okuyucu tek bölge okur.
    Column {
        id: bekleyenKatman
        objectName: "bekleyenBolum"
        visible: sayfa.bekliyor
        anchors.horizontalCenter: parent.horizontalCenter
        y: Math.max(0, Math.round((sayfa.height - height) / 2))
        width: Math.min(parent.width, 420)
        spacing: 0
        Accessible.role: Accessible.StaticText
        Accessible.name: (sayfa.bekleyenBaslik.length > 0 ? sayfa.bekleyenBaslik + ". " : "")
                         + KitapVekili.metinler.BOLUM_BEKLIYOR
        Text {
            objectName: "bekleyenBaslik"
            width: parent.width
            visible: text.length > 0
            text: sayfa.bekleyenBaslik
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            color: sayfa.palet.govde
            font.family: Tema.govdeAilesi
            font.pixelSize: Math.round(Ayarlar.punto * 1.25)
            font.weight: Font.DemiBold
            lineHeight: 1.35
        }
        Item { width: 1; height: sayfa.bekleyenBaslik.length > 0 ? 20 : 0 }
        Simge {
            anchors.horizontalCenter: parent.horizontalCenter
            ad: "kumSaati"
            boyut: 28
            kalinlik: 1.75
            renk: sayfa.palet.soluk
        }
        Item { width: 1; height: 10 }
        Text {
            objectName: "bekleyenYazi"
            width: parent.width
            text: KitapVekili.metinler.BOLUM_BEKLIYOR
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            color: sayfa.palet.soluk
            font.family: Tema.govdeAilesi
            font.pixelSize: 16
        }
    }
}
