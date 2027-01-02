#pragma once

// Sunumda görünmeye izin vermiş kişiler (sunucunun sırasıyla: izni önce veren önce), hangisinin seçili olduğu, rengi ve
// kâğıttaki adı. Başta kimse seçili değildir; seçim diske yazılmaz.
//
// Bağlantı sürdükçe sabit kalanlar (kişi listeden düşüp dönse de): renk yuvası ve aynı adlıları ayıran ek ("@Ali",
// "@Ali (2)"). Listeden düşenin seçimi kalkar, adı satırıyla birlikte gider: saklanan yalnız kimliği (sunucunun tuzlu özeti),
// yuvası ve ek numarasıdır.

#include "sunum/SunumIstemcisi.h"

#include <QAbstractListModel>
#include <QHash>
#include <QSet>
#include <QStringList>
#include <QtQml/qqmlregistration.h>

namespace kelam {

class KisilerModeli : public QAbstractListModel {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("SunumVerisi.kisiler")
    Q_PROPERTY(int sayi READ sayi NOTIFY sayiDegisti)
    Q_PROPERTY(int seciliSayisi READ seciliSayisi NOTIFY secimDegisti)

public:
    enum Rol { KimlikRol = Qt::UserRole + 1, AdRol, EtiketRol, YuvaRol, SeciliRol, HazirRol };

    using QAbstractListModel::QAbstractListModel;

    int rowCount(const QModelIndex& ust = {}) const override { return ust.isValid() ? 0 : int(satirlar_.size()); }
    QVariant data(const QModelIndex& indis, int rol) const override;
    QHash<int, QByteArray> roleNames() const override;

    int sayi() const { return int(satirlar_.size()); }
    int seciliSayisi() const { return int(secili_.size()); }

    void ayarla(const QList<sunum::Okur>& okurlar);
    void bosalt();                                    // renkler ve ekler dahil
    bool sec(const QString& id, bool secili);         // listede yoksa ya da zaten öyleyse false
    void hazirAyarla(const QString& id, bool hazir);  // verisi geldi mi

    const QList<sunum::Okur>& okurlar() const { return satirlar_; }
    std::optional<sunum::Okur> okur(const QString& id) const;
    bool seciliMi(const QString& id) const { return secili_.contains(id); }
    QStringList secililer() const;   // liste sırasıyla
    QString etiket(const QString& id) const;
    int yuva(const QString& id) const { return yuvalar_.value(id, 0); }

signals:
    void sayiDegisti();
    void secimDegisti();

private:
    qsizetype yer(const QString& id) const;
    void yuvaVer(const QString& id);
    void ekleriVer(const QList<sunum::Okur>& okurlar);

    QList<sunum::Okur> satirlar_;
    QSet<QString> secili_, hazir_;
    QHash<QString, int> yuvalar_, ekler_;   // kimlik → renk yuvası, ek numarası (1: eksiz)
};

} // namespace kelam
