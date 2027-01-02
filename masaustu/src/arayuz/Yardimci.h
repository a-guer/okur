#pragma once

// QML'in kendisi yapamadığı küçük denetimler (QML tekili `Yardimci`, durumsuz).

#include <QColor>
#include <QFont>
#include <QObject>
#include <QQuickTextDocument>
#include <QUrl>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

namespace kelam {

class Yardimci : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    // Sistemde hareket azaltma açık mı (dönen simgeler durur; tasarım §7.11). KELAM_HAREKET_AZALT=1/0 ayarı ezer. macOS:
    // Erişilebilirlik › Ekran › Hareketi azalt (NSWorkspace, HareketAzaltMac.mm); Windows: istemci alanı animasyonları kapalı; Linux: GNOME enable-animations
    // false ya da KDE AnimationDurationFactor 0. Açılışta bir kez okunur.
    Q_PROPERTY(bool hareketAzalt READ hareketAzalt CONSTANT)

public:
    bool hareketAzalt() const;

    explicit Yardimci(QObject* ebeveyn = nullptr) : QObject(ebeveyn) {}

    // Yerel dosya ya da qrc adresi bir dosyayı gösteriyor mu (Gezgin: henüz yazılmamış ekran). Uzak adres → false.
    Q_INVOKABLE bool dosyaVar(const QUrl& adres) const;
    // Yerel dosya adresinin (file:) yolu; başka adres → boş (KitapResmi yol ister: "Aslını göster" görüntüsü).
    Q_INVOKABLE QString yerelYol(const QUrl& adres) const;
    // Türkçe büyük harf (CSS text-transform: uppercase, lang="tr"): i → İ, ı → I.
    Q_INVOKABLE QString buyukHarf(const QString& metin) const;
    // Düz metnin zengin metni: Arapça koşular Herkul Mushaf, 1.3 × punto (kelam::mushafliHtml).
    Q_INVOKABLE QString mushafliHtml(const QString& metin, qreal punto) const;
    // Dipnot penceresinin stil sayfası (kelam::notStili); govdeAilesi: Tema.govdeAilesi.
    Q_INVOKABLE QString notStili(const QString& govdeAilesi, int punto, const QColor& kirmizi) const;
    // Defter notunun okunur hâli (düzenleme metninden, NotBloklari): `**` gibi işaretler biçim olur. notMetni düz yazısı
    // (ekran okuyucu); notuKopyala panoya düz metin ve HTML koyar.
    Q_INVOKABLE QString notHtml(const QString& duzenlemeMetni, const QColor& soluk) const;
    Q_INVOKABLE QString notMetni(const QString& duzenlemeMetni) const;
    Q_INVOKABLE void notuKopyala(const QString& duzenlemeMetni) const;
    // X11 birincil seçimi (desteklenmiyorsa bir şey yapmaz): düz metin.
    Q_INVOKABLE void birincilSecimeKoy(const QString& metin) const;
    // Düz paragrafta [bas, bas + uzunluk) aralığının satır başına parçaları: [{satir, x, genislik, taban}] (taban:
    // satırın taban çizgisi, belgenin üstünden). Text'in zengin metin yolu gibi QTextDocument'le dizilir (kenar 0,
    // sözcük kaydırma, iki yana, satirYuksekligi > 0 ise QTextBlockFormat::FixedHeight): kırılım, x ve taban
    // çizgisi Text'in çizdiğiyle aynı. Ayarlar önizlemesi bakılan kelimenin kesik alt çizgisini
    // bunlarla çizer. Geçersiz aralık/genişlik → boş.
    Q_INVOKABLE QVariantList metinAraliklari(const QString& metin, const QFont& yazi, qreal genislik, bool ikiYana,
                                             qreal satirYuksekligi, int bas, int uzunluk) const;
    // TextEdit'in satır aralığı (TextEdit'te lineHeight yok): belgenin bütün bloklarına sabit satır yüksekliği (px;
    // QTextBlockFormat::FixedHeight). Yazi'nın satirAraligi'yle aynı ölçü için punto × satirAraligi verilir (14 × 1,5
    // = 21): orantılı yükseklik yazı tipinin doğal satırına (Plus Jakarta 14 px'te ~18) uygulanır, daha seyrek çıkar.
    // Düz metin yeniden verilince biçim gider; çağrı TextEdit'in textChanged'ine bağlanmamalı (biçim değişikliği de
    // textChanged yayar). Belge yoksa ya da yükseklik ≤ 0 ise hiçbir şey yapmaz.
    Q_INVOKABLE void satirYuksekligiVer(QQuickTextDocument* belge, qreal satirYuksekligi) const;
};

} // namespace kelam
