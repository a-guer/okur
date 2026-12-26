#include "arayuz/TekSurec.h"

#include "cekirdek/Kaynaklar.h"

#include <QCryptographicHash>
#include <QDir>
#include <QLocalSocket>
#include <QLoggingCategory>
#include <QThread>

namespace kelam {

namespace {
Q_LOGGING_CATEGORY(lcTekSurec, "kelam.teksurec")

const QByteArray ONE_GEL = QByteArrayLiteral("one-gel\n");

// Soket adı veri dizinine özgüdür (iki kullanıcı ya da iki kurulum birbirini engellemesin).
QString soketAdi(const QString& anahtar, const QString& dizin)
{
    const QByteArray ozet = QCryptographicHash::hash(QDir(dizin).absolutePath().toUtf8(), QCryptographicHash::Sha1);
    return anahtar + QLatin1Char('-') + QString::fromLatin1(ozet.toHex().left(16));
}

// Çalışan ilk sürece iletiyi bırakır. Soket hazır olmayabilir (ilk süreç kilidi aldı, henüz dinlemiyor): kısa denemeler.
bool oneGelIlet(const QString& ad)
{
    for (int deneme = 0; deneme < 20; ++deneme) {
        QLocalSocket s;
        s.connectToServer(ad);
        if (s.waitForConnected(300)) {
            QByteArray ileti = ONE_GEL;
            const QByteArray belirtec = qgetenv("XDG_ACTIVATION_TOKEN");
            if (!belirtec.isEmpty())
                ileti += "belirtec=" + belirtec + "\n";
            s.write(ileti);
            s.flush();
            s.waitForBytesWritten(1000);
            s.disconnectFromServer();
            return true;
        }
        QThread::msleep(100);
    }
    return false;
}
}  // namespace

TekSurec::TekSurec(QObject* ebeveyn) : QObject(ebeveyn) {}

TekSurec::~TekSurec()
{
    if (sunucu_)
        sunucu_->close();
    if (kilit_)
        kilit_->unlock();
}

bool TekSurec::ilkMi(const QString& anahtar)
{
    return ilkMi(anahtar, Kaynaklar::veriDizini());
}

bool TekSurec::ilkMi(const QString& anahtar, const QString& dizin)
{
    QDir().mkpath(dizin);
    const QString ad = soketAdi(anahtar, dizin);
    auto kilit = std::make_unique<QLockFile>(QDir(dizin).filePath(QStringLiteral("okur.kilit")));
    kilit->setStaleLockTime(0);   // yalnız ölü süreç bayattır; yaşlı ama canlı sürecin kilidi kapılmaz
    if (!kilit->tryLock(0)) {
        if (kilit->error() != QLockFile::LockFailedError) {
            // İzin/yol hatası: tek süreç denetimi yapılamaz; başlamayı engellemeyiz.
            qCWarning(lcTekSurec) << "Kilit dosyası kullanılamadı (hata" << kilit->error() << "); denetim atlandı.";
            return true;
        }
        if (oneGelIlet(ad))
            return false;
        // İleti ulaşmadı: sahip çökmüş olabilir (kilit bayat). Bayatsa kilit temizlenip yeniden denenir; ikinci süreç
        // Okur çalışmıyorken sessizce çıkmaz. Sahip canlıysa (dinlemese de) o süreç çalışıyordur.
        kilit->removeStaleLockFile();
        if (!kilit->tryLock(0)) {
            qCWarning(lcTekSurec) << "Çalışan Okur'a ulaşılamadı; ikinci süreç başlamıyor.";
            return false;
        }
    }
    // Kilit bizde. Artakalan (çökmüş sürecin) soketi silinir; dinlemeye başlanır.
    QLocalServer::removeServer(ad);
    auto sunucu = std::make_unique<QLocalServer>();
    sunucu->setSocketOptions(QLocalServer::UserAccessOption);
    if (!sunucu->listen(ad)) {
        qCWarning(lcTekSurec) << "Yerel soket açılamadı:" << sunucu->errorString();
        // Kilit yine de bizde; öne gelme iletisi alınamaz ama tek süreç korunur.
    } else {
        connect(sunucu.get(), &QLocalServer::newConnection, this, &TekSurec::baglantiGeldi);
    }
    kilit_ = std::move(kilit);
    sunucu_ = std::move(sunucu);
    return true;
}

void TekSurec::baglantiGeldi()
{
    while (QLocalSocket* s = sunucu_->nextPendingConnection()) {
        connect(s, &QLocalSocket::disconnected, s, &QObject::deleteLater);
        const auto oku = [this, s] {
            const QByteArray veri = s->readAll();
            if (!veri.contains("one-gel"))
                return;
            QString belirtec;
            for (const QByteArray& satir : veri.split('\n'))
                if (satir.startsWith("belirtec="))
                    belirtec = QString::fromUtf8(satir.mid(9));
            emit oneGelIstendi(belirtec);
        };
        if (s->bytesAvailable() > 0)
            oku();
        else
            connect(s, &QLocalSocket::readyRead, this, oku);
    }
}

}  // namespace kelam
