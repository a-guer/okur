#pragma once

// Defter'deki kitap metninin (BolumHtml → TextEdit) rich text'in çizemediği süsleri: dipnot hapının yuvarlak zemini ve
// anlamı olan kelimenin altındaki kesik çizgi. Ölçüler SayfaOgesi'ndekiler. TextEdit'in altına, onunla aynı yere konur;
// yerler belgenin kendi düzeninden alınır, yazı yeniden dizilince tazelenir.

#include <QColor>
#include <QLineF>
#include <QList>
#include <QPointer>
#include <QQuickItem>
#include <QQuickTextDocument>
#include <QRectF>
#include <QtQml/qqmlregistration.h>

namespace kelam {

class MetinSusleri : public QQuickItem {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QQuickTextDocument* belge READ belge WRITE belgeAyarla NOTIFY belgeDegisti)
    Q_PROPERTY(QColor hapRengi MEMBER hapRengi_ NOTIFY renkDegisti)
    Q_PROPERTY(QColor cizgiRengi MEMBER cizgiRengi_ NOTIFY renkDegisti)

public:
    explicit MetinSusleri(QQuickItem* ebeveyn = nullptr);

    QQuickTextDocument* belge() const { return belge_; }
    void belgeAyarla(QQuickTextDocument* b);

    // Belgede `konum`dan önceki boşluk olmayan karakter sayısı (BolumHtml::metinYeri'nin `harf`i).
    Q_INVOKABLE int harfSayisi(int konum) const;
    // `konum`daki `adres` bağlantısının ilk harfi: tıklama harfin sağ yarısına denk gelirse imleç yeri kelimenin dışına düşebilir.
    Q_INVOKABLE int baglantiHarfi(int konum, const QString& adres) const;
    // `konum`daki `adres` bağlantısının bu öğedeki kutusu (kelime satır sonunda bölünmüşse o satırdaki parçası); yoksa boş.
    Q_INVOKABLE QRectF baglantiKutusu(int konum, const QString& adres) const;
    // Çizilen kutular (sınamalar).
    Q_INVOKABLE int hapSayisi() const { return int(haplar_.size()); }
    Q_INVOKABLE int cizgiSayisi() const { return int(cizgiler_.size()); }

signals:
    void belgeDegisti();
    void renkDegisti();

protected:
    void updatePolish() override;
    QSGNode* updatePaintNode(QSGNode* eski, UpdatePaintNodeData*) override;

private:
    void tazele();

    QPointer<QQuickTextDocument> belge_;
    QList<QMetaObject::Connection> baglar_;
    QColor hapRengi_, cizgiRengi_;
    QList<QRectF> haplar_;
    QList<QLineF> cizgiler_;
};

} // namespace kelam
