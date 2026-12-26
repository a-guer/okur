import QtQuick
import QtQuick.Controls.Basic
import KelamOkur

// Eklenen kitabın kart menüsü (kitap ekleme Task 9): "Aslını indir…" ve "Kitabı sil"; Aşama 4'te başta "Grupla paylaş"
// ya da "Paylaşmayı bırak". Cam panel, 40 px satırlar; üstüne gelinen ya da klavyeyle seçilen satır boya dolgulu.
// ac(kitap, öge, x, y) kitabı bağlayıp noktada, dugmedenAc(kitap, düğme) düğmenin yanında açar.
//
// Paylaşma öğeleri kaydın hâlinden (KitapVekili.kitaplar): paylaşılıyorsa "Paylaşmayı bırak"; kendi eklediği (gruptan
// almadığı) ve sunucuda hazır kitapta "Grupla paylaş", PDF'te değil (G21: PDF'i yalnız sahip arşivden paylaşır).
// Bırakma biçimden bağımsızdır (G32: arşivden paylaşılmış PDF de buradan bırakılır).
// "Başlığı/yazarı düzenle" (S20, S39) EPUB/TXT'de (gruptan alınmış ve dönüşmekte olan dahil); PDF'in başlığını sahip
// düzeltir, PDF kartında çeviri başlatan, sürdüren ya da başlık düzenleyen öğe yoktur (Android eklenenMenusu ile aynı
// sıra: paylaşma, başlık düzenleme, Aslını indir, Kitabı sil).
// Yetkiyi sunucu verir; bu yalnız boşa istek yaptırmamak içindir. Gizli öğe yer kaplamaz, klavyeyle seçilmez.
Menu {
    id: menu
    objectName: "kitapMenusu"

    property var kitap: ({})
    // Kitabın kaydı (paylasildi, gruptan, durum, bicim); bulunamazsa boş.
    readonly property var kayit: {
        const kimlik = kitap.kimlik
        for (const k of KitapVekili.kitaplar)
            if (k.kimlik === kimlik)
                return k
        return ({})
    }
    readonly property bool pdf: (kayit.bicim || kitap.bicim || "") === "PDF"
    // Sunucuda kopyası olmayan kitap: sunucu isteyen öğeler gizlenir, yalnız "Kitabı sil" kalır.
    readonly property bool yalnizBurada: kayit.yalnizBurada === true
    readonly property bool birakilabilir: kayit.paylasildi === true
    readonly property bool paylasilabilir: !birakilabilir && !yalnizBurada && kayit.durum === "hazir" && kayit.gruptan !== true && !pdf
    readonly property bool bilgiDuzenlenir: kayit.kimlik !== undefined && !pdf && !yalnizBurada
    signal asliIstendi(var kitap)
    signal silIstendi(var kitap)
    signal paylasIstendi(var kitap)
    signal birakIstendi(var kitap)
    signal bilgiIstendi(var kitap)

    function ac(yeniKitap, oge, x, y) {
        kitap = yeniKitap
        popup(oge, x, y)
    }
    // Düğmenin altına; pencerede yer yoksa üstüne (düğme örtülmez).
    function dugmedenAc(yeniKitap, dugme) {
        const alt = dugme.mapToItem(null, 0, dugme.height).y + 6
        ac(yeniKitap, dugme, 0, alt + implicitHeight + margins <= dugme.Window.height ? dugme.height + 6 : -implicitHeight - 6)
    }

    width: 216
    margins: 12
    padding: 6 + Tema.kalin
    overlap: 0
    enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 90 } }
    exit: Transition { NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 80 } }
    background: CamPanel { yaricap: Math.min(Tema.yaricap, 14) }

    Satir {
        objectName: "menuGruplaPaylas"
        text: KitapVekili.metinler.GRUPLA_PAYLAS
        simge: "paylas"
        gosterilir: menu.paylasilabilir
        onTriggered: menu.paylasIstendi(menu.kitap)
    }
    Satir {
        objectName: "menuPaylasmayiBirak"
        text: KitapVekili.metinler.PAYLASMAYI_BIRAK
        simge: "paylasmayiBirak"
        gosterilir: menu.birakilabilir
        onTriggered: menu.birakIstendi(menu.kitap)
    }
    MenuSeparator {
        objectName: "menuPaylasmaAyraci"
        visible: menu.paylasilabilir || menu.birakilabilir
        height: visible ? implicitHeight : 0
        topPadding: 5
        bottomPadding: 5
        leftPadding: 10
        rightPadding: 10
        contentItem: Rectangle { implicitHeight: 1; color: Tema.cizgi }
    }
    Satir {
        objectName: "menuBilgiDuzenle"
        text: KitapVekili.metinler.BILGI_DUZENLE
        simge: "kalem"
        gosterilir: menu.bilgiDuzenlenir
        onTriggered: menu.bilgiIstendi(menu.kitap)
    }
    Satir {
        objectName: "menuAsliniIndir"
        text: KitapVekili.metinler.ASLINI_INDIR
        simge: "indir"
        gosterilir: !menu.yalnizBurada
        onTriggered: menu.asliIstendi(menu.kitap)
    }
    Satir {
        objectName: "menuKitabiSil"
        text: KitapVekili.metinler.SIL_BASLIK
        simge: "cop"
        renk: Tema.hata
        onTriggered: menu.silIstendi(menu.kitap)
    }

    component Satir: MenuItem {
        id: satir
        property string simge
        property color renk: Tema.murekkep
        property bool gosterilir: true

        visible: gosterilir
        enabled: gosterilir
        height: gosterilir ? implicitHeight : 0
        implicitHeight: 40
        padding: 0
        leftPadding: 12
        rightPadding: 12
        contentItem: Row {
            spacing: 12
            Simge {
                anchors.verticalCenter: parent.verticalCenter
                ad: satir.simge
                boyut: 17
                renk: satir.renk
            }
            Yazi {
                anchors.verticalCenter: parent.verticalCenter
                text: satir.text
                punto: 14
                color: satir.renk
            }
        }
        background: Rectangle {
            radius: Math.min(Tema.yaricap, 9)
            color: Tema.boya
            visible: satir.highlighted || satir.hovered
            antialiasing: true
        }
    }
}
