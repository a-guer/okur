pragma Singleton
import QtQuick
import KelamOkur

// Kişinin renginin menü, liste ve panellerdeki tonu. Okuma ekranında (ve oradan açılan kişi sayfasında) kâğıttakinin
// aynısıdır: kişiyi izine bağlayan renktir. Öbür ekranlarda uygulamanın açık ya da koyu tonu.
QtObject {
    readonly property int ton: Tema.okumaCercevesi ? Tema.okumaTemasi : Tema.koyu ? 2 : 0
    function al(yuva) { return SunumVerisi.cizgiRengi(yuva || 0, ton) }
}
