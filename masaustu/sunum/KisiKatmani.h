#pragma once

// Kâğıttaki kişi izleri (QML KisiKatmani): SayfaOgesi'nin altına, onunla aynı kutuya konur; dolgu, alt çizgi ve imleçleri
// çizer, yazı üstte okunur kalır. Satır etiketlerini ("@Ali +2") kendisi çizmez, `etiketler` ile verir: ekran onları metnin
// dışındaki kenar boşluğuna koyar. Dizgi hiç değişmez.
//
// Gösterilen sayfanın bölümünü ve komşularını SunumVerisi'nden ister. Kişi düşünce izleri aynı anda silinir; yeni gelen
// kişinin izleri yumuşakça belirir.

#include "arayuz/OkuyucuDenetleyici.h"
#include "sunum/SayfaIzleri.h"

#include <QPointer>
#include <QQuickItem>
#include <QSet>
#include <QStringList>
#include <QVariantAnimation>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

namespace kelam {

class KisiKatmani : public QQuickItem {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(kelam::OkuyucuDenetleyici* denetleyici READ denetleyici WRITE denetleyiciAyarla NOTIFY denetleyiciDegisti)
    Q_PROPERTY(int sira READ sira WRITE siraAyarla NOTIFY siraDegisti)
    // Yukarıdan aşağı: {ust, alt (satırın kutusu), kimlik, etiket, yuva, digerleri (öbür kişi sayısı), notlu, izler}.
    // izler: IzHaritasi.h'nin alanları (metin yok) + bolum, bas, son, kutu (izin sayfadaki kutusu).
    Q_PROPERTY(QVariantList etiketler READ etiketler NOTIFY etiketlerDegisti)
    // Öne çıkan izler (paneli açık olan ya da üstüne gelinen etiketinkiler): "kimlik/anahtar".
    Q_PROPERTY(QStringList odak READ odak WRITE odakAyarla NOTIFY odakDegisti)

public:
    explicit KisiKatmani(QQuickItem* ebeveyn = nullptr);

    OkuyucuDenetleyici* denetleyici() const { return denetleyici_; }
    void denetleyiciAyarla(OkuyucuDenetleyici* d);
    int sira() const { return sira_; }
    void siraAyarla(int sira);
    QVariantList etiketler() const { return etiketler_; }
    QStringList odak() const { return odak_; }
    void odakAyarla(const QStringList& odak);

    // Noktanın altındaki izler (yazının ya da çizginin üstü), dar olan önce.
    Q_INVOKABLE QVariantList izlerAt(QPointF nokta) const;
    // Bölüm aralığına değen izler (basılan kelimeninkiler).
    Q_INVOKABLE QVariantList aralikIzleri(int bas, int son) const;
    // Sayfadaki iz; sayfada değilse boş.
    Q_INVOKABLE QVariantMap iz(const QString& kimlik, const QString& anahtar) const;

    const sunum::SayfaIzleri& izler() const { return izler_; }

signals:
    void denetleyiciDegisti();
    void siraDegisti();
    void etiketlerDegisti();
    void odakDegisti();

protected:
    QSGNode* updatePaintNode(QSGNode* eski, UpdatePaintNodeData*) override;
    void geometryChange(const QRectF& yeni, const QRectF& eski) override;

private:
    void yenile();
    QVariantMap harita(const sunum::SayfaIzi& i) const;
    bool odakta(const sunum::SayfaIzi& i) const;

    QPointer<OkuyucuDenetleyici> denetleyici_;
    int sira_ = 0;
    OkunanBolumP bolum_;   // çizilen sayfanın dizgisi
    int alt_ = -1;
    sunum::SayfaIzleri izler_;
    QList<sunum::KisiYerleri> kisiler_;   // izler_'in çıktığı
    QVariantList etiketler_;
    QStringList odak_;
    QSet<QString> belirenler_;
    QVariantAnimation belirme_;
    bool kirli_ = true;
};

} // namespace kelam
