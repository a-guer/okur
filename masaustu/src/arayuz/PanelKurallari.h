#pragma once

// Son düzenleme panelinin saf kuralları (MD9, tasarım eki §9; Android PanelKurallari.kt'nin eşi). QML tekili
// `PanelKurallari`, durumsuz: panel kararları burada verir, C++'ta sınanır (tst_panel_kurallari).

#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

namespace kelam {

class PanelKurallari : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    explicit PanelKurallari(QObject* ebeveyn = nullptr) : QObject(ebeveyn) {}

    // Panel kapatılmak istendi. neden: "esc" (Esc tuşu; Android'in geri tuşu), "vazgec" (Vazgeç/Kapat düğmesi),
    // "pencere" (uygulama penceresi kapanıyor) ya da "birakma" (panel açıkken yeni adres bırakıldı; "kapat" = eski iş
    // sorulmadan bırakılabilir). Dönen: "kapat" | "sorPanel" (değişiklikler atılsın mı) | "taslagiKapat" (açık taslak
    // kapanır, panel kalır) | "sorTaslak" (yazılmış taslak var: sor) | "yoksay" (ekleniyor; pencere kapanırken
    // sorulur). Esc önce açık taslakla ilgilenir; öbürleri açık taslağı (değişmemiş olsa da) değişiklik sayar (I2).
    Q_INVOKABLE static QString kapatmaKarari(const QString& neden, const QString& durum, bool degisti, bool taslakVar,
                                             bool taslakDegisti);
    // Açık taslaklardan biri ilk hâlinden farklı mı (taslaklar/ilkler: kimlik → md). İlk hâli bilinmeyen sayılmaz.
    Q_INVOKABLE static bool taslakDegisti(const QVariantMap& taslaklar, const QVariantMap& ilkler);
    // Ekle düğmesi: hazır, vekil eklenebilir diyor, açık taslak yok (Android'deki gibi; taslak önce Tamam'lanır).
    Q_INVOKABLE static bool ekleEtkin(const QString& durum, bool eklenebilir, bool taslakVar);
    // Düzenleyicide Tamam: "cikar" (boş bırakıldı) | "kapat" (değişmedi) | "uygula".
    Q_INVOKABLE static QString tamamKarari(const QString& taslak, const QString& md);
    // Kütüphaneye bırakılan düz metindeki tek web adresi (http/https; boşluk ve text/uri-list yorumları atılır).
    // Tek bir adres değilse boş.
    Q_INVOKABLE static QString birakilanAdres(const QString& metin);
    // Düzenleyicinin görünen etiketi ve ekran okuyucu adı: "Düzenle: <tür>" (Android'deki gibi).
    Q_INVOKABLE static QString duzenlemeEtiketi(const QVariantList& satirlar, const QString& tur);
};

} // namespace kelam
