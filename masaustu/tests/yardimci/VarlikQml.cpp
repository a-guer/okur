// QML sınamaları için Varlik.h: `import KelamVarlik` → Varlik.kulliyat / zorunlu / neden (qml/varlik.js kullanır).
// Uygulama nesnesi kurulunca kaydedilir; her QML sınama ikilisine bağlanır (kelam_qml_test).

#include "yardimci/Varlik.h"

#include <QCoreApplication>
#include <QtQml>

namespace {

class Varlik : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool kulliyat READ kulliyat CONSTANT)
    Q_PROPERTY(bool zorunlu READ zorunlu CONSTANT)
    Q_PROPERTY(QString neden READ neden CONSTANT)

public:
    using QObject::QObject;
    static bool kulliyat() { return kelam::sinama::kulliyatVar(); }
    static bool zorunlu() { return kelam::sinama::varlikZorunlu(); }
    static QString neden() { return QString::fromUtf8(kelam::sinama::varlikNedeni("Herkul külliyatı")); }
};

void kaydet()
{
    qmlRegisterSingletonInstance("KelamVarlik", 1, 0, "Varlik", new Varlik(QCoreApplication::instance()));
}

} // namespace

Q_COREAPP_STARTUP_FUNCTION(kaydet)

#include "VarlikQml.moc"
