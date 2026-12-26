#include "cekirdek/anytype/MotorMesajlari.h"

namespace kelam::anytype {

namespace {

MotorHatasi hataOku(const ProtoOkuyucu& o, int alan) {
    if (!o.gecerli()) return {BOZUK_YANIT, QStringLiteral("bozuk yanıt")};
    const ProtoOkuyucu h = o.ic(alan);
    if (!h.gecerli()) return {BOZUK_YANIT, QStringLiteral("bozuk hata alanı")};
    return {static_cast<int>(h.varint(1).value_or(0)), h.metin(2)};
}

}  // namespace

// commands.proto:23 (Rpc.App.GetVersion.Request): boş
QByteArray appGetVersion() { return {}; }

// commands.proto:8291 (Rpc.Initial.SetParameters.Request): platform=1, version=2, workdir=3, doNotSendLogs=5,
// doNotSaveLogs=6, doNotSendTelemetry=7. Okur günlük/telemetri göndermez; günlüğü yerelde tutar (6 yazılmaz).
QByteArray initialSetParameters(const QString& platform, const QString& surum, const QString& calismaDizini) {
    ProtoYazici y;
    y.metin(1, platform);
    y.metin(2, surum);
    y.metin(3, calismaDizini);
    y.mantik(5, true);
    y.mantik(7, true);
    return y.bitir();
}

// commands.proto:695 (Rpc.Wallet.Create.Request): rootPath=1
QByteArray walletCreate(const QString& kok) {
    ProtoYazici y;
    y.metin(1, kok);
    return y.bitir();
}

// commands.proto:727 (Rpc.Wallet.Recover.Request): rootPath=1, mnemonic=2
QByteArray walletRecover(const QString& kok, const QString& ifade) {
    ProtoYazici y;
    y.metin(1, kok);
    y.metin(2, ifade);
    return y.bitir();
}

// commands.proto:780 (Rpc.Wallet.CreateSession.Request): oneof auth { mnemonic=1 }
QByteArray walletCreateSession(const QString& ifade) {
    ProtoYazici y;
    y.metin(1, ifade);
    return y.bitir();
}

// commands.proto:852 (Rpc.Account.Create.Request): name=1, networkMode=6, jsonApiListenAddr=9
QByteArray accountCreate(const QString& ad, AgKipi kip, const QString& jsonApiAdresi) {
    ProtoYazici y;
    y.metin(1, ad);
    y.varint(6, static_cast<quint64>(kip));
    y.metin(9, jsonApiAdresi);
    return y.bitir();
}

// commands.proto:1081 (Rpc.Account.Select.Request): id=1, rootPath=2, networkMode=4, jsonApiListenAddr=7
QByteArray accountSelect(const QString& id, const QString& kok, AgKipi kip, const QString& jsonApiAdresi) {
    ProtoYazici y;
    y.metin(1, id);
    y.metin(2, kok);
    y.varint(4, static_cast<quint64>(kip));
    y.metin(7, jsonApiAdresi);
    return y.bitir();
}

// commands.proto:1333 (Rpc.Account.ChangeJsonApiAddr.Request): listenAddr=1
QByteArray accountChangeJsonApiAddr(const QString& adres) {
    ProtoYazici y;
    y.metin(1, adres);
    return y.bitir();
}

// commands.proto:1543 (Rpc.Account.LocalLink.CreateApp.Request): app=1 (models.proto:731 AppInfo:
// appName=2, expireAt=6, scope=7 [JsonAPI=1], grant=9 -> models.proto:747 AppGrant: perm=2 [ReadWrite=1], allSpaces=3)
QByteArray accountLocalLinkCreateApp(const QString& uygulamaAdi) {
    ProtoYazici izin;
    izin.varint(2, 1);   // perm = ReadWrite
    izin.mantik(3, true);  // allSpaces
    ProtoYazici uygulama;
    uygulama.metin(2, uygulamaAdi);
    uygulama.varint(7, 1);  // scope = JsonAPI
    // expireAt (6) = 0: hiç dolmaz, yazılmaz
    uygulama.ic(9, izin);
    ProtoYazici y;
    y.ic(1, uygulama);
    return y.bitir();
}

// commands.proto:1140 (Rpc.Account.Stop.Request): removeData=1
QByteArray accountStop(bool veriyiSil) {
    ProtoYazici y;
    y.mantik(1, veriyiSil);
    return y.bitir();
}

// commands.proto:121 (Rpc.Space.MakeShareable.Request): spaceId=1
QByteArray spaceMakeShareable(const QString& alan) {
    ProtoYazici y;
    y.metin(1, alan);
    return y.bitir();
}

// commands.proto:177 (Rpc.Space.InviteGenerate.Request): spaceId=1, inviteType=2 [WithoutApprove=2],
// permissions=3 [Reader=0: yazılmaz]
QByteArray spaceInviteGenerate(const QString& alan) {
    ProtoYazici y;
    y.metin(1, alan);
    y.varint(2, 2);
    return y.bitir();
}

// commands.proto:703 (Rpc.Wallet.Create.Response): error=1, mnemonic=2
WalletCreateYaniti WalletCreateYaniti::coz(const QByteArray& veri) {
    const ProtoOkuyucu o(veri);
    return {hataOku(o, 1), o.metin(2)};
}

// commands.proto:789 (Rpc.Wallet.CreateSession.Response): error=1, token=2, accountId=4
OturumYaniti OturumYaniti::coz(const QByteArray& veri) {
    const ProtoOkuyucu o(veri);
    return {hataOku(o, 1), o.metin(2), o.metin(4)};
}

// Rpc.Account.Create.Response (commands.proto:873) ve Select.Response (:1101): error=1, account=2
// (models.proto:680 Account: id=1, info=6 -> models.proto:707 Info: accountSpaceId=9, networkId=106)
HesapYaniti HesapYaniti::coz(const QByteArray& veri) {
    const ProtoOkuyucu o(veri);
    const ProtoOkuyucu hesap = o.ic(2);
    const ProtoOkuyucu bilgi = hesap.ic(6);
    return {hataOku(o, 1), hesap.metin(1), bilgi.metin(9), bilgi.metin(106)};
}

// commands.proto:1336 (Rpc.Account.ChangeJsonApiAddr.Response): status=1 (events.proto:607 JsonApiStatus:
// success=1, listenAddr=2, error=3), error=2
JsonApiDurumu JsonApiDurumu::coz(const QByteArray& veri) {
    const ProtoOkuyucu o(veri);
    const ProtoOkuyucu durum = o.ic(1);
    return {hataOku(o, 2), durum.varint(1).value_or(0) != 0, durum.metin(2), durum.metin(3)};
}

// commands.proto:1547 (Rpc.Account.LocalLink.CreateApp.Response): error=1, appKey=2
UygulamaAnahtari UygulamaAnahtari::coz(const QByteArray& veri) {
    const ProtoOkuyucu o(veri);
    return {hataOku(o, 1), o.metin(2)};
}

// commands.proto:186 (Rpc.Space.InviteGenerate.Response): error=1, inviteCid=2, inviteFileKey=3
DavetYaniti DavetYaniti::coz(const QByteArray& veri) {
    const ProtoOkuyucu o(veri);
    return {hataOku(o, 1), o.metin(2), o.metin(3)};
}

// commands.proto:26-28 (Rpc.App.GetVersion.Response): error=1, version=2, details=3
SurumYaniti SurumYaniti::coz(const QByteArray& veri) {
    const ProtoOkuyucu o(veri);
    return {hataOku(o, 1), o.metin(2)};
}

// Yalnız `error` (alan 1) taşıyan yanıtlar: InitialSetParameters, WalletRecover, AccountStop, MakeShareable
BosYanit BosYanit::coz(const QByteArray& veri) { return {hataOku(ProtoOkuyucu(veri), 1)}; }

}  // namespace kelam::anytype
