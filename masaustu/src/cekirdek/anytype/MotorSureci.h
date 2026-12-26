#pragma once

// Anytype motorunu (anytype-heart `grpc-server`) yardımcı süreç olarak başlatır ve yaşatır.
// Başlatma: `<ikili> 127.0.0.1:0 127.0.0.1:0` (ikilinin kendisi grpc-server; argv[1] gRPC, argv[2] gRPC-Web adresi); motorun kendi seçtiği gRPC-Web kapısı stdout'taki
// `gRPC Web proxy started at: <adres>` satırından okunur. stdin yaşam hattıdır (ANYTYPE_PARENT_LIFELINE=stdin):
// ilk satır `secret <hex>`, kapanırken `shutdown`; stdin kapanırsa motor kendiliğinden çıkar.

#include <QObject>
#include <QProcess>
#include <QString>
#include <QUrl>

#include <chrono>
#include <memory>

namespace kelam::anytype {

class MotorSureci : public QObject {
    Q_OBJECT
public:
    struct Ayar {
        QString ikili;
        QString calismaDizini;
        std::chrono::seconds hazirSuresi{20};
    };

    explicit MotorSureci(QObject* ebeveyn = nullptr);
    ~MotorSureci() override;

    // Eşzamanlı: hazır satırı gelene dek bekler. Hata metni *hata'ya (sır içermez).
    bool baslat(const Ayar& ayar, QString* hata);
    QUrl grpcWebAdresi() const { return m_adres; }
    // "shutdown\n" yazar, beklemeMs (varsayılan 15 sn) bekler, sonra öldürür.
    void durdur(int beklemeMs = 15000);
    bool calisiyor() const;
    // Motor sürecinin işletim sistemi kimliği (başarım ölçümünde /proc/<pid>/status için); çalışmıyorsa 0.
    qint64 pid() const { return m_surec ? m_surec->processId() : 0; }
    // Yerel API sırrı (onaltılık, 64 karakter). Asla günlüğe yazılmaz.
    QByteArray gizli() const { return m_gizli; }
    // Yaşam hattını kapatır (motor kendiliğinden çıkmalı); sınamalar için.
    void stdinKapat();

signals:
    void beklenmedikCikis(int kod);

private:
    bool bir_deneme(const Ayar& ayar, const QString& grpcWebAdres, QString* hata, bool* kapiSifir);
    void stdoutIsle();
    void gunlugeYaz(const QByteArray& veri);
    void gunluguDondur();

    std::unique_ptr<QProcess> m_surec;
    QByteArray m_gizli;
    QUrl m_adres;
    QByteArray m_satirTamponu;
    QString m_gunlukYolu;
    bool m_durduruluyor = false;
    bool m_hazir = false;
    QString m_hazirAdresMetni;
};

}  // namespace kelam::anytype
