#pragma once

// Anytype motoruna (anytype-heart v0.51.15) önyükleme için gönderilen istekler ve gelen yanıtlar.
// Alan numaraları `commands.proto` / `models.proto`'dandır (her kurucunun üstünde satır atfı var).
// İstek kurucuları ham protobuf gövdesi (QByteArray) verir; gRPC-Web çerçevelemesi taşıma katmanındadır.

#include "cekirdek/anytype/Protobuf.h"

#include <QByteArray>
#include <QString>

namespace kelam::anytype {

// Rpc.Account.NetworkMode (commands.proto:1393)
enum class AgKipi { Varsayilan = 0, YalnizYerel = 1 };

// Her yanıtın `error` alanı: code (1), description (2). kod 0 = NULL (hata yok).
struct MotorHatasi {
    int kod = 0;
    QString aciklama;
    bool var() const { return kod != 0; }
};

// İstekler
QByteArray appGetVersion();  // boş istek (Rpc.App.GetVersion.Request)
QByteArray initialSetParameters(const QString& platform, const QString& surum, const QString& calismaDizini);
QByteArray walletCreate(const QString& kok);
QByteArray walletRecover(const QString& kok, const QString& ifade);
QByteArray walletCreateSession(const QString& ifade);
QByteArray accountCreate(const QString& ad, AgKipi kip, const QString& jsonApiAdresi);
QByteArray accountSelect(const QString& id, const QString& kok, AgKipi kip, const QString& jsonApiAdresi);
QByteArray accountChangeJsonApiAddr(const QString& adres);
QByteArray accountLocalLinkCreateApp(const QString& uygulamaAdi);
QByteArray accountStop(bool veriyiSil);
QByteArray spaceMakeShareable(const QString& alan);
QByteArray spaceInviteGenerate(const QString& alan);

// Yanıtlar. Bozuk (çözülemeyen) gövdede hata.kod = BOZUK_YANIT.
constexpr int BOZUK_YANIT = -1;

struct SurumYaniti {
    MotorHatasi hata;
    QString surum;
    static SurumYaniti coz(const QByteArray& veri);
};
struct WalletCreateYaniti {
    MotorHatasi hata;
    QString ifade;
    static WalletCreateYaniti coz(const QByteArray& veri);
};
struct OturumYaniti {
    MotorHatasi hata;
    QString token, hesapId;
    static OturumYaniti coz(const QByteArray& veri);
};
struct HesapYaniti {
    MotorHatasi hata;
    QString hesapId, ilkAlanId, agId;
    static HesapYaniti coz(const QByteArray& veri);
};
struct JsonApiDurumu {
    MotorHatasi hata;
    bool basarili = false;
    QString adres, aciklama;
    static JsonApiDurumu coz(const QByteArray& veri);
};
struct UygulamaAnahtari {
    MotorHatasi hata;
    QString anahtar;
    static UygulamaAnahtari coz(const QByteArray& veri);
};
struct DavetYaniti {
    MotorHatasi hata;
    QString cid, anahtar;
    static DavetYaniti coz(const QByteArray& veri);
};
struct BosYanit {
    MotorHatasi hata;
    static BosYanit coz(const QByteArray& veri);
};

}  // namespace kelam::anytype
