import QtQuick
import QtQuick.Controls.Basic
import KelamOkur

// Çift sayfa alt satırındaki `Sayfa` kaydırıcısı (görünüm KaydiriciTemeli'nde). Sürüklerken yalnız `secili`
// değişir; bırakınca (ya da klavyeyle) `secildi`.
KaydiriciTemeli {
    id: kaydirici

    property bool basili: true
    property int deger: 1
    readonly property int secili: Math.round(value)
    signal secildi(int deger)

    stepSize: 1
    snapMode: Slider.SnapAlways
    live: true
    value: deger
    Accessible.name: basili ? "Sayfa" : "Bölüm"

    // Bağlama: sürükleme bitince değer denetleyiciden yeniden bağlanır.
    Binding on value { value: kaydirici.deger; when: !kaydirici.pressed; restoreMode: Binding.RestoreNone }
    onPressedChanged: if (!pressed && secili !== deger) secildi(secili)
    onMoved: if (!pressed && secili !== deger) secildi(secili)
}
