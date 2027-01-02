#pragma once

// Okuma sütununun eni: kayıtlı genişlik (Ayarlar.metinGenisligi) + pencere + yazı boyu → metin ölçüsü (px). Durumsuz;
// QML'de tekil OkumaOlculeri. Kurallar: docs/superpowers/specs/2027-01-01-okuma-alani-design.md §2.
// Kayıtlı değer: 0 Otomatik, −1 Tam, 560..1600 kullanıcının seçtiği ölçü (Dar 560, Normal 660, Geniş 780).
// Tek sayfada kâğıt = ölçü + 168; çift sayfada kitap = 2 × (ölçü + 105) + 2.

#include <QObject>
#include <QtQml/qqmlregistration.h>

namespace kelam {

namespace okuma_olculeri {

inline constexpr int OTOMATIK = 0, TAM = -1, EN_AZ = 560, EN_COK = 1600;
inline constexpr int DAR = 560, NORMAL = 660, GENIS = 780;

bool gecerli(int g);                // OTOMATIK, TAM ya da EN_AZ..EN_COK
int basamak(int g);                 // eski anahtarın (gorunum/sayfaGenisligi) en yakın değeri: 0 Dar, 1 Normal, 2 Geniş
int basamakOlcusu(int basamak);     // 560 / 660 / 780
int yanPanel(qreal w);              // yan panelin eni (Okuma.qml lugatGenislik ile aynı)
int enCok(qreal w, bool cift);      // pencereye sığan en geniş ölçü; çift sayfada EN_AZ'dan küçük olabilir
int olcu(int g, qreal w, int punto, bool cift);      // dizginin istediği ölçü
int gorunen(int g, qreal w, int punto, bool cift);   // ekranda görünen ölçü (yan panel kapalıyken)
int satirHarfi(int olcu, int punto, int yazi);       // satırdaki yaklaşık harf (boşluk dahil); yazi = Ayarlar.kitapYazisi
int yakala(int px, qreal w, int punto, bool cift);   // sürüklenen ölçü → kaydedilecek değer (basamaklara oturur)
int adim(int g, int yon, qreal w, int punto, bool cift);   // klavye: 40 px geniş (yon > 0) / dar; yer yoksa g'nin kendisi

} // namespace okuma_olculeri

class OkumaOlculeri : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    explicit OkumaOlculeri(QObject* ebeveyn = nullptr) : QObject(ebeveyn) {}

    Q_INVOKABLE static int enCok(qreal w, bool cift) { return okuma_olculeri::enCok(w, cift); }
    Q_INVOKABLE static int olcu(int g, qreal w, int punto, bool cift) { return okuma_olculeri::olcu(g, w, punto, cift); }
    Q_INVOKABLE static int gorunen(int g, qreal w, int punto, bool cift) { return okuma_olculeri::gorunen(g, w, punto, cift); }
    Q_INVOKABLE static int satirHarfi(int olcu, int punto, int yazi) { return okuma_olculeri::satirHarfi(olcu, punto, yazi); }
    Q_INVOKABLE static int yakala(int px, qreal w, int punto, bool cift) { return okuma_olculeri::yakala(px, w, punto, cift); }
    Q_INVOKABLE static int adim(int g, int yon, qreal w, int punto, bool cift) { return okuma_olculeri::adim(g, yon, w, punto, cift); }
};

} // namespace kelam
