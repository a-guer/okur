#include <QtTest>

#include "cekirdek/anytype/GrpcWeb.h"

#include <QNetworkAccessManager>
#include <QTcpServer>
#include <QTcpSocket>

using namespace kelam::anytype;
using namespace Qt::StringLiterals;

namespace {

// Tek yanıtlık sahte HTTP/1.1 sunucusu: gelen isteği saklar, hazır yanıtı yollar.
class SahteSunucu : public QObject {
public:
    SahteSunucu()
    {
        QVERIFY2(m_sunucu.listen(QHostAddress::LocalHost, 0), "dinlenemedi");
        connect(&m_sunucu, &QTcpServer::newConnection, this, [this] {
            m_soket = m_sunucu.nextPendingConnection();
            connect(m_soket, &QTcpSocket::readyRead, this, &SahteSunucu::oku);
        });
    }
    QUrl adres() const { return QUrl(u"http://127.0.0.1:%1"_s.arg(m_sunucu.serverPort())); }
    QByteArray istek() const { return m_istek; }
    QByteArray yanit;  // tüm HTTP yanıtı (durum satırı dahil)

private:
    void oku()
    {
        m_istek += m_soket->readAll();
        const int son = m_istek.indexOf("\r\n\r\n");
        if (son < 0) return;
        const QByteArray bas = m_istek.left(son).toLower();
        const int k = bas.indexOf("content-length:");
        const int uzun = k < 0 ? 0 : bas.mid(k + 15, bas.indexOf("\r\n", k) < 0 ? -1 : bas.indexOf("\r\n", k) - k - 15).trimmed().toInt();
        if (m_istek.size() < son + 4 + uzun) return;
        m_soket->write(yanit);
        m_soket->flush();
        m_soket->disconnectFromHost();
    }
    QTcpServer m_sunucu;
    QTcpSocket* m_soket = nullptr;
    QByteArray m_istek;
};

QByteArray httpYanit(const QByteArray& govde, const QByteArray& ekBaslik = {})
{
    return "HTTP/1.1 200 OK\r\nContent-Type: application/grpc-web+proto\r\n" + ekBaslik
        + "Content-Length: " + QByteArray::number(govde.size()) + "\r\nConnection: close\r\n\r\n" + govde;
}

}  // namespace

class TstAnytypeGrpcWeb : public QObject {
    Q_OBJECT
private slots:
    void test_cerceve_kodlama()
    {
        const QByteArray c = GrpcWeb::cerceveyle(QByteArray("abc"));
        QCOMPARE(c.toHex(), QByteArray("0000000003616263"));
        QCOMPARE(GrpcWeb::cerceveyle({}).toHex(), QByteArray("0000000000"));
    }

    void test_cerceve_cozme()
    {
        QByteArray govde = GrpcWeb::cerceveyle("xyz");
        govde += QByteArray::fromHex("80") + QByteArray::fromHex("00000000") ;
        const auto sonuc = GrpcWeb::cerceveleriCoz(govde);
        QVERIFY(sonuc.has_value());
        QCOMPARE(sonuc->mesaj, QByteArray("xyz"));
        // kesik çerçeve
        QVERIFY(!GrpcWeb::cerceveleriCoz(QByteArray::fromHex("000000000a61")).has_value());
    }

    void test_basarili_cagri()
    {
        SahteSunucu s;
        QByteArray govde = GrpcWeb::cerceveyle("yanit");
        const QByteArray tr = "grpc-status: 0\r\n";
        govde += QByteArray(1, char(0x80)) + QByteArray::fromHex("00000010") + tr;
        s.yanit = httpYanit(govde);
        QNetworkAccessManager ag;
        GrpcWeb g(&ag, s.adres());
        QString hata = u"eski"_s;
        const QByteArray y = g.cagir(u"AppGetVersion"_s, "istek", {}, &hata);
        QVERIFY2(hata.isEmpty(), qPrintable(hata));
        QCOMPARE(y, QByteArray("yanit"));
        QVERIFY(s.istek().startsWith("POST /anytype.ClientCommands/AppGetVersion HTTP/1.1"));
        QVERIFY(s.istek().endsWith(GrpcWeb::cerceveyle("istek")));
    }

    void test_trailer_hata_durumu()
    {
        SahteSunucu s;
        const QByteArray tr = "grpc-status: 13\r\ngrpc-message: i%C3%A7 hata\r\n";
        s.yanit = httpYanit(QByteArray(1, char(0x80)) + QByteArray::fromHex("00000000").replace(3, 1, QByteArray(1, char(tr.size()))) + tr);
        QNetworkAccessManager ag;
        GrpcWeb g(&ag, s.adres());
        QString hata;
        const QByteArray y = g.cagir(u"X"_s, {}, {}, &hata);
        QVERIFY(y.isEmpty());
        QVERIFY(hata.contains(u"13"_s));
        QVERIFY2(hata.contains(u"iç hata"_s), qPrintable(hata));
    }

    void test_http_basliginda_grpc_status()
    {
        SahteSunucu s;
        s.yanit = httpYanit({}, "grpc-status: 16\r\ngrpc-message: yetkisiz\r\n");
        QNetworkAccessManager ag;
        GrpcWeb g(&ag, s.adres());
        QString hata;
        g.cagir(u"X"_s, {}, {}, &hata);
        QVERIFY(hata.contains(u"16"_s));
        QVERIFY(hata.contains(u"yetkisiz"_s));
    }

    void test_ust_veri_basliklari()
    {
        SahteSunucu s;
        s.yanit = httpYanit(QByteArray(1, char(0x80)) + QByteArray::fromHex("00000010") + "grpc-status: 0\r\n");
        QNetworkAccessManager ag;
        GrpcWeb g(&ag, s.adres());
        QString hata;
        g.cagir(u"X"_s, {}, {{"token", "tok123"}, {"local-api-secret", "sir456"}}, &hata);
        QVERIFY2(hata.isEmpty(), qPrintable(hata));
        const QByteArray i = s.istek().toLower();
        QVERIFY(i.contains("\r\ntoken: tok123\r\n"));
        QVERIFY(i.contains("\r\nlocal-api-secret: sir456\r\n"));
        QVERIFY(i.contains("\r\ncontent-type: application/grpc-web+proto\r\n"));
        QVERIFY(i.contains("\r\nx-grpc-web: 1\r\n"));
    }

    void test_zaman_asimi()
    {
        QTcpServer sessiz;  // bağlantıyı kabul eder, yanıt vermez
        QVERIFY(sessiz.listen(QHostAddress::LocalHost, 0));
        QNetworkAccessManager ag;
        GrpcWeb g(&ag, QUrl(u"http://127.0.0.1:%1"_s.arg(sessiz.serverPort())));
        QString hata;
        QElapsedTimer t;
        t.start();
        const QByteArray y = g.cagir(u"X"_s, {}, {}, &hata, 300);
        QVERIFY(y.isEmpty());
        QVERIFY(!hata.isEmpty());
        QVERIFY(t.elapsed() < 3000);
    }

    void test_baglanti_hatasi()
    {
        QNetworkAccessManager ag;
        GrpcWeb g(&ag, QUrl(u"http://127.0.0.1:9"_s));
        QString hata;
        g.cagir(u"X"_s, {}, {}, &hata, 3000);
        QVERIFY(!hata.isEmpty());
    }
};

QTEST_GUILESS_MAIN(TstAnytypeGrpcWeb)
#include "tst_anytype_grpcweb.moc"
