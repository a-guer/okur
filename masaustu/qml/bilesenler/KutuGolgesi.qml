import QtQuick

// CSS `box-shadow: 0 golgeY golgeBulanik golgeRenk` — önceden üretilmiş 9 parçalı görüntüyle (BorderImage,
// image://golge). Bütün örnekler aynı dokuyu paylaşır; kare başına etki/ara katman yok: ızgara gibi çok örnekli
// yerlerde (kapaklar) MultiEffect'li Golge yerine bu kullanılır. Gölge CSS'teki gibi yalnız kutunun dışındadır.
// Hedef kutu en az ~(2 × (yarıçap + 2.5σ)) ≈ 116 px olmalı (daha küçükse köşeler sıkışır); düğme gibi küçük
// kutularda Golge kullanılır.
Item {
    id: golge
    property real yaricap: Tema.yaricap
    readonly property var olcu: Goruntuler.golgeOlcusu(yaricap, Tema.golgeBulanik, Tema.golgeY)

    BorderImage {
        objectName: "kutuGolgesi"
        x: -golge.olcu.pay
        y: -golge.olcu.pay
        width: golge.width + 2 * golge.olcu.pay
        height: golge.height + 2 * golge.olcu.pay
        source: Goruntuler.golgeAdresi(golge.yaricap, Tema.golgeBulanik, Tema.golgeY, Tema.golgeRenk)
        border.left: golge.olcu.pay + golge.olcu.sol
        border.right: golge.olcu.pay + golge.olcu.sag
        border.top: golge.olcu.pay + golge.olcu.ust
        border.bottom: golge.olcu.pay + golge.olcu.alt
        asynchronous: true
        cache: true
        smooth: true
    }
}
