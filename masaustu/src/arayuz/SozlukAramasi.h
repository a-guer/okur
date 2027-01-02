#pragma once

// Sözlükte elle arama (QML SozlukAramasi; tasarım 2027-01-01 §2): yazılan harflerle başlayan maddeler, GET /v1/oneri. Okuma ekranının
// kutusu (SozlukAramaKutusu) ve Kelimeler ekranının "Sözlükte" bölümü aynı nesneyi kullanır.
//
// Son harften BEKLEME_MS sonra, en az EN_AZ harfte sorulur; her soru yeni istek kimliği alır, eski aramanın geç cevabı atılır. Yeni
// harfler yazılırken önceki sonuçlar durur ("araniyor"); bulunmayınca, hatada ve kutu boşalınca silinir. Yazılan harfler hiçbir
// yerde saklanmaz. Ağ izni yokken (bildirim yanıtlanmadı ya da sözlük kapalı) istek gitmez; izin gelince kendiliğinden sorulur.

#include "cekirdek/sozluk/SozlukModelleri.h"

#include <QObject>
#include <QPointer>
#include <QString>
#include <QTimer>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

namespace kelam {

class SozlukVekili;

class SozlukAramasi : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString metin READ metin WRITE setMetin NOTIFY metinDegisti)
    Q_PROPERTY(QString durum READ durum NOTIFY degisti)            // "bos" | "araniyor" | "hazir" | "yok" | "hata"
    Q_PROPERTY(QVariantList sonuclar READ sonuclar NOTIFY degisti)   // [{site: "tdv"|"kubbealti", id, baslik}]
    Q_PROPERTY(QString ileti READ ileti NOTIFY degisti)            // durumun ekrandaki sözü ("bos" ve "hazir"da boş)
    Q_PROPERTY(bool kapali READ kapali NOTIFY degisti)             // "hata", çünkü sözlük kapalı tutuluyor ("Sözlüğü aç")

public:
    static constexpr int BEKLEME_MS = 250;
    static constexpr int EN_AZ = 2;
    static constexpr int EN_UZUN = 64;   // sunucunun sınırı; uzun yazının bu kadarı sorulur, sonucu en çok "yok"tur

    explicit SozlukAramasi(QObject* ebeveyn = nullptr);   // SozlukVekili::ornek()
    explicit SozlukAramasi(SozlukVekili* vekil, QObject* ebeveyn = nullptr);

    QString metin() const { return metin_; }
    void setMetin(const QString& metin);
    QString durum() const { return durum_; }
    QVariantList sonuclar() const { return sonuclar_; }
    QString ileti() const;
    bool kapali() const;
    Q_INVOKABLE void yenidenDene();

signals:
    void metinDegisti();
    void degisti();

private:
    void sor();
    void geldi(quint64 istek, CevapTuru tur, const QList<Oneri>& oneriler);
    void durumYap(const QString& durum, const QVariantList& sonuclar);

    QPointer<SozlukVekili> vekil_;
    QTimer bekle_;
    QString metin_, durum_ = QStringLiteral("bos");
    QVariantList sonuclar_;
    quint64 istek_ = 0;
};

} // namespace kelam
