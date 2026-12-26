import QtQuick
import QtQuick.Controls.Basic

// Kipsiz (modal olmayan) Popup'ta klavye odağını panelde tutar: Sekme uçta öbür uca döner. Yeni Qt bunu kendisi yapar, Qt 6.8
// odağı arkadaki ekrana bırakır. Popup'ın contentItem'ının içine konur. Kısayoldur: odaktaki öğe Sekme'yi Keys'e bırakmaz.
Item {
    id: cit
    required property Popup pencere

    // Odaktakinin panel içindeki komşusu; yoksa null.
    function komsu(ileri) {
        const kap = pencere.contentItem
        const icinde = (oge) => {
            let ust = oge ? oge.parent : null
            while (ust && ust !== kap)
                ust = ust.parent
            return ust !== null
        }
        const o = kap.Window.activeFocusItem.nextItemInFocusChain(ileri)
        if (icinde(o))
            return o
        const ilk = kap.nextItemInFocusChain(true)
        if (!icinde(ilk))
            return null
        let son = ilk
        for (let s = ilk.nextItemInFocusChain(true); !ileri && s !== ilk && icinde(s); s = s.nextItemInFocusChain(true))
            son = s
        return son
    }
    function gec(ileri) {
        const o = komsu(ileri)
        if (o)
            o.forceActiveFocus(ileri ? Qt.TabFocusReason : Qt.BacktabFocusReason)
    }

    Shortcut {
        sequence: "Tab"
        enabled: cit.pencere.activeFocus
        onActivated: cit.gec(true)
    }
    Shortcut {
        sequence: "Shift+Tab"
        enabled: cit.pencere.activeFocus
        onActivated: cit.gec(false)
    }
}
