#include "cekirdek/anytype/MotorSureci.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QProcessEnvironment>
#include <QRandomGenerator>
#include <QTcpServer>

namespace kelam::anytype {

namespace {
const QByteArray kHaziSatirOnEki = "gRPC Web proxy started at: ";

QByteArray rastgeleGizli() {
    QByteArray ham(32, '\0');
    QRandomGenerator::system()->fillRange(reinterpret_cast<quint32*>(ham.data()), ham.size() / 4);
    return ham.toHex();
}

// Boş bir yerel kapı seç (motor `:0` için gerçek kapıyı yazmazsa yedek yol).
int bosKapi() {
    QTcpServer s;
    if (!s.listen(QHostAddress::LocalHost, 0)) return 0;
    return s.serverPort();
}
}  // namespace

MotorSureci::MotorSureci(QObject* ebeveyn) : QObject(ebeveyn) {}

MotorSureci::~MotorSureci() { durdur(); }

bool MotorSureci::calisiyor() const { return m_surec && m_surec->state() != QProcess::NotRunning; }

void MotorSureci::gunlugeYaz(const QByteArray& veri) {
    if (m_gunlukYolu.isEmpty() || veri.isEmpty()) return;
    QFile f(m_gunlukYolu);
    if (f.open(QIODevice::WriteOnly | QIODevice::Append)) f.write(veri);
}

void MotorSureci::stdoutIsle() {
    if (!m_surec) return;
    const QByteArray yeni = m_surec->readAll();
    gunlugeYaz(yeni);
    m_satirTamponu += yeni;
    qsizetype i;
    while ((i = m_satirTamponu.indexOf('\n')) >= 0) {
        const QByteArray satir = m_satirTamponu.left(i).trimmed();
        m_satirTamponu.remove(0, i + 1);
        if (satir.startsWith(kHaziSatirOnEki)) m_hazirAdresMetni = QString::fromUtf8(satir.mid(kHaziSatirOnEki.size()));
    }
}

bool MotorSureci::bir_deneme(const Ayar& ayar, const QString& grpcWebAdres, QString* hata, bool* kapiSifir) {
    *kapiSifir = false;
    m_satirTamponu.clear();
    m_hazirAdresMetni.clear();
    m_hazir = false;
    m_durduruluyor = false;

    m_surec = std::make_unique<QProcess>();
    m_surec->setProgram(ayar.ikili);
    m_surec->setArguments({QStringLiteral("127.0.0.1:0"), grpcWebAdres});
    m_surec->setWorkingDirectory(ayar.calismaDizini);
    m_surec->setProcessChannelMode(QProcess::MergedChannels);
    QProcessEnvironment ortam = QProcessEnvironment::systemEnvironment();
    ortam.insert(QStringLiteral("ANYTYPE_PARENT_LIFELINE"), QStringLiteral("stdin"));
    ortam.insert(QStringLiteral("ANYTYPE_API_DISABLE_RATE_LIMIT"), QStringLiteral("1"));
    m_surec->setProcessEnvironment(ortam);

    QProcess* p = m_surec.get();
    connect(p, &QProcess::finished, this, [this](int kod, QProcess::ExitStatus) {
        if (m_hazir && !m_durduruluyor) emit beklenmedikCikis(kod);
    });
    p->start();
    if (!p->waitForStarted(5000)) {
        *hata = QStringLiteral("motor başlatılamadı: %1").arg(p->errorString());
        m_surec.reset();
        return false;
    }
    // Yaşam hattı: ilk satır sır. (Sır yalnız bu boruya yazılır; günlüğe/çıktıya gitmez.)
    p->write("secret " + m_gizli + "\n");

    QElapsedTimer t;
    t.start();
    const qint64 sinirMs = std::chrono::milliseconds(ayar.hazirSuresi).count();
    while (m_hazirAdresMetni.isEmpty()) {
        const qint64 kalan = sinirMs - t.elapsed();
        if (kalan <= 0) {
            *hata = QStringLiteral("motor %1 sn içinde hazır olmadı").arg(ayar.hazirSuresi.count());
            break;
        }
        if (!p->waitForReadyRead(static_cast<int>(qMin<qint64>(kalan, 200)))) {
            if (p->state() == QProcess::NotRunning) {
                stdoutIsle();
                if (!m_hazirAdresMetni.isEmpty()) break;
                *hata = QStringLiteral("motor hazır olmadan çıktı (kod %1); bkz. motor.log").arg(p->exitCode());
                break;
            }
            continue;
        }
        stdoutIsle();
    }
    if (m_hazirAdresMetni.isEmpty()) {
        m_durduruluyor = true;
        if (p->state() != QProcess::NotRunning) {
            p->kill();
            p->waitForFinished(3000);
        }
        m_surec.reset();
        return false;
    }

    const QUrl url(QStringLiteral("http://") + m_hazirAdresMetni);
    if (url.port() <= 0) {
        *kapiSifir = true;
        *hata = QStringLiteral("motor gerçek kapıyı bildirmedi: %1").arg(m_hazirAdresMetni);
        m_durduruluyor = true;
        p->kill();
        p->waitForFinished(3000);
        m_surec.reset();
        return false;
    }
    m_adres = url;
    m_hazir = true;
    connect(p, &QProcess::readyRead, this, &MotorSureci::stdoutIsle);
    return true;
}

// Önceki koşunun günlüğü motor.log.1'e geçer (tek yedek); yeni motor.log yalnız sahibine açık (0600) yaratılır.
void MotorSureci::gunluguDondur() {
    const QString yedek = m_gunlukYolu + QStringLiteral(".1");
    if (QFile::exists(m_gunlukYolu)) {
        QFile::remove(yedek);
        QFile::rename(m_gunlukYolu, yedek);
        QFile::setPermissions(yedek, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    }
    QFile f(m_gunlukYolu);
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
}

bool MotorSureci::baslat(const Ayar& ayar, QString* hata) {
    QString yedek;
    QString& h = hata ? *hata : yedek;
    h.clear();
    if (calisiyor()) {
        h = QStringLiteral("motor zaten çalışıyor");
        return false;
    }
    if (!QFile::exists(ayar.ikili)) {
        h = QStringLiteral("motor ikilisi yok: %1").arg(ayar.ikili);
        return false;
    }
    QDir().mkpath(ayar.calismaDizini);
    m_gunlukYolu = QDir(ayar.calismaDizini).filePath(QStringLiteral("motor.log"));
    gunluguDondur();
    m_gizli = rastgeleGizli();

    bool kapiSifir = false;
    if (bir_deneme(ayar, QStringLiteral("127.0.0.1:0"), &h, &kapiSifir)) return true;
    if (!kapiSifir) return false;
    // Yedek: boş bir kapıyı biz seçip motora açıkça veririz.
    const int kapi = bosKapi();
    if (kapi == 0) {
        h = QStringLiteral("boş kapı bulunamadı");
        return false;
    }
    h.clear();
    return bir_deneme(ayar, QStringLiteral("127.0.0.1:%1").arg(kapi), &h, &kapiSifir);
}

void MotorSureci::stdinKapat() {
    if (m_surec) m_surec->closeWriteChannel();
}

void MotorSureci::durdur(int beklemeMs) {
    if (!m_surec) return;
    m_durduruluyor = true;
    QProcess* p = m_surec.get();
    if (p->state() != QProcess::NotRunning) {
        p->write("shutdown\n");
        p->closeWriteChannel();
        if (!p->waitForFinished(beklemeMs)) {
            p->kill();
            p->waitForFinished(3000);
        }
    }
    stdoutIsle();
    m_surec.reset();
    m_hazir = false;
}

}  // namespace kelam::anytype
