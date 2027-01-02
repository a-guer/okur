#pragma once

// Kişinin sayfasındaki liste (QML KisiListeModeli): seçili kitaptaki (kitap boşsa bütün kitaplardaki) notları ya da
// kelimeleri, yeniden eskiye. İzlerin yeri arka planda aranır; bulunamayan alıntısıyla durur ve yerMetni bunu söyler.
// Kişi görünmez olunca liste aynı anda boşalır. Yenilenince yalnız değişen satırlar değişir (kaydırma yerinde kalır).

#include "sunum/KisiIstatistigi.h"
#include "sunum/KitapTarayici.h"

#include <QAbstractListModel>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

namespace kelam {

class KisiListeModeli : public QAbstractListModel {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString kimlik READ kimlik WRITE kimlikAyarla NOTIFY kapsamDegisti)
    Q_PROPERTY(QString kitap READ kitap WRITE kitapAyarla NOTIFY kapsamDegisti)
    Q_PROPERTY(bool kelimeler READ kelimeler WRITE kelimelerAyarla NOTIFY kapsamDegisti)   // false: notlar
    Q_PROPERTY(bool hazir READ hazir NOTIFY hazirDegisti)   // liste kuruldu (yerler sonra gelebilir)
    Q_PROPERTY(int sayi READ sayi NOTIFY hazirDegisti)

public:
    enum class YerDurumu { Araniyor, Bulundu, Bulunamadi, KitapYok };
    Q_ENUM(YerDurumu)
    enum Rol {
        AnahtarRol = Qt::UserRole + 1,   // izin anahtarı; kelimede sözcüğün
        TurRol,                          // IzHaritasi.h
        AlintiRol,
        MetinRol,        // notun tamamı; kelimede kısa tanımı
        GorunenRol,      // kelime
        NotlarRol,       // kelimeye yazdığı notlar
        GunRol,
        YerRol,          // basınca gidilecek yer: {anahtar, kitap, durum, bolum, bas, son, metin}; kelimede bulunan en yenisi
        YerlerRol,       // kelimenin bütün yerleri
    };

    explicit KisiListeModeli(QObject* ebeveyn = nullptr);

    int rowCount(const QModelIndex& ust = {}) const override { return ust.isValid() ? 0 : int(satirlar_.size()); }
    QVariant data(const QModelIndex& indis, int rol) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString kimlik() const { return kimlik_; }
    void kimlikAyarla(const QString& kimlik);
    QString kitap() const { return kitap_; }
    void kitapAyarla(const QString& kitap);
    bool kelimeler() const { return kelimeler_; }
    void kelimelerAyarla(bool kelimeler);
    bool hazir() const { return hazir_; }
    int sayi() const { return int(satirlar_.size()); }

    Q_INVOKABLE QVariantMap yer(int satir) const;   // YerRol; satır yoksa boş

signals:
    void kapsamDegisti();
    void hazirDegisti();

private:
    struct Satir {
        QString anahtar, tur, alinti, metin, gorunen, gun;
        QStringList notlar;
        QVariantMap yer;
        QVariantList yerler;
        bool operator==(const Satir&) const = default;
    };
    void yenile();
    QList<Satir> satirlar() const;
    void uygula(const QList<Satir>& yeni);

    QString kimlik_, kitap_;
    bool kelimeler_ = false, hazir_ = false;
    QList<Satir> satirlar_;
};

} // namespace kelam
