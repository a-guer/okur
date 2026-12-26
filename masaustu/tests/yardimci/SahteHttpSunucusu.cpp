#include "yardimci/SahteHttpSunucusu.h"

#include <QHostAddress>
#include <QSemaphore>
#include <QTcpServer>
#include <QTcpSocket>
#include <QThread>
#include <QTimer>

namespace kelam::sinama {

namespace {

// Bir bağlantının okunan baytları; istek tamamlanınca (başlıklar + Content-Length kadar gövde) işlenir.
void baglantiyaBagla(QTcpSocket* soket, SahteHttpSunucusu* sunucu)
{
    auto tampon = std::make_shared<QByteArray>();
    QObject::connect(soket, &QTcpSocket::readyRead, soket, [soket, sunucu, tampon] {
        tampon->append(soket->readAll());
        const qsizetype son = tampon->indexOf("\r\n\r\n");
        if (son < 0)
            return;
        SahteHttpSunucusu::Istek istek;
        const QList<QByteArray> satirlar = tampon->left(son).split('\n');
        const QList<QByteArray> ilk = satirlar.value(0).trimmed().split(' ');
        istek.yontem = ilk.value(0);
        istek.yol = ilk.value(1);
        for (qsizetype i = 1; i < satirlar.size(); ++i) {
            const qsizetype iki = satirlar[i].indexOf(':');
            if (iki > 0)
                istek.basliklar.insert(satirlar[i].left(iki).trimmed().toLower(), satirlar[i].mid(iki + 1).trimmed());
        }
        const qsizetype uzunluk = istek.basliklar.value("content-length", "0").toLongLong();
        if (tampon->size() - (son + 4) < uzunluk)
            return;
        istek.govde = tampon->mid(son + 4, uzunluk);
        tampon->clear();
        sunucu->kaydet(istek);
        const SahteHttpSunucusu::Yanit y = sunucu->isle(istek);
        if (y.yanitsiz)
            return;
        if (y.kopar) {
            soket->abort();   // yanıtsız kapanış (RST); disconnected → deleteLater
            return;
        }
        QByteArray ekBasliklar;
        for (const auto& [ad, deger] : y.basliklar)
            ekBasliklar += ad + ": " + deger + "\r\n";
        const QByteArray cikti = "HTTP/1.1 " + QByteArray::number(y.durum) + " X\r\n" + ekBasliklar +
                                 "Content-Type: application/json; charset=utf-8\r\n"
                                 "Content-Length: " + QByteArray::number(y.govde.size()) + "\r\n"
                                 "Connection: close\r\n\r\n" + y.govde;
        const auto yaz = [soket, cikti] {
            soket->write(cikti);
            soket->disconnectFromHost();
        };
        if (y.gecikmeMs > 0)
            QTimer::singleShot(y.gecikmeMs, soket, yaz);   // soket bu arada kapanırsa iptal olur
        else
            yaz();
    });
    QObject::connect(soket, &QTcpSocket::disconnected, soket, &QObject::deleteLater);
}

} // namespace

SahteHttpSunucusu::SahteHttpSunucusu(Isleyici isleyici) : isleyici_(std::move(isleyici))
{
    is_ = new QThread;
    is_->setObjectName(QStringLiteral("sahte-http"));
    is_->start();
    QSemaphore hazir;
    auto* tcp = new QTcpServer;
    tcp->moveToThread(is_);
    QMetaObject::invokeMethod(tcp, [this, tcp, &hazir] {
        tcp->listen(QHostAddress::LocalHost, 0);
        kapi_ = tcp->serverPort();
        QObject::connect(tcp, &QTcpServer::newConnection, tcp, [this, tcp] {
            while (QTcpSocket* s = tcp->nextPendingConnection())
                baglantiyaBagla(s, this);
        });
        hazir.release();
    }, Qt::QueuedConnection);
    hazir.acquire();
    QObject::connect(is_, &QThread::finished, tcp, &QObject::deleteLater);
}

SahteHttpSunucusu::~SahteHttpSunucusu()
{
    is_->quit();
    is_->wait();
    delete is_;
}

QUrl SahteHttpSunucusu::adres() const
{
    return QUrl(QStringLiteral("http://127.0.0.1:%1/").arg(kapi_));
}

QList<SahteHttpSunucusu::Istek> SahteHttpSunucusu::istekler() const
{
    QMutexLocker k(&kilit_);
    return istekler_;
}

void SahteHttpSunucusu::kaydet(const Istek& istek)
{
    QMutexLocker k(&kilit_);
    istekler_.append(istek);
}

} // namespace kelam::sinama
