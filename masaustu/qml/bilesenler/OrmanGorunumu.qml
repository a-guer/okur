import QtQuick

// Orman görünümü: OrmanCizimi (QRhi çizicisi) + fare / dokunmatik yüzey etkileşimi; QRhi yoksa (yazılım arka ucu,
// kaynak hatası) yerine cam kart. Kotlin: ui/readingplan/ForestIsland (ForestTouch TURN / MAP / NONE).
//   Ada: yatay sürükleme ve dokunmatik yüzeyde yatay kaydırma döndürür (yaw −= dx / en × 180); dikey sürükleme,
//     dikey kaydırma ve fare tekerleği üst öğeye (sayfa kaydırması).
//   Harita: sol sürükleme ve dokunmatik yüzeyde iki parmak kaydırma (pixelDelta) zemini kaydırır (60 / yakınlık / en
//     birim/piksel, zemin yönlerine çevrilerek: yüz + yaw); fare tekerleği (yalnız angleDelta), Ctrl/⌘ + tekerlek ve
//     iki parmak sıkıştırma yakınlaştırır (0,8–6): imlecin (sıkıştırma merkezinin) altındaki zemin noktası yerinde
//     kalır. Sağ tuş ya da Shift + sol sürükleme yatayda döndürür, dikeyde eğer (15–70; tam boy 90°); iki parmak
//     döndürme döndürür. Yüz sürüklemede yeniden seçilmez (OrmanCizimi.yuz).
//   Fidan: etkileşim yok.
// Çift tık (Ada, Harita) ilk görünüşe döner. Rüzgâr salınımı yalnız etkin ve görünürken (~30 kare/sn, OrmanCizimi
// zamanlayıcısı); başka zaman bekleyen kare yoksa çizim yok. Koyu temada gece ışığı (Kotlin ForestLighting.forTheme).
// Masaüstü Orman Task 12: sürükleme küçük bir eşiği (surukleEsigi) aşınca başlar (tık titremesi ve çift tık görünüşü
// kaydırmaz); haritada sürükleme üst öğelere kaptırılmaz; kaydırma sahnenin sınırında durur (orman ekrandan
// sürüklenip kaybolmaz); pencere simge durumundayken rüzgâr durur; macOS'ta fiziksel Ctrl (Qt MetaModifier) +
// tekerlek de ⌘ gibi yakınlaştırır; adada dokunmatik yüzeyin çapraz kaydırması hareket başında bir eksene kilitlenir
// (yatay: döndürür; dikey: sayfaya). cerceveAlani / cerceveCarpani / cizilenOrtada: OrmanCizimi'nin ekrandaki
// yerleşimi (tuvalin çerçeve kuralı).
Item {
    id: gorunum

    enum Tur { Ada, Harita, Fidan }   // OrmanGorusu::Tur sırası

    property var sahne
    property int tur: OrmanGorunumu.Ada
    property bool etkin: true
    readonly property bool cizilebilir: cizim.cizilebilir
    property alias cerceveAlani: cizim.cerceveAlani
    property alias cerceveCarpani: cizim.cerceveCarpani
    property alias cizilenOrtada: cizim.cizilenOrtada
    readonly property real surukleEsigi: 4   // piksel

    function ilkGorunus() {
        cizim.ilkGorunus()
    }

    // Ekrandaki (dx, dy) piksel kaymasının zemindeki karşılığı, piksel başına bir birim (Kotlin ForestIsland MAP:
    // sağ = (cos a, −sin a), geri = (−sin a, −cos a), a = yüz + yaw).
    function zeminYonu(dx, dy) {
        const a = (cizim.yuz + cizim.yaw) * Math.PI / 180
        const sagX = Math.cos(a), sagZ = -Math.sin(a)
        const geriX = -Math.sin(a), geriZ = -Math.cos(a)
        return Qt.vector2d(dx * sagX - dy * geriX, dx * sagZ - dy * geriZ)
    }

    function birimPiksel(yakinlik) {
        return 60 / yakinlik / Math.max(1, width)
    }

    // Kaydırma sahnenin sınırında durur: bakılan nokta sahnenin yarı boyundan uzağa gitmez (orman ekranda kalır).
    function sinirla(k) {
        const s = cizim.sahneSiniri
        const yx = Math.max(1, s.width / 2), yz = Math.max(1, s.height / 2)
        return Qt.vector2d(Math.max(-yx, Math.min(yx, k.x)), Math.max(-yz, Math.min(yz, k.y)))
    }

    // Zemin parmağın (imlecin) altında kalarak kayar.
    function kaydir(dx, dy) {
        const y = zeminYonu(dx, dy).times(birimPiksel(cizim.yakinlik))
        cizim.kaydirma = sinirla(cizim.kaydirma.minus(y))
    }

    // (px, py) altındaki zemin noktası yerinde kalır: önce ve sonra imlecin altındaki nokta (kameradan, hedefin
    // yüksekliğindeki düzlemde) bulunur, fark kaydırmaya eklenir (kaydırma bütün sahneyi öteler: tam düzeltme).
    function yakinlas(carpan, px, py) {
        const z0 = cizim.yakinlik
        const z1 = Math.max(0.8, Math.min(6, z0 * carpan))
        if (Math.abs(z1 - z0) < 1e-6)
            return
        const once = cizim.zeminNoktasi(px, py)
        cizim.yakinlik = z1
        const sonra = cizim.zeminNoktasi(px, py)
        if (once && sonra)
            cizim.kaydirma = sinirla(cizim.kaydirma.plus(Qt.vector2d(once.x - sonra.x, once.z - sonra.z)))
    }

    function dondur(dx) {
        cizim.yaw -= dx / Math.max(1, width) * 180
    }

    function eg(dy) {
        cizim.egim = Math.max(15, Math.min(70, cizim.egim + dy / Math.max(1, height) * 90))
    }

    OrmanCizimi {
        id: cizim
        objectName: "ormanCizimi"
        anchors.fill: parent
        visible: cizilebilir
        sahne: gorunum.sahne
        tur: gorunum.tur
        gece: Tema.koyu
        canli: gorunum.etkin && gorunum.visible && cizilebilir && gorunum.Window.visibility !== Window.Minimized
               && gorunum.Window.visibility !== Window.Hidden
    }

    MouseArea {
        id: fare
        objectName: "ormanFaresi"
        anchors.fill: parent
        enabled: gorunum.tur !== OrmanGorunumu.Fidan && gorunum.cizilebilir
        acceptedButtons: gorunum.tur === OrmanGorunumu.Harita ? Qt.LeftButton | Qt.RightButton : Qt.LeftButton
        cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
        // Haritada sürükleme (kaydırma, döndürme) üst öğelere (Flickable, StackView) kaptırılmaz.
        // Dokunmatik ekrandan üretilen fare olayında kaptırılır: iki parmak sıkıştırmayı PinchHandler alabilsin.
        preventStealing: gorunum.tur === OrmanGorunumu.Harita && gercekFare

        property bool gercekFare: true
        property point son
        property point bas
        property bool suruklenir: false
        property bool dondurur: false

        onPressed: (olay) => {
            son = Qt.point(olay.x, olay.y)
            bas = son
            suruklenir = false
            gercekFare = olay.source === Qt.MouseEventNotSynthesized
            dondurur = olay.button === Qt.RightButton || (olay.modifiers & Qt.ShiftModifier) !== 0
        }
        onPositionChanged: (olay) => {
            // Eşik aşılana dek görünüş kımıldamaz (tık titremesi, çift tıkın ikinci basışı).
            if (!suruklenir) {
                if (Math.hypot(olay.x - bas.x, olay.y - bas.y) < gorunum.surukleEsigi)
                    return
                suruklenir = true
            }
            const dx = olay.x - son.x
            const dy = olay.y - son.y
            son = Qt.point(olay.x, olay.y)
            if (gorunum.tur === OrmanGorunumu.Ada) {
                gorunum.dondur(dx)
            } else if (dondurur) {
                gorunum.dondur(dx)
                gorunum.eg(dy)
            } else {
                gorunum.kaydir(dx, dy)
            }
        }
        onDoubleClicked: {
            suruklenir = false
            gorunum.ilkGorunus()
        }

        // Adada dokunmatik yüzey kaydırmasının ekseni (""/"yatay"/"dikey"): hareket başında (ScrollBegin ya da 200 ms
        // sessizlikten sonra) ilk 4 piksel hangi yöne daha çoksa o; hareket sürdükçe değişmez. Sessizlik olayların kendi zaman
        // damgasından ölçülür (cizim.tekerlekZamani: QML WheelEvent zaman taşımaz, pencere süzgecinden; yoksa işlenme anı):
        // ne geç tetiklenen bir zamanlayıcı ne de takılan olay döngüsü yeni hareketi eskisinin kilidinde tutar.
        property string eksen: ""
        property point birikim: Qt.point(0, 0)
        // Son dokunmatik yüzey olayının zaman damgası ve işlenme anı (ms). m-i (dal sonu): iki saat karıştırılmaz; damgası olan
        // ile olmayan olay arka arkaya gelirse sessizlik işlenme anlarından ölçülür (yoksa kilit boş yere çözülürdü).
        property real sonTekerlek: 0
        property real sonIslenme: 0

        // pixelDelta: dokunmatik yüzey (macOS; Linux'ta sürücüye göre); yalnız angleDelta: fare tekerleği.
        // ⌘ (macOS'ta Qt ControlModifier) ya da Ctrl (macOS'ta MetaModifier; Linux'ta ControlModifier) + tekerlek.
        onWheel: (olay) => {
            const p = olay.pixelDelta
            const a = olay.angleDelta
            const ctrl = (olay.modifiers & (Qt.ControlModifier | Qt.MetaModifier)) !== 0
            const yuzey = p.x !== 0 || p.y !== 0
            if (gorunum.tur === OrmanGorunumu.Harita) {
                if (ctrl || !yuzey) {
                    const d = a.y !== 0 ? a.y : p.y
                    if (d === 0) {
                        olay.accepted = false
                        return
                    }
                    gorunum.yakinlas(Math.pow(1.2, d / 120), olay.x, olay.y)
                } else {
                    gorunum.kaydir(p.x, p.y)
                }
            } else if (gorunum.tur === OrmanGorunumu.Ada && yuzey && !ctrl) {
                const damga = cizim.tekerlekZamani()
                const islenme = Date.now()
                const sessizlik = damga > 0 && sonTekerlek > 0 ? damga - sonTekerlek : islenme - sonIslenme
                if (olay.phase === Qt.ScrollBegin || Math.abs(sessizlik) > 200) {
                    eksen = ""
                    birikim = Qt.point(0, 0)
                }
                sonTekerlek = damga
                sonIslenme = islenme
                if (eksen === "") {
                    birikim = Qt.point(birikim.x + p.x, birikim.y + p.y)
                    if (Math.abs(birikim.x) + Math.abs(birikim.y) >= 4)
                        eksen = Math.abs(birikim.x) > Math.abs(birikim.y) ? "yatay" : "dikey"
                    else if (Math.abs(p.x) <= Math.abs(p.y)) {
                        olay.accepted = false   // karar verilene dek dikey kayma sayfaya
                        return
                    }
                }
                if (eksen === "dikey") {
                    olay.accepted = false
                    return
                }
                gorunum.dondur(p.x)
            } else {
                olay.accepted = false
            }
        }

        // Dokunmatik yüzey (yerel sıkıştırma/döndürme jesti) ve ekran: iki parmak sıkıştırma yakınlaştırır, döndürme
        // döndürür, birlikte kayma kaydırır (Kotlin detectTransformGestures). Fare alanının içinde: olaylar ona fare
        // alanından önce gelir.
        PinchHandler {
            target: null
            enabled: gorunum.tur === OrmanGorunumu.Harita
            onScaleChanged: (carpan) => gorunum.yakinlas(carpan, centroid.position.x, centroid.position.y)
            onRotationChanged: (aci) => { cizim.yaw -= aci }
            // Kayma yalnız dokunmatik ekranda: dokunmatik yüzey iki parmakla tekerlek olayıyla kaydırır; yerel jestte
            // Qt kaymayı (0, 0) basış noktasından hesaplıyor (ölçüldü: 450 px sıçrama).
            onTranslationChanged: (kayma) => {
                if (centroid.device && centroid.device.type === PointerDevice.TouchScreen)
                    gorunum.kaydir(kayma.x, kayma.y)
            }
        }
    }

    // QRhi yokken: orman yerine buzlu cam kart. Yazılım arka ucunda gölge ve bulanıklık (ShaderEffect) yok.
    CamPanel {
        id: kart
        objectName: "cizilemiyorKarti"
        readonly property real yatayIc: 22 + Tema.kalin
        readonly property real dikeyIc: 18 + Tema.kalin
        visible: !gorunum.cizilebilir
        anchors.centerIn: parent
        // Yazı iki satır: açıklama parantezle ikinci satıra düşer (sığmazsa sarılır).
        width: Math.min(Math.ceil(Math.max(ilkSatir.advanceWidth, ikinciSatir.advanceWidth)) + 2 + 2 * yatayIc,
                        Math.max(0, gorunum.width - 32))
        height: kartYazisi.height + 2 * dikeyIc
        golgeli: GraphicsInfo.api !== GraphicsInfo.Software
        camli: golgeli
        Accessible.role: Accessible.StaticText
        Accessible.name: kartYazisi.text

        Yazi {
            id: kartYazisi
            objectName: "cizilemiyorYazisi"
            x: kart.yatayIc
            y: kart.dikeyIc
            width: kart.width - 2 * kart.yatayIc
            punto: 14
            satirAraligi: 1.4
            wrapMode: Text.Wrap
            horizontalAlignment: Text.AlignHCenter
            color: kart.yaziRengi
            text: ilkSatir.text + " " + ikinciSatir.text
        }
        TextMetrics {
            id: ilkSatir
            font: kartYazisi.font
            text: "Bu bilgisayarda orman çizilemiyor"
        }
        TextMetrics {
            id: ikinciSatir
            font: kartYazisi.font
            text: "(grafik sürücüsü desteklemiyor)."
        }
    }
}
