import QtQuick

// Kitap kapağı (tuvaldeki `kapak(i)`: background kapaklar[i % 7]; color kapakYazi; border kalin solid cizgi;
// border-radius yaricap; box-shadow golge). Gerçek kapak resmi varsa (K14) renkli blok yerine o gösterilir:
// image://kapak ile istenen boyutta, köşeleri dokuda yuvarlatılmış (maske katmanı yok), iş parçacığında yüklenir.
// Resim yüklenirken yuzey2 yer tutucu; okunamazsa renkli blok. Renkli blokta üstte başlık (baslikFont,
// satır 1.15), altta yazar (11 px); iç boşluk dikeyBosluk / yatayBosluk.
// Gölge 9 parçalı KutuGolgesi'dir (kapak başına MultiEffect yok).
Item {
    id: kapak

    property url kaynak
    property string baslik
    property string yazar
    property int sira: 0
    property real baslikPunto: 19
    property real yatayBosluk: 14
    property real dikeyBosluk: 14
    property real yaricap: Tema.yaricap
    property int yazarSatiri: 1   // dar kapakta (devam paneli, 120 px) yazar CSS'teki gibi alt satıra kayar
    property real yazarSagBosluk: 0   // sağ altta düğme duran kapakta (kart menüsü) yazarın ona bıraktığı yer
    property bool perde: false     // kitap açılamıyor: renk ya da resim koyulaşır, yazı perdenin üstünde okunur kalır
    readonly property bool resimli: kaynak.toString() !== "" && resim.status !== Image.Error
    readonly property alias resimDurumu: resim.status

    // Dokunun boyutu: yeniden boyutlandırmada her karede yeni resim istenmez; boyut 150 ms durunca istenir. Boyut
    // yüzünden yeniden yüklenirken eski doku tutulur (retainWhileLoading, Qt 6.8); kapak değişince (satır yeniden
    // kullanımı) tutulmaz, yoksa bir an başka kitabın kapağı görünürdü.
    property size istenen: Qt.size(0, 0)
    property bool boyutYenileniyor: false
    onKaynakChanged: boyutYenileniyor = false
    function istenenGuncelle() {
        if (width <= 0 || height <= 0)
            return
        if (istenen.width <= 0)
            istenen = Qt.size(Math.round(width), Math.round(height))
        else
            boyutSaati.restart()
    }
    onWidthChanged: istenenGuncelle()
    onHeightChanged: istenenGuncelle()
    Component.onCompleted: istenenGuncelle()
    Timer {
        id: boyutSaati
        interval: 150
        onTriggered: {
            const yeni = Qt.size(Math.round(kapak.width), Math.round(kapak.height))
            if (yeni.width === kapak.istenen.width && yeni.height === kapak.istenen.height)
                return
            kapak.boyutYenileniyor = true
            kapak.istenen = yeni
        }
    }

    Accessible.ignored: true

    KutuGolgesi {
        anchors.fill: parent
        yaricap: kapak.yaricap
    }

    Rectangle {
        anchors.fill: parent
        radius: kapak.yaricap
        antialiasing: true
        visible: resim.status !== Image.Ready
        color: kapak.resimli ? Tema.yuzey2 : Tema.kapaklar[kapak.sira % Tema.kapaklar.length]
    }

    Image {
        id: resim
        objectName: "kapakResmi"
        anchors.fill: parent
        source: kapak.kaynak.toString() !== "" && kapak.istenen.width > 0
                ? Goruntuler.kapakAdresi(kapak.kaynak, kapak.yaricap / kapak.istenen.width) : ""
        sourceSize: kapak.istenen
        asynchronous: true
        retainWhileLoading: kapak.boyutYenileniyor
        cache: true
        smooth: true
        // Boyut yüzünden yeniden yükleme bitti: sonraki kaynak değişimi (yeniden kullanım) eski dokuyu tutmasın.
        onStatusChanged: if (status === Image.Ready || status === Image.Error) kapak.boyutYenileniyor = false
    }

    Rectangle {
        objectName: "kapakPerdesi"
        anchors.fill: parent
        radius: kapak.yaricap
        visible: kapak.perde
        color: "#0B1020"
        opacity: 0.45
        antialiasing: true
    }

    // Başlık ve yazar yalnız renkli blokta kurulur (gerçek kapakta yazı ve FontMetrics'i yok).
    // İçerik kutusu: border-box'ta kenar (kalin) + iç boşluk.
    Loader {
        anchors.fill: parent
        active: !kapak.resimli
        sourceComponent: Item {
            Yazi {
                objectName: "kapakBasligi"
                x: Tema.kalin + kapak.yatayBosluk
                y: Tema.kalin + kapak.dikeyBosluk
                width: parent.width - 2 * x
                height: Math.max(0, yazarYazisi.y - y - 4)
                text: kapak.baslik
                baslik: true
                punto: kapak.baslikPunto
                satirAraligi: 1.15
                wrapMode: Text.Wrap
                elide: Text.ElideRight
                color: Tema.kapakYazi
            }
            Yazi {
                id: yazarYazisi
                objectName: "kapakYazari"
                x: Tema.kalin + kapak.yatayBosluk
                anchors.bottom: parent.bottom
                anchors.bottomMargin: Tema.kalin + kapak.dikeyBosluk
                width: parent.width - 2 * x - kapak.yazarSagBosluk
                text: kapak.yazar
                punto: 11
                wrapMode: kapak.yazarSatiri > 1 ? Text.Wrap : Text.NoWrap
                maximumLineCount: kapak.yazarSatiri
                elide: Text.ElideRight
                color: Tema.kapakYazi
            }
        }
    }

    Rectangle {
        anchors.fill: parent
        radius: kapak.yaricap
        color: "transparent"
        border.width: Tema.kalin
        border.color: Tema.cizgi
        antialiasing: true
    }
}
