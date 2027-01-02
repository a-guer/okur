#pragma once

// Not alanının (NotAlani.qml) görünüşü: düzenleme metni (NotBloklari.h) düz metin kalır, yalnız boyanır. İşaretler ("# ",
// "- ", "**"…) soluk; başlık kalın, `**kalın**` kalın, `*eğik*` eğik, alıntı soluk, işaretli onay kutusunun satırı soluk ve
// üstü çizili. Kaçışın ters bölüsü ("\- süt", "2\*3") saydam ve neredeyse sıfır genişliktedir: yazı kaçışlı kalır, görünmez
// (NotAlani.qml oklar ve geri silmede onu ardındaki işaretle bir tutar). Öbür yazının boyu değişmez: satırlar yazarken
// oynamaz. Satır aralığı yazınınkinin SATIR_YUZDESI'dir.

#include <QColor>
#include <QObject>
#include <QPointer>
#include <QQuickTextDocument>
#include <QtQml/qqmlregistration.h>

class QSyntaxHighlighter;

namespace kelam {

class NotBicimleyici : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QQuickTextDocument* belge READ belge WRITE belgeAyarla NOTIFY belgeDegisti)
    Q_PROPERTY(QColor isaretRengi READ isaretRengi WRITE isaretRengiAyarla NOTIFY renkDegisti)
    Q_PROPERTY(QColor solukRenk READ solukRenk WRITE solukRenkAyarla NOTIFY renkDegisti)

public:
    static constexpr int SATIR_YUZDESI = 122;
    using QObject::QObject;

    QQuickTextDocument* belge() const { return belge_; }
    void belgeAyarla(QQuickTextDocument* b);
    QColor isaretRengi() const { return isaretRengi_; }
    void isaretRengiAyarla(const QColor& r);
    QColor solukRenk() const { return solukRenk_; }
    void solukRenkAyarla(const QColor& r);

signals:
    void belgeDegisti();
    void renkDegisti();

private:
    void yenile();
    void satirAraligiVer();

    QPointer<QQuickTextDocument> belge_;
    QPointer<QSyntaxHighlighter> boyaci_;   // belgenin çocuğu
    QColor isaretRengi_, solukRenk_;
};

} // namespace kelam
