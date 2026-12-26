#include "yardimci/SahteTlsSunucusu.h"

#include <QFile>
#include <QHostAddress>
#include <QPointer>
#include <QSemaphore>
#include <QSslCertificate>
#include <QSslKey>
#include <QSslSocket>
#include <QTcpServer>
#include <QThread>
#include <QTimer>

#include <memory>

namespace kelam::sinama {

namespace {

constexpr qint64 PARCA = 16 * 1024;

QByteArray parcaYaz(const QByteArray& veri)
{
    return QByteArray::number(veri.size(), 16) + "\r\n" + veri + "\r\n";
}

// Bir bağlantı: tek istek, tek yanıt (Connection: close).
class Baglanti : public QObject {
public:
    Baglanti(QSslSocket* soket, SahteTlsSunucusu* sunucu) : QObject(soket), soket_(soket), sunucu_(sunucu)
    {
        connect(soket, &QSslSocket::readyRead, this, [this] { oku(); });
        connect(soket, &QSslSocket::disconnected, this, [this] {
            bitir();
            soket_->deleteLater();
        });
        connect(soket, &QSslSocket::encryptedBytesWritten, this, [this] { akisDevam(); });
        // El sıkışma hatası (istemci sertifikayı reddetti): bağlantı kapanır, istek sayılmaz.
        connect(soket, &QSslSocket::sslErrors, this, [] {});
    }

private:
    void oku()
    {
        tampon_.append(soket_->readAll());
        if (basladi_)
            return;
        const qsizetype son = tampon_.indexOf("\r\n\r\n");
        if (son < 0)
            return;
        basladi_ = true;
        SahteTlsSunucusu::Istek istek;
        const QList<QByteArray> satirlar = tampon_.left(son).split('\n');
        const QList<QByteArray> ilk = satirlar.value(0).trimmed().split(' ');
        istek.yontem = ilk.value(0);
        istek.yol = ilk.value(1);
        istek.surum = ilk.value(2);
        for (qsizetype i = 1; i < satirlar.size(); ++i) {
            const qsizetype iki = satirlar[i].indexOf(':');
            if (iki > 0)
                istek.basliklar.insert(satirlar[i].left(iki).trimmed().toLower(), satirlar[i].mid(iki + 1).trimmed());
        }
        sunucu_->kaydet(istek);
        sunucu_->istekBasladi();
        surdu_ = true;
        yanit_ = sunucu_->isle(istek);
        if (yanit_.yanitsiz)
            return;
        if (yanit_.gecikmeMs > 0)
            QTimer::singleShot(yanit_.gecikmeMs, this, [this] { yaz(); });
        else
            yaz();
    }

    void yaz()
    {
        QByteArray bas = "HTTP/1.1 " + QByteArray::number(yanit_.durum) + " X\r\n";
        for (const auto& [ad, deger] : yanit_.basliklar)
            bas += ad + ": " + deger + "\r\n";
        const bool parcali = yanit_.parcali || yanit_.akisBayt >= 0 || yanit_.bozukParca;
        if (parcali)
            bas += "Transfer-Encoding: chunked\r\n";
        else
            bas += "Content-Length: " + QByteArray::number(yanit_.govde.size()) + "\r\n";
        bas += "Connection: close\r\n\r\n";
        soket_->write(bas);
        if (yanit_.akisBayt >= 0) {
            kalan_ = yanit_.akisBayt;
            if (!yanit_.akisBasi.isEmpty()) {
                soket_->write(parcaYaz(yanit_.akisBasi));
                sunucu_->akisYazildi(yanit_.akisBasi.size());
                kalan_ -= yanit_.akisBasi.size();
            }
            akis_ = true;
            akisDevam();
            return;
        }
        if (yanit_.bozukParca) {
            soket_->write(parcaYaz(yanit_.govde.left(PARCA)));
            soket_->write("zz-bozuk\r\n");   // onaltılık olmayan boy satırı, ardından kapanış
        } else if (yanit_.kopmaBayt >= 0) {
            soket_->write(yanit_.govde.left(yanit_.kopmaBayt));   // gövde ortasında kopuş
        } else if (parcali) {
            for (qsizetype i = 0; i < yanit_.govde.size(); i += PARCA)
                soket_->write(parcaYaz(yanit_.govde.mid(i, PARCA)));
            soket_->write("0\r\n\r\n");
        } else {
            soket_->write(yanit_.govde);
        }
        bitir();
        soket_->disconnectFromHost();
    }

    // İstemci okudukça (şifreli yazma kuyruğu boşaldıkça) bir sonraki parça.
    void akisDevam()
    {
        if (!akis_ || soket_->state() != QAbstractSocket::ConnectedState)
            return;
        while (kalan_ > 0 && soket_->encryptedBytesToWrite() + soket_->bytesToWrite() < 4 * PARCA) {
            const qint64 n = std::min(kalan_, PARCA);
            soket_->write(parcaYaz(QByteArray(n, 'a')));
            sunucu_->akisYazildi(n);
            kalan_ -= n;
        }
        if (kalan_ == 0) {
            akis_ = false;
            soket_->write("0\r\n\r\n");
            bitir();
            soket_->disconnectFromHost();
        }
    }

    void bitir()
    {
        akis_ = false;
        if (surdu_) {
            surdu_ = false;
            sunucu_->istekBitti();
        }
    }

    QSslSocket* soket_;
    SahteTlsSunucusu* sunucu_;
    QByteArray tampon_;
    bool basladi_ = false, surdu_ = false, akis_ = false;
    qint64 kalan_ = 0;
    SahteTlsSunucusu::Yanit yanit_;
};

class TlsDinleyici : public QTcpServer {
public:
    TlsDinleyici(SahteTlsSunucusu* sunucu, QSslCertificate sertifika, QSslKey anahtar)
        : sunucu_(sunucu), sertifika_(std::move(sertifika)), anahtar_(std::move(anahtar))
    {
    }

protected:
    void incomingConnection(qintptr tanitici) override
    {
        sunucu_->baglantiGeldi();
        auto* soket = new QSslSocket(this);
        if (!soket->setSocketDescriptor(tanitici)) {
            delete soket;
            return;
        }
        if (sunucu_->duzMetin()) {
            connect(soket, &QSslSocket::disconnected, soket, &QObject::deleteLater);
            soket->write("HTTP/1.1 200 OK\r\nContent-Length: 0\r\n\r\n");   // TLS yerine düz metin
            soket->disconnectFromHost();
            return;
        }
        soket->setLocalCertificate(sertifika_);
        soket->setPrivateKey(anahtar_);
        soket->setPeerVerifyMode(QSslSocket::VerifyNone);
        new Baglanti(soket, sunucu_);
        soket->startServerEncryption();
    }

private:
    SahteTlsSunucusu* sunucu_;
    QSslCertificate sertifika_;
    QSslKey anahtar_;
};

QByteArray dosyaOku(const QString& yol)
{
    QFile f(yol);
    if (!f.open(QIODevice::ReadOnly))
        qFatal("sınama sertifikası açılamadı");
    return f.readAll();
}

} // namespace

QString SahteTlsSunucusu::veriYolu(const QString& ad)
{
    return QStringLiteral(KELAM_DEPO_KOKU "/masaustu/tests/veri/baglanti/") + ad;
}

SahteTlsSunucusu::SahteTlsSunucusu(Isleyici isleyici, const QString& sertifika, const QHostAddress& dinle)
    : isleyici_(std::move(isleyici))
{
    const QList<QSslCertificate> sertifikalar = QSslCertificate::fromData(dosyaOku(veriYolu(sertifika)), QSsl::Pem);
    // Anahtar DER: açık depo taraması metin biçimli özel anahtar başlığını sır sayar (sınama anahtarı sır değildir).
    const QSslKey anahtar(dosyaOku(veriYolu(QStringLiteral("ornek-test-anahtar.der"))), QSsl::Ec, QSsl::Der);
    if (sertifikalar.isEmpty() || anahtar.isNull())
        qFatal("sınama sertifikası okunamadı");
    is_ = new QThread;
    is_->setObjectName(QStringLiteral("sahte-tls"));
    is_->start();
    QSemaphore hazir;
    auto* tcp = new TlsDinleyici(this, sertifikalar.first(), anahtar);
    tcp->moveToThread(is_);
    QMetaObject::invokeMethod(tcp, [this, tcp, &hazir, dinle] {
        kapi_ = tcp->listen(dinle, 0) ? tcp->serverPort() : 0;
        hazir.release();
    }, Qt::QueuedConnection);
    hazir.acquire();
    QObject::connect(is_, &QThread::finished, tcp, &QObject::deleteLater);
}

SahteTlsSunucusu::~SahteTlsSunucusu()
{
    is_->quit();
    is_->wait();
    delete is_;
}

QList<SahteTlsSunucusu::Istek> SahteTlsSunucusu::istekler() const
{
    QMutexLocker k(&kilit_);
    return istekler_;
}

void SahteTlsSunucusu::kaydet(const Istek& istek)
{
    QMutexLocker k(&kilit_);
    istekler_.append(istek);
}

void SahteTlsSunucusu::istekBasladi()
{
    const int simdi = ++suren_;
    int onceki = enCok_.load();
    while (simdi > onceki && !enCok_.compare_exchange_weak(onceki, simdi)) {
    }
}

} // namespace kelam::sinama
