#pragma once

// Son düzenleme panelinin parça listesi (MD9, tasarım eki §9; BaglantiVekili::parcalar). Yalnız GUI iş parçacığında.
//
// Ruling B6: hiçbir satır işaretleme taşımaz. `satirlar` rolü bloklardan düz metin ve biçim aralıkları kurar; metin
// öğelerin `text` alanlarının aynısıdır (HTML, Markdown, varlık başvurusu çözülmez, kaçırılmaz). QML bunu düz metin
// olarak çizer (StyledText yok). Resim yalnız resim bloğunun `asset`'inden çıkar; `resimAdresi` yalnız akışın
// indirdiği `<kök>/<iş>/r<n>` dosyasının `file:` adresi, başka her durumda boştur (dış resim yüklenmez).
//
// Roller: kimlik, tur, md, durum ("normal" | "cikarildi" | "guncelleniyor" | "guncellenemedi"), erisilebilirAd
// (§9.3), satirlar: her blok için {tur, metin, araliklar: [{bas, son, kalin, egik, baglanti, arapca}], duzey, girinti,
// hiza, isaret, alinti, resimAdresi, resimDurumu ("bekliyor" | "hazir" | "alinamadi"; resim değilse boş), alt,
// sutunlar, tablo: [[{sutun, kapsam, baslik, metin, araliklar, hiza}]]}. Aralıklar UTF-16 konumudur (QML dizgesi
// gibi). tur: baslik | paragraf | liste | alinti | altyazi | resim | tablo. Liste maddesinde girinti okuyucudaki gibi
// 1–4, isaret okuyucunun kuralı (cizim::listeIsareti; devam paragrafında boş); alinti blok alıntıdır (liste maddesi
// ya da altyazı da olabilir); altyazı liste girintisi ve işareti almaz (Ruling B27, Android OnizlemeMetni ile aynı).
// guncellendi: Ekle'nin başarılı yeniden çizimi parçayı değiştirdi; panel vurgular (Ruling B33).

#include "cekirdek/baglanti/Onizleme.h"

#include <QAbstractListModel>
#include <QHash>
#include <QList>
#include <QSet>
#include <QString>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

namespace kelam {

class OnizlemeModeli : public QAbstractListModel {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("BaglantiVekili.parcalar")

public:
    enum Rol {
        KimlikRolu = Qt::UserRole + 1,
        TurRolu,
        MdRolu,
        DurumRolu,
        ErisilebilirAdRolu,
        SatirlarRolu,
        GuncellendiRolu,
    };

    // Resmin paneldeki hâli: durum "bekliyor" | "hazir" | "alinamadi"; yol yalnız "hazir"da, <kök>/<iş>/r<n>.
    struct Resim {
        QString durum;
        QString yol;
        bool operator==(const Resim&) const = default;
    };

    explicit OnizlemeModeli(QObject* ebeveyn = nullptr);

    // Resim dosyalarının bulunabileceği kök (<önbellek>/baglanti): dışındaki yol resimAdresi olmaz.
    void kokAyarla(const QString& kok) { kok_ = kok; }
    // Parçalar aynı kimliklerle (aynı sırada) gelirse yalnız değişen satırlar dataChanged; değilse model sıfırlanır.
    // `guncellenenler`: Ekle'nin başarılı yeniden çiziminin değiştirdiği parçalar (Ruling B33; "guncellendi" rolü).
    void ayarla(const QList<baglanti::Parca>& parcalar, const QHash<QString, Resim>& resimler,
                const QSet<QString>& guncellenenler = {});
    void temizle() { ayarla({}, {}); }

    int rowCount(const QModelIndex& ust = {}) const override;
    // "guncellendi" olan ilk satır (B33: panel görünüme getirir); yoksa -1.
    Q_INVOKABLE int ilkGuncellenen() const;
    QVariant data(const QModelIndex& indeks, int rol) const override;
    QHash<int, QByteArray> roleNames() const override;

    // Saf yardımcılar (sınamalar ve vekil).
    static QVariantList satirlar(const QJsonArray& bloklar, const QHash<QString, Resim>& resimler, const QString& kok);
    static QString erisilebilirAd(const baglanti::Parca& parca, bool resimAlinamadi);
    // Parçanın tür adı ("Başlık, düzey 2", "Liste, 3 madde"…; satırlar boşsa yedek türden). Panelin "Düzenle: <tür>"
    // etiketi de bunu kullanır.
    static QString turAdi(const QVariantList& satirlar, const QString& yedekTur);
    // Bilgi satırı: alan adı · "~N dk okuma" (200 kelime/dk) · "M resim" (kalan parçalar; boş olan yazılmaz).
    static QString bilgiSatiri(const QString& alanAdi, const QList<baglanti::Parca>& parcalar);
    static QString durumAdi(baglanti::Parca::Durum durum);

private:
    struct Satir {
        baglanti::Parca parca;
        QVariantList satirlar;
        QString ad;
        bool guncellendi = false;
    };
    Satir satirKur(const baglanti::Parca& p, const QHash<QString, Resim>& resimler) const;

    QList<Satir> satirlar_;
    QString kok_;
};

} // namespace kelam
