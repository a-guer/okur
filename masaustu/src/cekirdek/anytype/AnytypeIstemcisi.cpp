#include "cekirdek/anytype/AnytypeIstemcisi.h"

#include "cekirdek/Surum.h"
#include "cekirdek/anytype/GrpcWeb.h"
#include "cekirdek/anytype/JsonApi.h"

#include <QDir>
#include <QRegularExpression>
#include <QEventLoop>
#include <QNetworkReply>
#include <QScopeGuard>
#include <QTimer>
#include <QUuid>

#include <algorithm>

namespace kelam::anytype {

using namespace Qt::StringLiterals;

namespace {
const QString kYerelAdres = u"127.0.0.1:0"_s;
const QString kUygulamaAdi = u"Okur"_s;
}  // namespace

namespace {
// Çağrı süresince m_mesgul'u tutar; zaten tutuluysa `aldi` false'tur (yeniden giriş).
struct MesgulKilidi {
    explicit MesgulKilidi(bool& bayrak) : m_bayrak(bayrak), aldi(!bayrak)
    {
        if (aldi) m_bayrak = true;
    }
    ~MesgulKilidi()
    {
        if (aldi) m_bayrak = false;
    }
    MesgulKilidi(const MesgulKilidi&) = delete;
    MesgulKilidi& operator=(const MesgulKilidi&) = delete;
    bool& m_bayrak;
    const bool aldi;
};

const QString kMesgulHatasi = u"Anytype istemcisi meşgul: yeniden girişe izin yok (çağrı sürerken ikinci çağrı)"_s;

const QString kHesapDurdur = u"AccountStop"_s;
const QString kKapaliHatasi = u"istek gönderilmedi: Anytype kurulumu bilgisayardaki Okur hesabının değil"_s;
const QString kKesildiHatasi = u"istek gönderilmedi: kurulum bırakıldı"_s;
// AccountCreate'in hesabı ağa çıkarmadan döndürdüğü kodlar (commands.proto; Android OLUSMADI_KODLARI ile aynı): BAD_INPUT,
// FAILED_TO_STOP_RUNNING_NODE, FAILED_TO_WRITE_CONFIG, FAILED_TO_CREATE_LOCAL_REPO, ANOTHER_ANYTYPE_PROCESS_IS_RUNNING.
constexpr int kOlusmadiKodlari[] = {2, 104, 105, 106, 108};
constexpr int kDurdurmaSinirMs = 5000;   // AccountStop ve motor durdurma için ayrı ayrı
}  // namespace

AnytypeIstemcisi::AnytypeIstemcisi(QObject* ebeveyn) : QObject(ebeveyn), m_motor(this)
{
    // Motor oturum sırasında kendiliğinden çıkarsa durum eskimesin: sıfırla ve bildir.
    connect(&m_motor, &MotorSureci::beklenmedikCikis, this, [this](int kod) {
        durumuSifirla();
        emit motorDustu(kod);
    });
}

AnytypeIstemcisi::~AnytypeIstemcisi() { kapatIc(); }

bool AnytypeIstemcisi::motorHatasi(const MotorHatasi& h, const QString& yontem, QString* hata)
{
    if (!h.var()) return false;
    if (hata) {
        *hata = h.kod == BOZUK_YANIT ? u"%1: bozuk yanıt"_s.arg(yontem)
                                     : u"%1: motor hatası %2: %3"_s.arg(yontem).arg(h.kod).arg(h.aciklama);
    }
    return true;
}

void AnytypeIstemcisi::bekle(int ms)
{
    QEventLoop d;
    QTimer::singleShot(ms, &d, &QEventLoop::quit);
    d.exec();
}

bool AnytypeIstemcisi::istekAcik(QString* hata) const
{
    if (m_kesildi) {
        if (hata) *hata = kKesildiHatasi;
        return false;
    }
    if (!m_istekKapisi || m_istekKapisi()) return true;
    if (hata) *hata = kKapaliHatasi;
    return false;
}

QByteArray AnytypeIstemcisi::cagir(
    const QString& yontem, const QByteArray& istek, bool onyukleme, QString* hata, int zamanAsimiMs)
{
    if (yontem != kHesapDurdur && !istekAcik(hata)) return {};
    GrpcWeb::UstVeri ust;
    if (onyukleme) ust.append({"local-api-secret", m_motor.gizli()});
    if (!m_token.isEmpty()) ust.append({"token", m_token});
    GrpcWeb g(&m_ag, m_motor.grpcWebAdresi());
    QString ghata;
    const QByteArray y = g.cagir(yontem, istek, ust, &ghata, zamanAsimiMs);
    if (!ghata.isEmpty()) {
        if (hata) *hata = u"%1: %2"_s.arg(yontem, ghata);
        return {};
    }
    return y;
}

bool AnytypeIstemcisi::baslat(const MotorSureci::Ayar& ayar, QString* hata)
{
    MesgulKilidi kilit(m_mesgul);
    if (!kilit.aldi) {
        if (hata) *hata = kMesgulHatasi;
        return false;
    }
    m_ayar = ayar;
    QDir().mkpath(hesapKoku());
    if (!m_motor.baslat(ayar, hata)) return false;
    QString h;
    const QByteArray y = cagir(u"InitialSetParameters"_s,
        initialSetParameters(kUygulamaAdi, kelam::surum(), ayar.calismaDizini), true, &h);
    if (!h.isEmpty()) {
        if (hata) *hata = h;
        m_motor.durdur();
        return false;
    }
    if (motorHatasi(BosYanit::coz(y).hata, u"InitialSetParameters"_s, hata)) {
        m_motor.durdur();
        return false;
    }
    return true;
}

QString AnytypeIstemcisi::motorSurumu(QString* hata)
{
    MesgulKilidi kilit(m_mesgul);
    if (!kilit.aldi) {
        if (hata) *hata = kMesgulHatasi;
        return {};
    }
    QString h;
    const QByteArray y = cagir(u"AppGetVersion"_s, appGetVersion(), false, &h);
    if (!h.isEmpty()) {
        if (hata) *hata = h;
        return {};
    }
    const SurumYaniti s = SurumYaniti::coz(y);
    if (motorHatasi(s.hata, u"AppGetVersion"_s, hata)) return {};
    return s.surum;
}

void AnytypeIstemcisi::durumuSifirla()
{
    m_hesapAcik = false;
    m_token.clear();
    m_apiAnahtari.clear();
    m_jsonApi.clear();
}

void AnytypeIstemcisi::geriAl()
{
    if (m_hesapAcik && m_motor.calisiyor()) {
        QString yoksay;
        cagir(kHesapDurdur, accountStop(false), false, &yoksay, kDurdurmaSinirMs);
    }
    durumuSifirla();
}

bool AnytypeIstemcisi::anahtarGecerliMi()
{
    // Tek ucuz, belgelenmiş çağrı: GET /v2/spaces?limit=1 (APIV2 C10: sayfalama; geçersiz anahtar 401).
    QString yoksay;
    return jsonCagir("GET", u"/v2/spaces"_s, {{u"limit"_s, u"1"_s}}, std::nullopt, {}, &yoksay).has_value();
}

std::optional<Oturum> AnytypeIstemcisi::jsonApiVeAnahtar(HesapYaniti hesap, const QString& mevcutAnahtar, QString* hata)
{
    QString h;
    if (m_jsonApiAdiminiBozdur) {
        m_jsonApiAdiminiBozdur = false;
        if (hata) *hata = u"JSON API adımı bozduruldu (sınama)"_s;
        return std::nullopt;
    }
    QByteArray y = cagir(u"AccountChangeJsonApiAddr"_s, accountChangeJsonApiAddr(kYerelAdres), false, &h);
    if (!h.isEmpty()) {
        if (hata) *hata = h;
        return std::nullopt;
    }
    const JsonApiDurumu d = JsonApiDurumu::coz(y);
    if (motorHatasi(d.hata, u"AccountChangeJsonApiAddr"_s, hata)) return std::nullopt;
    if (!d.basarili || d.adres.isEmpty() || d.adres.endsWith(u":0"_s)) {
        // Bağlanma hatası sessizce geçmesin (motor Account{Create|Select}'i yine de başarılı döndürür).
        if (hata) *hata = u"JSON API dinlemeye başlamadı: %1"_s.arg(d.aciklama.isEmpty() ? u"adres alınamadı"_s : d.aciklama);
        return std::nullopt;
    }
    Oturum o;
    o.hesapId = hesap.hesapId;
    o.ilkAlanId = hesap.ilkAlanId;
    o.agId = hesap.agId;
    o.jsonApi = QUrl(u"http://"_s + d.adres);
    m_jsonApi = o.jsonApi;

    if (!mevcutAnahtar.isEmpty()) {
        m_apiAnahtari = mevcutAnahtar.toUtf8();
        if (anahtarGecerliMi()) return o;   // saklı anahtar geçerli: yeni uygulama bağlantısı üretilmez
        m_apiAnahtari.clear();
    }
    y = cagir(u"AccountLocalLinkCreateApp"_s, accountLocalLinkCreateApp(kUygulamaAdi), false, &h);
    ++m_uygulamaBaglantisiSayisi;
    if (!h.isEmpty()) {
        if (hata) *hata = h;
        return std::nullopt;
    }
    const UygulamaAnahtari a = UygulamaAnahtari::coz(y);
    if (motorHatasi(a.hata, u"AccountLocalLinkCreateApp"_s, hata)) return std::nullopt;
    if (a.anahtar.isEmpty()) {
        if (hata) *hata = u"AccountLocalLinkCreateApp: API anahtarı boş"_s;
        return std::nullopt;
    }
    m_apiAnahtari = a.anahtar.toUtf8();
    return o;
}

std::optional<Oturum> AnytypeIstemcisi::hesapOlustur(
    const QString& ad, AgKipi kip, QString* ifade, QString* hata, int olusturmaSinirMs)
{
    MesgulKilidi kilit(m_mesgul);
    if (!kilit.aldi) {
        if (hata) *hata = kMesgulHatasi;
        return std::nullopt;
    }
    if (m_hesapAcik) {
        if (hata) *hata = u"Bir hesap zaten açık"_s;
        return std::nullopt;
    }
    m_aciliyor = true;
    const auto acilis = qScopeGuard([this] { m_aciliyor = m_kesildi = false; });
    // Her hata yolunda: açık hesabı durdur (bounded), belirteç/anahtarı sil → yeniden denenebilir.
    auto basarisiz = [&]() {
        geriAl();
        return std::optional<Oturum>();
    };
    QString h;
    QByteArray y = cagir(u"WalletCreate"_s, walletCreate(hesapKoku()), true, &h);
    if (!h.isEmpty()) {
        if (hata) *hata = h;
        return basarisiz();
    }
    const WalletCreateYaniti w = WalletCreateYaniti::coz(y);
    if (motorHatasi(w.hata, u"WalletCreate"_s, hata)) return basarisiz();
    if (w.ifade.isEmpty()) {
        if (hata) *hata = u"WalletCreate: ifade boş"_s;
        return basarisiz();
    }
    y = cagir(u"WalletCreateSession"_s, walletCreateSession(w.ifade), true, &h);
    if (!h.isEmpty()) {
        if (hata) *hata = h;
        return basarisiz();
    }
    const OturumYaniti s = OturumYaniti::coz(y);
    if (motorHatasi(s.hata, u"WalletCreateSession"_s, hata)) return basarisiz();
    if (s.token.isEmpty() || s.hesapId.isEmpty()) {
        if (hata) *hata = u"WalletCreateSession: token ya da hesap kimliği boş"_s;
        return basarisiz();
    }
    m_token = s.token.toUtf8();

    if (!istekAcik(hata)) return basarisiz();
    if (ifade) *ifade = w.ifade;
    y = cagir(u"AccountCreate"_s, accountCreate(ad, kip, kYerelAdres), true, &h, olusturmaSinirMs);
    if (!h.isEmpty()) {
        if (hata) *hata = h;
        return basarisiz();
    }
    const HesapYaniti hs = HesapYaniti::coz(y);
    if (motorHatasi(hs.hata, u"AccountCreate"_s, hata)) {
        if (ifade && std::ranges::find(kOlusmadiKodlari, hs.hata.kod) != std::end(kOlusmadiKodlari)) ifade->clear();
        return basarisiz();
    }
    if (hs.hesapId.isEmpty()) {
        if (hata) *hata = u"AccountCreate: hesap kimliği boş"_s;
        return basarisiz();
    }
    m_hesapAcik = true;
    const auto o = jsonApiVeAnahtar(hs, QString(), hata);
    if (!o) return basarisiz();
    return o;
}

std::optional<Oturum> AnytypeIstemcisi::hesabaGir(
    const QString& ifade, AgKipi kip, QString* hata, const QString& mevcutAnahtar, const QString& anahtarHesabi,
    int acilisSinirMs)
{
    MesgulKilidi kilit(m_mesgul);
    if (!kilit.aldi) {
        if (hata) *hata = kMesgulHatasi;
        return std::nullopt;
    }
    if (m_hesapAcik) {
        if (hata) *hata = u"Bir hesap zaten açık"_s;
        return std::nullopt;
    }
    m_aciliyor = true;
    const auto acilis = qScopeGuard([this] { m_aciliyor = m_kesildi = false; });
    auto basarisiz = [&]() {
        geriAl();
        return std::optional<Oturum>();
    };
    QString h;
    QByteArray y = cagir(u"WalletRecover"_s, walletRecover(hesapKoku(), ifade), true, &h);
    if (!h.isEmpty()) {
        if (hata) *hata = h;
        return basarisiz();
    }
    if (motorHatasi(BosYanit::coz(y).hata, u"WalletRecover"_s, hata)) return basarisiz();

    y = cagir(u"WalletCreateSession"_s, walletCreateSession(ifade), true, &h);
    if (!h.isEmpty()) {
        if (hata) *hata = h;
        return basarisiz();
    }
    const OturumYaniti s = OturumYaniti::coz(y);
    if (motorHatasi(s.hata, u"WalletCreateSession"_s, hata)) return basarisiz();
    if (s.token.isEmpty() || s.hesapId.isEmpty()) {
        if (hata) *hata = u"WalletCreateSession: token ya da hesap kimliği boş"_s;
        return basarisiz();
    }
    m_token = s.token.toUtf8();

    // networkMode kalıcı değil: her seçişte açıkça verilir.
    y = cagir(u"AccountSelect"_s, accountSelect(s.hesapId, hesapKoku(), kip, kYerelAdres), true, &h, acilisSinirMs);
    if (!h.isEmpty()) {
        if (hata) *hata = h;
        return basarisiz();
    }
    HesapYaniti hs = HesapYaniti::coz(y);
    if (motorHatasi(hs.hata, u"AccountSelect"_s, hata)) return basarisiz();
    if (hs.hesapId.isEmpty()) hs.hesapId = s.hesapId;
    m_hesapAcik = true;
    // Saklı anahtar yalnız kendi hesabında denenir (başka hesabın anahtarı motorda geçerli olsa da o hesabındır).
    const bool anahtarBuHesabin = !anahtarHesabi.isEmpty() && anahtarHesabi == hs.hesapId;
    const auto o = jsonApiVeAnahtar(hs, anahtarBuHesabin ? mevcutAnahtar : QString(), hata);
    if (!o) return basarisiz();
    return o;
}

QString AnytypeIstemcisi::davetBaglantisi(const QString& alanId, QString* hata)
{
    MesgulKilidi kilit(m_mesgul);
    if (!kilit.aldi) {
        if (hata) *hata = kMesgulHatasi;
        return {};
    }
    QString h;
    QByteArray y = cagir(u"SpaceMakeShareable"_s, spaceMakeShareable(alanId), false, &h);
    if (!h.isEmpty()) {
        if (hata) *hata = h;
        return {};
    }
    if (motorHatasi(BosYanit::coz(y).hata, u"SpaceMakeShareable"_s, hata)) return {};
    y = cagir(u"SpaceInviteGenerate"_s, spaceInviteGenerate(alanId), false, &h);
    if (!h.isEmpty()) {
        if (hata) *hata = h;
        return {};
    }
    const DavetYaniti d = DavetYaniti::coz(y);
    if (motorHatasi(d.hata, u"SpaceInviteGenerate"_s, hata)) return {};
    if (d.cid.isEmpty() || d.anahtar.isEmpty()) {
        if (hata) *hata = u"SpaceInviteGenerate: davet boş"_s;
        return {};
    }
    return u"https://invite.any.coop/%1#%2"_s.arg(d.cid, d.anahtar);
}

void AnytypeIstemcisi::acilisiKes()
{
    if (!m_aciliyor) return;
    m_kesildi = true;
    for (QNetworkReply* y : m_ag.findChildren<QNetworkReply*>()) y->abort();
}

void AnytypeIstemcisi::kapat()
{
    if (m_mesgul) return;   // başka bir çağrı sürüyor: yeniden giriş yok
    MesgulKilidi kilit(m_mesgul);
    kapatIc();
}

void AnytypeIstemcisi::kapatIc()
{
    // Toplam ≤ 10 sn: AccountStop ≤ 5 sn, motor durdurma ≤ 5 sn (sonra öldürülür).
    geriAl();
    m_motor.durdur(kDurdurmaSinirMs);
}

namespace {
constexpr int kEnFazlaIslem = 512;
constexpr int kBlokBasinaIslem = 256;       // bir insert_blocks işlemindeki en çok blok (APIV2 batch bounds)
constexpr int kPatchBasinaBlok = 1024;      // motorun 2^20 blok-çizim iş sınırının altında kalmak için
constexpr int kYamalaEnFazlaDeneme = 5;
constexpr int kSayfaBoyu = 100;
const QString kGeciciHata = u"sync tree is closed"_s;

QString yolSeg(const QString& s) { return QString::fromLatin1(QUrl::toPercentEncoding(s)); }
QString alanYolu(const QString& alan) { return u"/v2/spaces/"_s + yolSeg(alan); }
}  // namespace

std::optional<QJsonObject> AnytypeIstemcisi::jsonCagir(const QByteArray& yontem, const QString& yol,
    const QList<std::pair<QString, QString>>& sorgu, const std::optional<QJsonObject>& govde,
    const QList<std::pair<QByteArray, QByteArray>>& ust, QString* hata)
{
    if (m_jsonApi.isEmpty() || m_apiAnahtari.isEmpty()) {
        if (hata) *hata = u"JSON API: açık hesap yok"_s;
        return std::nullopt;
    }
    if (!istekAcik(hata)) return std::nullopt;
    if (yontem != "GET" && !yol.endsWith(u"/search")) ++m_yazimIstegiSayisi;
    JsonApi api(&m_ag, m_jsonApi, m_apiAnahtari);
    auto y = api.cagir(yontem, yol, sorgu, govde, ust, hata);
    if (y && y->value(u"data"_s).isArray() && alanYukleniyor(*y)) {
        if (hata) *hata = u"JSON API %1 %2: alan yükleniyor (space_loading)"_s.arg(QString::fromLatin1(yontem), yol);
        return std::nullopt;
    }
    return y;
}

std::optional<QJsonObject> AnytypeIstemcisi::istek(const QByteArray& yontem, const QString& yol,
    const std::optional<QJsonObject>& govde, QString* hata, const QList<std::pair<QString, QString>>& sorgu,
    const QList<std::pair<QByteArray, QByteArray>>& ust)
{
    MesgulKilidi kilit(m_mesgul);
    if (!kilit.aldi) {
        if (hata) *hata = kMesgulHatasi;
        return std::nullopt;
    }
    return jsonCagir(yontem, yol, sorgu, govde, ust, hata);
}

QString AnytypeIstemcisi::alanOlustur(const QString& ad, QString* hata)
{
    MesgulKilidi kilit(m_mesgul);
    if (!kilit.aldi) {
        if (hata) *hata = kMesgulHatasi;
        return {};
    }
    const auto y = jsonCagir("POST", u"/v2/spaces"_s, {{u"ids"_s, u"full"_s}}, QJsonObject{{u"name"_s, ad}},
        {{"Idempotency-Key", QUuid::createUuid().toByteArray(QUuid::WithoutBraces)}}, hata);
    if (!y) return {};
    const QString id = y->value(u"id"_s).toString();
    if (id.isEmpty() && hata) *hata = u"alanOlustur: yanıtta id yok"_s;
    return id;
}

QString AnytypeIstemcisi::ozellikOlustur(const QString& alan, const QJsonObject& tanim, QString* hata)
{
    MesgulKilidi kilit(m_mesgul);
    if (!kilit.aldi) {
        if (hata) *hata = kMesgulHatasi;
        return {};
    }
    const auto y = jsonCagir("POST", alanYolu(alan) + u"/properties"_s, {}, tanim, {}, hata);
    if (!y) return {};
    const QString id = y->value(u"id"_s).toString();
    if (id.isEmpty() && hata) *hata = u"ozellikOlustur: yanıtta id yok"_s;
    return id;
}

QString AnytypeIstemcisi::turOlustur(const QString& alan, const QJsonObject& tanim, QString* hata)
{
    MesgulKilidi kilit(m_mesgul);
    if (!kilit.aldi) {
        if (hata) *hata = kMesgulHatasi;
        return {};
    }
    const auto y = jsonCagir("POST", alanYolu(alan) + u"/types"_s, {}, tanim, {}, hata);
    if (!y) return {};
    const QString id = y->value(u"id"_s).toString();
    if (id.isEmpty() && hata) *hata = u"turOlustur: yanıtta id yok"_s;
    return id;
}

bool AnytypeIstemcisi::tureOzellikEkle(const QString& alan, const QString& tur, const QString& ozellik, const QString& bolum,
    QString* hata)
{
    MesgulKilidi kilit(m_mesgul);
    if (!kilit.aldi) {
        if (hata) *hata = kMesgulHatasi;
        return false;
    }
    QJsonObject op{{u"op"_s, u"add_property"_s}, {u"property"_s, ozellik}};
    if (!bolum.isEmpty()) op[u"section"_s] = bolum;
    return jsonCagir("PATCH", alanYolu(alan) + u"/types/"_s + yolSeg(tur), {}, QJsonObject{{u"ops"_s, QJsonArray{op}}}, {}, hata)
        .has_value();
}

QString AnytypeIstemcisi::nesneOlustur(
    const QString& alan, const QJsonObject& belge, const QString& tekrarAnahtari, QString* hata)
{
    MesgulKilidi kilit(m_mesgul);
    if (!kilit.aldi) {
        if (hata) *hata = kMesgulHatasi;
        return {};
    }
    QJsonObject b = belge;
    b.insert(u"template"_s, u"none"_s);
    QList<std::pair<QByteArray, QByteArray>> ust;
    if (!tekrarAnahtari.isEmpty()) ust.append({"Idempotency-Key", tekrarAnahtari.toUtf8()});
    const auto y = jsonCagir("POST", alanYolu(alan) + u"/objects"_s, {{u"ids"_s, u"full"_s}}, b, ust, hata);
    if (!y) return {};
    const QString id = y->value(u"id"_s).toString();
    if (id.isEmpty() && hata) *hata = u"nesneOlustur: yanıtta id yok"_s;
    return id;
}

std::optional<QJsonObject> AnytypeIstemcisi::nesneOku(const QString& alan, const QString& nesne, QString* hata)
{
    MesgulKilidi kilit(m_mesgul);
    if (!kilit.aldi) {
        if (hata) *hata = kMesgulHatasi;
        return std::nullopt;
    }
    return jsonCagir("GET", alanYolu(alan) + u"/objects/"_s + yolSeg(nesne), {{u"ids"_s, u"full"_s}}, std::nullopt,
        {}, hata);
}

std::optional<QJsonObject> AnytypeIstemcisi::yamalaIc(const QString& alan, const QString& nesne,
    const QJsonArray& islemler, QString* hata, const QString& etag)
{
    if (islemler.size() > kEnFazlaIslem) {
        if (hata)
            *hata = u"yamala: en çok %1 işlem gönderilebilir (%2 verildi)"_s.arg(kEnFazlaIslem).arg(islemler.size());
        return std::nullopt;
    }
    for (int deneme = 0;; ++deneme) {
        QString h;
        auto y = jsonCagir("PATCH", alanYolu(alan) + u"/objects/"_s + yolSeg(nesne), {{u"ids"_s, u"full"_s}},
            QJsonObject{{u"ops"_s, islemler}}, etag.isEmpty() ? UstVeri{} : UstVeri{{"If-Match", etag.toUtf8()}}, &h);
        if (y) return y;
        // Yalnız geçici "sync tree is closed": motor değişikliği uygulamamıştır, kısa beklemeyle tekrar denenir.
        if (deneme + 1 >= kYamalaEnFazlaDeneme || !h.contains(kGeciciHata)) {
            if (hata) *hata = h;
            return std::nullopt;
        }
        bekle(m_yenidenDenemeTabaniMs << deneme);   // 0,5 / 1 / 2 / 4 sn
    }
}

std::optional<QJsonObject> AnytypeIstemcisi::yamala(const QString& alan, const QString& nesne,
    const QJsonArray& islemler, QString* hata, const QString& etag)
{
    MesgulKilidi kilit(m_mesgul);
    if (!kilit.aldi) {
        if (hata) *hata = kMesgulHatasi;
        return std::nullopt;
    }
    return yamalaIc(alan, nesne, islemler, hata, etag);
}

bool AnytypeIstemcisi::bloklariEkle(const QString& alan, const QString& nesne, const QString& iceriBlok,
    const QJsonArray& bloklar, QStringList* olusanKimlikler, QString* hata)
{
    QJsonObject capa{{u"position"_s, u"last"_s}};
    if (!iceriBlok.isEmpty()) capa.insert(u"inside"_s, iceriBlok);
    return bloklariKonumaEkle(alan, nesne, capa, bloklar, olusanKimlikler, hata);
}

bool AnytypeIstemcisi::bloklariKonumaEkle(const QString& alan, const QString& nesne, const QJsonObject& capa,
    const QJsonArray& bloklar, QStringList* olusanKimlikler, QString* hata)
{
    MesgulKilidi kilit(m_mesgul);
    if (!kilit.aldi) {
        if (hata) *hata = kMesgulHatasi;
        return false;
    }
    if (olusanKimlikler) olusanKimlikler->clear();
    // Parçalar (≤256 blok); "after" ve "first" hedefinde her parça çapanın hemen yanına düştüğü için sondan başa.
    QList<QJsonArray> parcalar;
    for (qsizetype bas = 0; bas < bloklar.size(); bas += kBlokBasinaIslem) {
        QJsonArray parca;
        for (qsizetype k = bas; k < qMin<qsizetype>(bas + kBlokBasinaIslem, bloklar.size()); ++k) {
            QJsonObject b = bloklar[k].toObject();
            b.remove(u"indent"_s);   // yük bloklarında `indent` yasak; girinti `relative_indent` ile (0 = en üst düzey)
            parca.append(b);
        }
        parcalar << parca;
    }
    const bool ters = capa.contains(u"after"_s) || capa.value(u"position"_s).toString() == u"first"_s;
    QList<QStringList> parcaKimlikleri(parcalar.size());
    QJsonArray islemler;
    QList<int> islemParcasi;   // işlem → parça
    int patchBlok = 0;
    auto gonder = [&]() {
        if (islemler.isEmpty()) return true;
        const auto y = yamalaIc(alan, nesne, islemler, hata);
        if (!y) return false;
        const QJsonObject olusan = y->value(u"created_blocks"_s).toObject();
        for (int i = 0; i < islemParcasi.size(); ++i) {
            const int p = islemParcasi[i];
            for (int j = 0; j < parcalar[p].size(); ++j) {
                const QString id = olusan.value(u"ops[%1].blocks[%2]"_s.arg(i).arg(j)).toString();
                if (id.isEmpty()) {
                    if (hata) *hata = u"bloklariEkle: yanıtta ops[%1].blocks[%2] kimliği yok"_s.arg(i).arg(j);
                    return false;
                }
                parcaKimlikleri[p].append(id);
            }
        }
        islemler = QJsonArray();
        islemParcasi.clear();
        patchBlok = 0;
        return true;
    };
    for (qsizetype n = 0; n < parcalar.size(); ++n) {
        const int p = int(ters ? parcalar.size() - 1 - n : n);
        QJsonObject islem = capa;
        islem.insert(u"op"_s, u"insert_blocks"_s);
        islem.insert(u"blocks"_s, parcalar[p]);
        islemler.append(islem);
        islemParcasi.append(p);
        patchBlok += int(parcalar[p].size());
        if (islemler.size() >= kEnFazlaIslem || patchBlok >= kPatchBasinaBlok) {
            if (!gonder()) {
                if (olusanKimlikler)
                    for (const QStringList& l : parcaKimlikleri) *olusanKimlikler << l;   // kesin oluşanlar
                return false;
            }
        }
    }
    const bool tamam = gonder();
    if (olusanKimlikler)
        for (const QStringList& l : parcaKimlikleri) *olusanKimlikler << l;
    return tamam;
}

bool AnytypeIstemcisi::uygulanmadigiKesin(const QString& hata)
{
    static const QRegularExpression dortYuz(uR"(: HTTP 4\d\d\b)"_s);
    return hata.startsWith(kMesgulHatasi) || hata.startsWith(kKapaliHatasi) || hata.startsWith(u"JSON API: açık hesap yok"_s) || dortYuz.match(hata).hasMatch();
}

bool AnytypeIstemcisi::alanYukleniyor(const QJsonObject& yanit)
{
    const QJsonValue u = yanit.value(u"warnings"_s);
    if (u.isUndefined() || u.isNull()) return false;
    if (!u.isArray()) return true;   // okunamayan uyarı
    const QJsonArray l = u.toArray();
    return std::any_of(l.cbegin(), l.cend(), [](const QJsonValue& v) { return v.toObject().value(u"path"_s).toString() == u"space_id"_s; });
}

bool AnytypeIstemcisi::yuklenmeHatasi(const QString& hata)
{
    return hata.contains(u"space_loading"_s) && !uygulanmadigiKesin(hata);
}

QString AnytypeIstemcisi::gunlukHatasi(const QString& hata)
{
    constexpr auto SECENEK = QRegularExpression::DotMatchesEverythingOption;
    static const QRegularExpression json(uR"(JSON API [A-Z]+ \S+: (?:HTTP (\d{3})\b)?.*$)"_s, SECENEK);
    static const QRegularExpression dinleme(uR"((JSON API dinlemeye başlamadı): .*$)"_s, SECENEK);
    static const QRegularExpression grpc(uR"((motor hatası -?\d+|grpc -?\d+): .*$)"_s, SECENEK);
    if (const auto m = json.match(hata); m.hasMatch())
        return hata.left(m.capturedStart()) + (m.hasCaptured(1) ? u"HTTP "_s + m.captured(1) : u"yanıt alınamadı"_s);
    for (const QRegularExpression& r : {dinleme, grpc})
        if (const auto m = r.match(hata); m.hasMatch())
            return hata.left(m.capturedStart()) + m.captured(1);
    return hata;
}

QJsonArray AnytypeIstemcisi::ara(const QString& alan, const QString& tur, const QString& suzgec, QString* hata,
    const QStringList& ozellikler)
{
    MesgulKilidi kilit(m_mesgul);
    if (!kilit.aldi) {
        if (hata) *hata = kMesgulHatasi;
        return {};
    }
    QJsonObject govde;
    if (!tur.isEmpty()) govde.insert(u"type"_s, tur);
    if (!suzgec.isEmpty()) govde.insert(u"filter"_s, suzgec);
    if (!ozellikler.isEmpty()) govde.insert(u"fields"_s, QJsonArray::fromStringList(ozellikler));
    QJsonArray hepsi;
    for (int konum = 0;;) {
        const auto y = jsonCagir("POST", alanYolu(alan) + u"/search"_s,
            {{u"offset"_s, QString::number(konum)}, {u"limit"_s, QString::number(kSayfaBoyu)}}, govde, {}, hata);
        if (!y) return {};
        const QJsonArray veri = y->value(u"data"_s).toArray();
        for (const QJsonValue& v : veri) hepsi.append(v);
        konum += veri.size();
        if (!y->value(u"has_more"_s).toBool() || veri.isEmpty()) break;
    }
    return hepsi;
}

}  // namespace kelam::anytype
