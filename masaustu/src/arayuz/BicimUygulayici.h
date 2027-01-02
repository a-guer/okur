#pragma once

// Önizleme parçasının satır içi biçimi (MD9, Ruling B6): TextEdit düz metin gösterir (textFormat PlainText, HTML
// yorumlanmaz); kalın/eğik/bağlantı/Arapça aralıkları belgeye QTextCursor::mergeCharFormat ile verilir. Metin hiç
// değişmez, işaretleme yoktur: sayfanın yazısındaki "<img …>" düz yazıdır, hiçbir şey indirilmez.
// QML tekili `BicimUygulayici`, durumsuz.

#include <QObject>
#include <QQuickTextDocument>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

class QTextDocument;

namespace kelam {

class BicimUygulayici : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    explicit BicimUygulayici(QObject* ebeveyn = nullptr) : QObject(ebeveyn) {}

    // araliklar: [{bas, son (UTF-16, son hariç), kalin, egik, baglanti, arapca}] (OnizlemeModeli satırı). Önceki
    // biçim önce silinir. renkler (hepsi isteğe bağlı): egik, baglanti, arapca (QColor; okuyucudaki gibi eğik ve
    // Arapça vurgulu, bağlantı vurgu + alt çizgi), arapcaAilesi, arapcaPunto (px), satirYuksekligi (px; bloklara sabit
    // satır, Arapça varsa en az 1.8 × arapcaPunto). Arapça bütün metni kaplıyorsa satır sağdan sola.
    Q_INVOKABLE void uygula(QQuickTextDocument* belge, const QVariantList& araliklar, const QVariantMap& renkler) const;
    // Konumdaki karakterin biçimi: {kalin, egik, altiCizili, arapca, sagdanSola, renk (verilmemişse geçersiz)}.
    // Konum metnin dışındaysa boş (sınama ve denetim için).
    Q_INVOKABLE QVariantMap bicimAt(QQuickTextDocument* belge, int konum) const;

    static void belgeyeUygula(QTextDocument* belge, const QVariantList& araliklar, const QVariantMap& renkler);
    static QVariantMap belgedeBicim(QTextDocument* belge, int konum);
};

} // namespace kelam
