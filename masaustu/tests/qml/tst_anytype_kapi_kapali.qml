import QtQuick
import QtTest
import KelamOkur
import KelamSinama

// KELAM_ANYTYPE_KAPI=0: kurulum kapısı kapalı; kurulmamış Anytype bile doğrudan kütüphaneye götürür.
TestCase {
    name: "AnytypeKapiKapali"
    width: 1440
    height: 900
    visible: true
    when: windowShown

    function test_kapi_kapaliyken_dogrudan_kutuphane() {
        failOnWarning(/.*/)
        AnytypeSinama.sifirla()
        AnytypeSinama.durumAyarla(0, false, true)
        verify(!AnytypeVekili.kapiAcik)
        const bilesen = Qt.createComponent("qrc:/qt/qml/KelamOkur/Main.qml")
        compare(bilesen.status, Component.Ready, bilesen.errorString())
        const pencere = bilesen.createObject(null)
        verify(pencere)
        try {
            tryVerify(() => findChild(pencere.contentItem, "kutuphaneEkrani") !== null, 5000)
            verify(findChild(pencere.contentItem, "anytypeKurulum") === null)
        } finally { pencere.destroy() }
    }
}
