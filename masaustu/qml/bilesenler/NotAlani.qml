import QtQuick
import QtQuick.Controls.Basic
import KelamOkur

// Defter'de notun yazıldığı alan: düz metin (düzenleme metni, NotBloklari.h: "# " başlık, "- " madde, "1. " numaralı,
// "> " alıntı, "[ ] " onay kutusu, `**kalın**`, `*eğik*`); işaretler yazarken boyanır (NotBicimleyici). Kaydet düğmesi yok:
// her değişiklik `yazildi(metin)` ile bildirilir, kaydetme zamanı modelindir.
//   - Satır başında (ya da boşluktan sonra) `/`: biçim menüsü. Yazdıkça süzülür; ↑ ↓ gezer, Enter ya da Sekme seçer, Esc
//     kapatır. Seçilen biçim satırın önekidir, satırın eski önekinin yerine geçer.
//   - Ctrl+B / Ctrl+I: seçimi (seçim yoksa imleçteki kelimeyi) `**` / `*` ile sarar; sarılıysa açar.
//   - Enter: madde, numara ve onay kutusu satırı sürer; boş maddede listeden çıkar.
//   - Esc: odağı bırakır (`odakBirakildi`); panel açık kalır.
// Yazılamayan not (salt okunur, kaydetmeyen kip) biçimiyle çizilir, `**` gibi işaretleri görünmez (P28): `okunur` alanı
// düzenleme alanının yerine geçer; o arkada metnini ve geri alma geçmişini korur.
// Sayfanın notlarında (`grupta`, P27) çerçeveyi Defter çizer: parçalar (`ilk`, `son`) tek yazı gibi akar, oklar ve geri silme
// komşu parçaya geçer (`komsuyaGec`), başka cihazın parçasının sonuna yazılan `devamaYaz`la bu cihazın parçasına gider (grubun
// sonunda devam parçası, ortada ardındaki parçanın başı).
// Parçanın sonunda NotIsareti durur (`bilgi`); basılınca `bilgiIstendi`.
// Dışarıdan gelen `metin` (eşitleme) alana yalnız farklıysa konur; imleç yazıdaki yerinde kalır. Bütün yazı silinince alanın altında
// "Bu not silinsin mi?" sorulur (§7.3; Evet / Hayır): `silinsin` ya da `vazgecildi`. Hayır'da yazı geri gelir. Panel
// kapatılırken Defter hemen sordurur (`silmeyiSor`): klavye "Evet"te durur, Enter basar, Esc "Hayır"dır.
FocusScope {
    id: kok
    objectName: "notAlaniKabi"

    property string metin
    property bool saltOkunur: false      // Anytype'ta Okur'un gösteremediği biçim var
    // Vurgu notu (Görev 9b, §7.10): alan vurgunun renginde yazılır: kenar (doygun) ve aynı rengin açık zemini; yazı
    // okunaklı mürekkep renginde kalır. Saydamsa olağan not alanı.
    property color kenar: "transparent"
    property color zemin: "transparent"
    readonly property bool renkli: kenar.a > 0
    property bool kaydetmiyor: false     // başka cihaz kaydediyor (§5.5)
    property var palet: Tema.okuyucu
    readonly property alias yazi: alan.text
    readonly property alias alan: alan
    property Item gorunenAlan: alan
    readonly property bool yazilabilir: !saltOkunur && !kaydetmiyor
    property bool grupta: false
    property bool ilk: true
    property bool son: true
    property bool devam: false           // henüz kaydı yok: boşalınca silme sorulmaz
    property bool taslak: false          // "Not al"ın taslağı (Görev 9): devam gibi, ama boşken de yer kaplar ve "Notunu yaz" der
    property bool kartUstunde: false     // fare kartın (grubun) üstünde: boş devam ipucunu gösterir
    property string bilgi                // işaretin yazısı; boşsa işaret yok
    property bool cakisma: false
    property var komsuyaGec: (yon) => false      // -1 önceki, 1 sonraki parça; geçildiyse true
    property var devamaYaz: (ek) => false        // sona yazılan; devam parçasına gittiyse true
    property alias isaret: isaret
    property var ipucuYeri: null         // işaretin ipucu nerede açılır (NotIsareti.ipucuYeri)
    property string erisimAdi: "Not"     // ekran okuyucu: "Not, <tarih>, <söz>"
    readonly property bool menuAcik: egikCizgi >= 0 && uyanlar.length > 0
    property bool dolduydu: false
    readonly property bool bosaldi: yazilabilir && !devam && dolduydu && alan.text.trim().length === 0
    property bool soruGorunur: false

    signal yazildi(string metin)
    signal silinsin()
    signal vazgecildi()
    signal odakBirakildi()
    signal bilgiIstendi()
    // İmleç görünür kalsın: kutu bu öğenin koordinatında.
    signal imlecOynadi(rect kutu)

    // Tam piksel: grubun çerçevesi satır satır çizilir, ek yeri belli olmasın.
    implicitHeight: sakin ? sakinBoy
                          : Math.ceil(gorunenAlan.height + (altSatir.visible ? altSatir.height + (grupta ? 12 : 6) : 0))
    readonly property real pay: 10 + Tema.kalin
    readonly property real ustPay: grupta && !ilk ? 2 : pay
    // Salt okunurun altında açıklama var: alttaki boşluğu o verir.
    readonly property real altPay: grupta && (!son || saltOkunur) ? 2 : pay
    readonly property real sagPay: pay + (bilgi.length > 0 ? 14 : 0)   // satır sonundaki işarete yer
    // Not yazısı kadardır, odakla büyümez (8c düzeltme turu 3, Mi-d: kısa nota basınca liste itilmez). Defter'de boş yeni not
    // açılmaz (yeni not NotDuzenleyici'de yazılır): iki satırlık yazma payına gerek yok.
    property real enAzYukseklik: 0       // düzenleyici penceresinde (Notlar) yazma payı
    readonly property real enAzBoy: Math.max(olcu.lineSpacing + ustPay + altPay, enAzYukseklik)
    // Boş devam parçası odaksızken yer kaplamaz (G2'): kartın görünen sonu önceki parçadır (Defter onu `son` sayar, alt payı
    // ve çerçevenin alt köşeleri onda).
    readonly property bool sakin: devam && !taslak && alan.length === 0 && !alan.activeFocus && !soruGorunur
    readonly property real sakinBoy: 0
    height: implicitHeight

    function odakla(basta, yer) {
        gorunenAlan.forceActiveFocus()
        gorunenAlan.cursorPosition = yer !== undefined ? Math.min(yer, gorunenAlan.length) : basta ? 0 : gorunenAlan.length
        // İmleç zaten oradaysa cursorRectangle değişmez: panelden uzun notta kaydırma ayrıca istenir; satır yerleşince bir kez daha.
        imleciGoster()
        Qt.callLater(imleciGoster)
    }
    function imleciGoster() {
        if (gorunenAlan.activeFocus)
            imlecOynadi(gorunenAlan.cursorRectangle)
    }
    // Kip değişince odak görünen alanda kalır (gizlenen alan odağı düşürür: önce bakılır).
    function alaniSec() {
        const odakta = gorunenAlan.activeFocus
        gorunenAlan = yazilabilir ? alan : okunur
        Qt.callLater(isaret.yerles)
        if (odakta)
            gorunenAlan.forceActiveFocus()
    }
    onYazilabilirChanged: alaniSec()

    property bool aktariliyor: false
    function metniAl() {
        if (alan.text === metin)
            return
        // İmleçten önceye giren ya da çıkan yazı imleci de kaydırır.
        const eski = alan.text
        let yer = alan.cursorPosition, ortak = 0
        while (ortak < yer && eski[ortak] === metin[ortak])
            ++ortak
        if (ortak < yer && metin.endsWith(eski.slice(yer)))
            yer += metin.length - eski.length
        aktariliyor = true
        alan.text = metin
        alan.cursorPosition = Math.max(0, Math.min(yer, alan.length))
        aktariliyor = false
        if (metin.trim().length > 0) {
            dolduydu = true
            soruGorunur = false
        }
    }
    onMetinChanged: metniAl()
    Component.onCompleted: {
        alaniSec()
        metniAl()
    }
    property bool kapanista: false       // soru panel kapatılırken soruldu
    function silmeyiSor() {
        if (!yazilabilir || devam || alan.text.trim().length > 0)
            return false
        dolduydu = true                  // kaydırılıp yeniden kurulan alan notun dolu hâlini görmedi
        soruGorunur = true
        kapanista = true
        soruKorumasi.restart()
        evet.forceActiveFocus(Qt.TabFocusReason)
        return true
    }
    // Kapatan Esc hızla iki kez basılırsa ikincisi soruyu görülmeden yanıtlamaz.
    Timer { id: soruKorumasi; interval: 400 }
    onBosaldiChanged: {
        if (bosaldi)
            soruSaati.restart()
        else {
            soruSaati.stop()
            soruGorunur = false
        }
    }
    // Ekran okuyucuya son duyurulan (sınamalar okur): AlertMessage satırı görünür olunca Qt Quick kendiliğinden duyurmaz
    // (dal denetimi M4).
    property string sonDuyuru: ""
    // Soru duyurulur ve panelin altında kalmaz.
    onSoruGorunurChanged: {
        if (!soruGorunur) {
            kapanista = false
            return
        }
        sonDuyuru = "Bu not silinsin mi? Evet ya da Hayır."
        kok.Accessible.announce(sonDuyuru)
        Qt.callLater(() => kok.imlecOynadi(Qt.rect(0, altSatir.y, width, altSatir.height)))
    }
    // Hemen sorulmaz: yazıyı seçip yenisini yazan kullanıcı soruyu görmesin.
    Timer {
        id: soruSaati
        interval: 900
        onTriggered: kok.soruGorunur = kok.bosaldi
    }

    // Sekme yazı değil gezinmedir: klavyeyle alandan çıkılabilsin.
    function sekmeyleCik(oge, olay) {
        const ileri = olay.key === Qt.Key_Tab && !(olay.modifiers & Qt.ShiftModifier)
        const o = oge.nextItemInFocusChain(ileri)
        if (o)
            o.forceActiveFocus(ileri ? Qt.TabFocusReason : Qt.BacktabFocusReason)
        olay.accepted = true
    }

    // İmleç yazının ucundayken komşu parçaya.
    function ucaGeldi(olay) {
        const k = olay.key, a = gorunenAlan
        if (!grupta || (olay.modifiers & ~Qt.KeypadModifier) || a.selectionStart !== a.selectionEnd)
            return false
        const r = a.cursorRectangle
        if ((k === Qt.Key_Left && a.cursorPosition === 0) || (k === Qt.Key_Backspace && a.length === 0)
                || (k === Qt.Key_Up && r.y < a.topPadding + r.height / 2))
            return komsuyaGec(-1)
        if ((k === Qt.Key_Right && a.cursorPosition === a.length)
                || (k === Qt.Key_Down && r.y + r.height * 1.5 > a.topPadding + a.contentHeight))
            return komsuyaGec(1)
        return false
    }

    // Kaçış ("\- süt", "2\*3"; NotBicimleyici'deki kuralla aynı): ters bölü görünmez, ardındaki işaretle tek harf gibidir.
    function kacisMi(i) { return alan.text[i] === "\\" && /^[!-\/:-@\[-`{-~]$/.test(alan.text[i + 1] || "") }
    // Oklar kaçışın içinde durmaz, geri silme ve Delete ikisini birlikte siler. true: olay işlendi.
    function kacisiAtla(olay) {
        const k = olay.key, a = alan, p = a.cursorPosition
        if ((olay.modifiers & ~(Qt.KeypadModifier | Qt.ShiftModifier)) || (k !== Qt.Key_Backspace && k !== Qt.Key_Delete
                && k !== Qt.Key_Left && k !== Qt.Key_Right))
            return false
        const geri = k === Qt.Key_Backspace || k === Qt.Key_Left
        const bas = geri ? p - 2 : p
        if (bas < 0 || !kacisMi(bas))
            return false
        if (k === Qt.Key_Backspace || k === Qt.Key_Delete) {
            if (!yazilabilir || a.selectionStart !== a.selectionEnd || (olay.modifiers & Qt.ShiftModifier))
                return false
            a.remove(bas, bas + 2)
            return true
        }
        if (olay.modifiers & Qt.ShiftModifier) {
            const sabit = a.selectionStart === p ? a.selectionEnd : a.selectionStart
            a.select(sabit, geri ? bas : bas + 2)
        } else {
            if (a.selectionStart !== a.selectionEnd)
                return false
            a.cursorPosition = geri ? bas : bas + 2
        }
        return true
    }

    // Kaçış taşıyan seçim kopyalanırken (Ctrl+C, Ctrl+X) panoya ters bölü gitmez: seçimin düz metni ve HTML'i (Mi-3).
    function kacissizKopyala(olay) {
        const a = alan
        if (!(olay.matches(StandardKey.Copy) || olay.matches(StandardKey.Cut)) || a.selectionStart === a.selectionEnd)
            return false
        const secim = a.text.slice(a.selectionStart, a.selectionEnd)
        if (!/\\[!-\/:-@\[-`{-~]/.test(secim))
            return false
        Yardimci.notuKopyala(secim)
        if (olay.matches(StandardKey.Cut) && yazilabilir)
            a.remove(a.selectionStart, a.selectionEnd)
        return true
    }

    // Fare olayı işlendikten sonra (imleç yerini bulunca) bakılır; arada yazı değiştiyse (tuş) bir şey yapılmaz.
    function kacistanCikSonra() {
        const yazi = alan.text
        Qt.callLater(() => {
            if (alan.text === yazi && alan.selectionStart === alan.selectionEnd && kacisMi(alan.cursorPosition - 1))
                alan.cursorPosition = alan.cursorPosition - 1
        })
    }
    // Yazı değiştirmeyen dikey ve sözcük gezinmesi (Mi-y): imleç yerini bulunca aynı ertelenmiş denetim. Sözcük adımı
    // Linux/Windows'ta Ctrl+ok, macOS'ta Option (Alt) + ok.
    function gezinmeMi(olay) {
        const k = olay.key
        if (k === Qt.Key_Up || k === Qt.Key_Down || k === Qt.Key_PageUp || k === Qt.Key_PageDown)
            return true
        return (olay.modifiers & (Qt.ControlModifier | Qt.AltModifier)) && (k === Qt.Key_Left || k === Qt.Key_Right)
    }
    // Seçimin kaçışsız hâli; seçimde kaçış yoksa boş (Qt'nin koyduğu doğrudur).
    function birincilMetin() {
        const a = alan
        const secim = a.text.slice(a.selectionStart, a.selectionEnd)
        return /\\[!-\/:-@\[-`{-~]/.test(secim) ? Yardimci.notMetni(secim) : ""
    }
    function birincileKoy() {
        const m = birincilMetin()
        if (m.length > 0)
            Yardimci.birincilSecimeKoy(m)
    }

    // ---- Satırlar ve biçimler ----

    readonly property var bicimler: [
        { ad: "Başlık 1", onek: "# ", imge: "#" },
        { ad: "Başlık 2", onek: "## ", imge: "##" },
        { ad: "Madde", onek: "- ", imge: "–" },
        { ad: "Numaralı", onek: "1. ", imge: "1." },
        { ad: "Alıntı", onek: "> ", imge: ">" },
        { ad: "Onay kutusu", onek: "[ ] ", imge: "☐" }
    ]
    readonly property var onekKalibi: /^(### |## |# |- |1\. |> |\[ \] |\[x\] )/

    function bastaBosluk(s) { return s.match(/^\s*/)[0].length }
    function sondaBosluk(s) { return s.match(/\s*$/)[0].length }
    function satirBasi(konum) { return alan.text.lastIndexOf("\n", konum - 1) + 1 }
    function satirSonu(konum) {
        const s = alan.text.indexOf("\n", konum)
        return s < 0 ? alan.length : s
    }

    // Satırın biçimini verir: önek satırın başına, varsa eskisinin yerine. [bas, son) menüyü açan "/…" yazısı, silinir.
    function bicimVer(onek, bas, son) {
        alan.remove(bas, son)
        const b = satirBasi(bas)
        const eski = alan.text.slice(b, satirSonu(b)).match(onekKalibi)
        const eskiBoy = eski ? eski[0].length : 0
        if (eskiBoy > 0)
            alan.remove(b, b + eskiBoy)
        alan.insert(b, onek)
        alan.cursorPosition = Math.max(b, bas - eskiBoy) + onek.length
    }

    // Seçimi `im` ("**" ya da "*") ile sarar; sarılıysa açar. Vurgu satır aşmaz: çok satırlı seçimde her satır ayrı.
    function sar(im) {
        if (!yazilabilir)
            return
        let bas = alan.selectionStart, son = alan.selectionEnd
        if (bas === son) {
            const harf = /[^\s.,;:!?…"“”«»()\[\]{}<>*\/–—-]/
            while (bas > 0 && harf.test(alan.text[bas - 1])) --bas
            while (son < alan.length && harf.test(alan.text[son])) ++son
            if (bas === son)
                return
        }
        const n = im.length
        const yildiz = (i, yon) => {
            let k = 0
            while (alan.text[i] === "*") { ++k; i += yon }
            return k
        }
        // Bu işaret uçlarda var mı: 1 → eğik, 2 → kalın, 3 → ikisi.
        const sarili = (k) => n === 2 ? k >= 2 : k === 1 || k >= 3
        const ic = alan.text.slice(bas, son)
        if (ic.length > 2 * n && sarili(yildiz(bas, 1)) && sarili(yildiz(son - 1, -1))) {
            alan.remove(son - n, son)
            alan.remove(bas, bas + n)
            alan.select(bas, son - 2 * n)
            return
        }
        if (bas >= n && sarili(yildiz(bas - 1, -1)) && sarili(yildiz(son, 1))) {
            alan.remove(son, son + n)
            alan.remove(bas - n, bas)
            alan.select(bas - n, son - n)
            return
        }
        const satirlar = ic.split("\n")
        let i = son, eklenen = 0
        for (let k = satirlar.length - 1; k >= 0; --k) {
            const s = satirlar[k]
            const b = i - s.length
            const onek = b === satirBasi(b) ? (s.match(onekKalibi) || [""])[0].length : 0
            const govde = s.slice(onek)
            const on = bastaBosluk(govde), arka = sondaBosluk(govde)
            if (govde.trim().length > 0) {
                alan.insert(i - arka, im)
                alan.insert(b + onek + on, im)
                eklenen += 2 * n
            }
            i = b - 1
        }
        if (satirlar.length === 1 && eklenen > 0) {
            const on = bastaBosluk(ic), arka = sondaBosluk(ic)
            alan.select(bas + on + n, son - arka + n)
        } else {
            alan.select(bas, son + eklenen)
        }
    }

    // Enter: liste satırı sürer. false: sıradan satır sonu.
    function satirBol() {
        if (alan.selectionStart !== alan.selectionEnd)
            return false
        const b = satirBasi(alan.cursorPosition)
        const s = alan.text.slice(b, satirSonu(b))
        const onek = (s.match(/^(- |1\. |\[ \] |\[x\] )/) || [""])[0]
        if (onek.length === 0 || alan.cursorPosition < b + onek.length)
            return false
        if (s.trim() === onek.trim()) {
            alan.remove(b, b + s.length)
            return true
        }
        alan.insert(alan.cursorPosition, "\n" + (onek === "[x] " ? "[ ] " : onek))
        return true
    }

    // ---- `/` menüsü ----

    // Menüyü açan "/": konumu; yoksa -1. Satır başında ya da boşluktan sonra, imlece kadar yalnız harf ve boşluk.
    property int egikCizgi: -1
    property int menuyuKapatan: -1   // Esc'yle kapatılan "/": yeniden açılmaz
    readonly property var uyanlar: {
        const s = egikCizgi < 0 ? "" : katla(alan.text.slice(egikCizgi + 1, alan.cursorPosition))
        return bicimler.filter((b) => katla(b.ad).startsWith(s) || (s.length > 1 && katla(b.ad).indexOf(s) >= 0))
    }
    // "baslik" da "Başlık"ı bulsun.
    function katla(s) {
        const harfler = { "İ": "I", "Ş": "S", "Ç": "C", "Ğ": "G", "Ö": "O", "Ü": "U" }
        return Yardimci.buyukHarf(s).replace(/[İŞÇĞÖÜ]/g, (h) => harfler[h])
    }
    function menuyuDenetle() {
        let yer = -1
        if (yazilabilir && alan.activeFocus && alan.selectionStart === alan.selectionEnd) {
            const b = satirBasi(alan.cursorPosition)
            const m = alan.text.slice(b, alan.cursorPosition).match(/(^|\s)\/([^\s\/]*( \S*)?)$/)
            if (m)
                yer = b + m.index + m[1].length
        }
        if (yer < 0 || yer !== menuyuKapatan)
            menuyuKapatan = -1
        egikCizgi = yer === menuyuKapatan ? -1 : yer
    }
    onMenuAcikChanged: {
        if (menuAcik) {
            bicimListesi.currentIndex = 0
            bicimMenusu.open()
        } else {
            bicimMenusu.close()
        }
    }
    function menudenSec(sira) {
        const b = uyanlar[sira]
        const bas = egikCizgi, son = alan.cursorPosition
        egikCizgi = -1
        if (b && bas >= 0)
            bicimVer(b.onek, bas, son)
    }

    TextArea {
        id: alan
        objectName: "defterNotAlani"
        width: kok.width
        height: kok.sakin ? kok.sakinBoy : Math.ceil(Math.max(implicitHeight, kok.enAzBoy))
        padding: kok.pay
        topPadding: kok.ustPay
        bottomPadding: kok.altPay
        rightPadding: kok.sagPay
        wrapMode: TextEdit.Wrap
        textFormat: TextEdit.PlainText
        readOnly: !kok.yazilabilir
        visible: kok.gorunenAlan === alan
        activeFocusOnTab: true
        placeholderText: !kok.devam || kok.taslak ? "Notunu yaz" : activeFocus ? "Devamını yaz…" : ""
        placeholderTextColor: kok.palet.soluk
        color: kok.palet.govde
        selectionColor: kok.palet.vurguCizgisi
        selectedTextColor: kok.palet.murekkep
        // Ağırlık ekseni verilmez: kalın satır ve sözlerin ağırlığını adlı örnek verir (Dizgici.cpp'deki gibi).
        font.family: Tema.arayuzAilesi
        font.pixelSize: 14
        selectByMouse: true
        persistentSelection: false
        Accessible.name: kok.erisimAdi
        Accessible.description: "Biçim menüsü için satır başında eğik çizgi yaz"
        background: Rectangle {
            objectName: "notAlaniZemini"
            visible: !kok.grupta
            radius: Tema.yaricap
            color: kok.renkli ? kok.zemin : kok.palet.yuzey
            border.width: alan.activeFocus ? Tema.kalin + 1 : Tema.kalin
            border.color: kok.renkli ? kok.kenar : alan.activeFocus ? kok.palet.vurgu : kok.palet.cizgi
            antialiasing: true
            // Renkli kartta kenar odakta renk değiştirmez: odak ayrıca 3 px dışarıda 2 px halkayla belli (m7).
            Rectangle {
                objectName: "notAlaniOdakHalkasi"
                visible: kok.renkli && alan.activeFocus
                anchors.fill: parent
                anchors.margins: -3
                radius: parent.radius + 3
                color: "transparent"
                border.width: 2
                border.color: kok.kenar
                antialiasing: true
            }
        }

        onTextChanged: {
            if (!kok.aktariliyor) {
                const eski = kok.metin
                if (eski.length > 0 && text.length > eski.length && text.startsWith(eski)
                        && kok.devamaYaz(text.slice(eski.length)))
                    return
                if (text !== eski)
                    kok.yazildi(text)
                if (text.trim().length > 0)
                    kok.dolduydu = true
            }
            kok.menuyuDenetle()
        }
        onCursorPositionChanged: kok.menuyuDenetle()
        // Fareyle ters bölü ile işaretin arasına düşen imleç kaçışın önüne (Mi-3). Yalnız fareyle konunca ve güncel metne
        // bakarak (I-K): yazarken imleç sinyali yazı güncellenmeden gelir, kural orada yazıyı ters sıraya sokuyordu. Oklar
        // kacisiAtla'da.
        onPressed: kok.kacistanCikSonra()
        // X11 birincil seçimi (Mi-c): Qt seçimi ham koyar; kaçış varsa ters bölüsüz hâli üstüne yazılır.
        onSelectedTextChanged: Qt.callLater(kok.birincileKoy)
        onReleased: {
            kok.kacistanCikSonra()
            Qt.callLater(kok.birincileKoy)
        }
        onCursorRectangleChanged: if (activeFocus) kok.imlecOynadi(cursorRectangle)
        onActiveFocusChanged: {
            if (!activeFocus) {
                kok.egikCizgi = -1
                kok.soruGorunur = kok.bosaldi
            }
        }

        Keys.onPressed: (olay) => {
            const k = olay.key
            if (kok.menuAcik) {
                const n = kok.uyanlar.length
                if (k === Qt.Key_Down)
                    bicimListesi.currentIndex = (bicimListesi.currentIndex + 1) % n
                else if (k === Qt.Key_Up)
                    bicimListesi.currentIndex = (bicimListesi.currentIndex + n - 1) % n
                else if (k === Qt.Key_Return || k === Qt.Key_Enter || k === Qt.Key_Tab)
                    kok.menudenSec(bicimListesi.currentIndex)
                else if (k === Qt.Key_Escape) {
                    kok.menuyuKapatan = kok.egikCizgi
                    kok.egikCizgi = -1
                } else
                    return
                olay.accepted = true
                return
            }
            if (kok.gezinmeMi(olay))
                kok.kacistanCikSonra()
            if (k === Qt.Key_Escape) {
                kok.odakBirakildi()
                olay.accepted = true
            } else if (kok.ucaGeldi(olay) || kok.kacisiAtla(olay) || kok.kacissizKopyala(olay)) {
                olay.accepted = true
            } else if (olay.modifiers & Qt.ControlModifier) {
                if (k === Qt.Key_B || k === Qt.Key_I) {
                    kok.sar(k === Qt.Key_B ? "**" : "*")
                    olay.accepted = true
                }
            } else if ((k === Qt.Key_Return || k === Qt.Key_Enter) && !(olay.modifiers & Qt.ShiftModifier)) {
                olay.accepted = kok.yazilabilir && kok.satirBol()
            } else if (k === Qt.Key_Tab || k === Qt.Key_Backtab) {
                kok.sekmeyleCik(alan, olay)
            }
        }

        FontMetrics { id: olcu; font: alan.font }
        NotBicimleyici {
            belge: alan.textDocument
            isaretRengi: kok.palet.soluk
            solukRenk: kok.palet.soluk
        }

        Popup {
            id: bicimMenusu
            objectName: "bicimMenusu"
            readonly property real altta: alan.cursorRectangle.y + alan.cursorRectangle.height + 6
            x: Math.max(0, Math.min(alan.cursorRectangle.x - 12, alan.width - width))
            // Aşağıda yer yoksa imlecin üstüne açılır.
            y: {
                const pencere = alan.Window.window
                const ust = alan.cursorRectangle.y - height - 6
                if (!pencere || !visible)
                    return altta
                return alan.mapToItem(null, 0, altta + height).y > pencere.height - 12 ? ust : altta
            }
            width: 200
            padding: 6
            focus: false
            closePolicy: Popup.NoAutoClose
            enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 120 } }
            exit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 100 } }
            background: CamPanel {
                dolgu: kok.palet.yuzey
                kenarRengi: kok.palet.cizgi
                camli: false
            }
            contentItem: ListView {
                id: bicimListesi
                objectName: "bicimListesi"
                implicitHeight: contentHeight
                interactive: false
                model: kok.uyanlar
                onCountChanged: currentIndex = Math.max(0, Math.min(currentIndex, count - 1))
                Accessible.role: Accessible.PopupMenu
                Accessible.name: "Biçim menüsü"
                delegate: AbstractButton {
                    id: satir
                    required property var modelData
                    required property int index
                    objectName: "bicim" + index
                    width: bicimListesi.width
                    height: 34
                    hoverEnabled: true
                    focusPolicy: Qt.NoFocus
                    text: modelData.ad
                    Accessible.role: Accessible.MenuItem
                    Accessible.name: text
                    Accessible.selected: ListView.isCurrentItem
                    onHoveredChanged: if (hovered) bicimListesi.currentIndex = index
                    onClicked: kok.menudenSec(index)
                    background: Rectangle {
                        radius: 10
                        color: satir.ListView.isCurrentItem ? kok.palet.yumusakVurgu : "transparent"
                    }
                    contentItem: Item {
                        Yazi {
                            x: 6
                            width: 22
                            anchors.verticalCenter: parent.verticalCenter
                            horizontalAlignment: Text.AlignHCenter
                            text: satir.modelData.imge
                            punto: 13
                            agirlik: 600
                            color: satir.ListView.isCurrentItem ? kok.palet.vurgu : kok.palet.soluk
                        }
                        Yazi {
                            x: 38
                            anchors.verticalCenter: parent.verticalCenter
                            text: satir.text
                            punto: 14
                            color: kok.palet.murekkep
                        }
                    }
                }
            }
        }
    }

    TextArea {
        id: okunur
        objectName: "defterNotOkunur"
        visible: kok.gorunenAlan === okunur
        width: kok.width
        height: Math.ceil(Math.max(implicitHeight, kok.enAzBoy))
        padding: kok.pay
        topPadding: kok.ustPay
        bottomPadding: kok.altPay
        rightPadding: kok.sagPay
        wrapMode: TextEdit.Wrap
        textFormat: TextEdit.RichText
        readOnly: true
        activeFocusOnTab: true
        text: visible ? Yardimci.notHtml(kok.metin, kok.palet.soluk) : ""
        color: kok.palet.govde
        selectionColor: kok.palet.vurguCizgisi
        selectedTextColor: kok.palet.murekkep
        font: alan.font
        selectByMouse: true
        Accessible.name: kok.erisimAdi + (kok.saltOkunur ? ", salt okunur" : ", kaydedilmiyor")
        Accessible.description: Yardimci.notMetni(kok.metin)
        background: Rectangle {
            visible: !kok.grupta
            radius: Tema.yaricap
            color: kok.renkli ? kok.zemin : kok.palet.ic
            // Yazılamayan alan odakta yazılır gibi görünmez: soluk çerçeve (klavye yeri yine belli).
            border.width: okunur.activeFocus ? Tema.kalin + 1 : Tema.kalin
            border.color: kok.renkli ? kok.kenar : okunur.activeFocus ? kok.palet.soluk : kok.palet.cizgi
            antialiasing: true
        }
        // Kaydetmeyen kipte basınca neden yazılamadığı söylenir (§5.5; şeritteki metin).
        onPressed: if (kok.kaydetmiyor && !kok.saltOkunur) Bildirim.goster(AnytypeVekili.kaydetmiyorMetni(), 4000)
        onCursorRectangleChanged: if (activeFocus) kok.imlecOynadi(cursorRectangle)
        Keys.onPressed: (olay) => {
            if (olay.key === Qt.Key_Escape) {
                kok.odakBirakildi()
                olay.accepted = true
            } else if (olay.key === Qt.Key_Tab || olay.key === Qt.Key_Backtab) {
                kok.sekmeyleCik(okunur, olay)
            } else if (kok.ucaGeldi(olay)) {
                olay.accepted = true
            } else if ((olay.key === Qt.Key_Return || olay.key === Qt.Key_Enter) && kok.grupta && !olay.modifiers) {
                // Salt okunurda Enter yazmaz: sonraki parçaya (grubun sonundaysa devamına) geçer.
                olay.accepted = kok.komsuyaGec(1)
            }
        }
    }

    NotIsareti {
        id: isaret
        // Son yazılı satırın sonu; yazının dizgisi değiştikten sonra sorulur (değişirken belge henüz eski).
        property rect uc
        function yerles() {
            const a = kok.gorunenAlan
            uc = a.positionToRectangle(a === alan ? alan.text.replace(/\s+$/, "").length : a.length)
        }
        Connections {
            target: kok.gorunenAlan
            function onTextChanged() { Qt.callLater(isaret.yerles) }
            function onContentSizeChanged() { Qt.callLater(isaret.yerles) }
            function onWidthChanged() { Qt.callLater(isaret.yerles) }
            function onTopPaddingChanged() { Qt.callLater(isaret.yerles) }
        }
        Component.onCompleted: Qt.callLater(yerles)
        visible: kok.bilgi.length > 0 && kok.gorunenAlan.length > 0
        x: Math.min(uc.x + 1, kok.width - width - 2)
        y: uc.y - 5
        palet: kok.palet
        bilgi: kok.bilgi
        cakisma: kok.cakisma
        ipucuYeri: kok.ipucuYeri
        onClicked: kok.bilgiIstendi()
        onActiveFocusChanged: if (activeFocus) kok.imlecOynadi(Qt.rect(x, y, width, height))
    }

    // Boş devam odaksızken incedir: kartın alt payı (önceki parçanın altı dahil) basılınca yazma yeridir (G2').
    MouseArea {
        id: devamYeri
        objectName: "devamYeri"
        visible: kok.sakin
        y: -kok.pay - 1
        width: kok.width
        height: kok.pay + 1
        hoverEnabled: true
        cursorShape: Qt.IBeamCursor
        onClicked: kok.odakla(true)
    }
    // Kartın üstüne gelince alt kenarda soluk "Devamını yaz…": yazılacak yerin anlamı (kartı büyütmez; kenarın üstünde durur).
    Yazi {
        id: devamIpucu
        objectName: "devamIpucu"
        visible: kok.sakin && (kok.kartUstunde || devamYeri.containsMouse)
        x: Tema.yaricap + 8   // kartın alt köşesi açıkta kalır
        y: -height / 2 - Tema.kalin / 2
        z: 2
        text: "Devamını yaz…"
        punto: 12
        color: kok.palet.soluk
        Rectangle {
            z: -1
            x: -6
            width: parent.width + 12
            anchors.verticalCenter: parent.verticalCenter
            height: parent.height
            radius: height / 2
            color: kok.palet.yuzey
        }
    }

    // Alanın altı: silme sorusu ya da salt okunurluğun açıklaması.
    Item {
        id: altSatir
        x: kok.grupta ? alan.leftPadding + alan.textMargin : 0   // yazıyla aynı hizada
        y: kok.gorunenAlan.height + (kok.grupta ? 2 : 6)
        width: kok.width - 2 * x
        visible: kok.soruGorunur || kok.saltOkunur
        height: kok.soruGorunur ? soru.height : aciklama.height

        Yazi {
            id: aciklama
            objectName: "saltOkunurAciklamasi"
            visible: kok.saltOkunur && !kok.soruGorunur
            width: parent.width
            wrapMode: Text.Wrap
            text: "Bu notta Okur'un gösteremediği biçimler var. Anytype'ta düzenleyebilirsin."
            punto: 12
            satirAraligi: 1.4
            color: kok.palet.soluk
        }
        Flow {
            id: soru
            objectName: "silmeSorusu"
            visible: kok.soruGorunur
            width: parent.width
            spacing: 8
            Keys.onEscapePressed: (olay) => {
                olay.accepted = kok.kapanista
                if (kok.kapanista && !olay.isAutoRepeat && !soruKorumasi.running)
                    kok.vazgecildi()
            }
            Yazi {
                height: 32
                verticalAlignment: Text.AlignVCenter
                text: "Bu not silinsin mi?"
                punto: 13
                agirlik: 600
                color: kok.palet.murekkep
                Accessible.role: Accessible.AlertMessage
                Accessible.name: text
            }
            Dugme {
                id: evet
                objectName: "notuSil"
                text: "Evet"
                yukseklik: 32
                renk: Tema.hata
                focusPolicy: Qt.TabFocus
                Accessible.name: "Evet, notu sil"
                Keys.onReturnPressed: click()
                Keys.onEnterPressed: click()
                onClicked: kok.silinsin()
            }
            IkinciDugme {
                objectName: "silmektenVazgec"
                text: "Hayır"
                yukseklik: 32
                focusPolicy: Qt.TabFocus
                Accessible.name: "Hayır, not kalsın"
                Keys.onReturnPressed: click()
                Keys.onEnterPressed: click()
                onClicked: kok.vazgecildi()
            }
        }
    }
}
