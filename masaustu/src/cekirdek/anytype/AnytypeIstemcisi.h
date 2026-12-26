#pragma once

// Okur'un Anytype motoruyla konuştuğu tek kapı (tasarım §9.1): motoru başlatır, hesabı açar/yeniden açar,
// oturumu ve JSON API anahtarını tutar. Eşzamanlıdır (GrpcWeb iç olay döngüsü kullanır). Sırlar (ifade, token,
// API anahtarı, yerel sır) günlüğe/hata metnine yazılmaz.
//
// Yeniden girilmez; tek iş parçacığında, GUI dışında kullanılır.
// Bir çağrı iç olay döngüsünde beklerken aynı nesneye ikinci bir çağrı gelirse (örn. zamanlayıcı) ağa hiçbir
// şey yazılmaz, çağrı hemen hata ile döner (m_mesgul). İş parçacığı taşıması Aşama 1'in işidir.

#include "cekirdek/anytype/MotorMesajlari.h"
#include "cekirdek/anytype/MotorSureci.h"

#include <QByteArray>
#include <QJsonArray>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QUrl>

#include <memory>
#include <functional>
#include <optional>

namespace kelam::anytype {

struct Oturum {
    QString hesapId;
    QString ilkAlanId;
    QString agId;
    QUrl jsonApi;  // gerçek dinlenen adres, örn. http://127.0.0.1:41234
};

class AnytypeIstemcisi : public QObject {
    Q_OBJECT
public:
    explicit AnytypeIstemcisi(QObject* ebeveyn = nullptr);
    ~AnytypeIstemcisi() override;

    // Motoru başlatır ve InitialSetParameters gönderir (platform "Okur", sürüm Surum.h).
    bool baslat(const MotorSureci::Ayar& ayar, QString* hata);
    // Motorun sürümü (AppGetVersion).
    QString motorSurumu(QString* hata);

    // *ifade yalnız çağırana verilir; bu sınıf hiçbir yere yazmaz.
    // *ifade doluysa sonuç ne olursa olsun çağıran ifadeyi hemen SirDeposu'na yazmalı (hesap ağda oluşmuş olabilir); hesabın
    // oluşmadığı kesinse (AccountCreate gönderilmedi ya da motor hesabı ağa çıkarmadan reddetti) boş kalır.
    // Hata olursa hesap geri alınır (AccountStop, en çok 5 sn) ve durum sıfırlanır: aynı nesneyle yeniden denenebilir.
    std::optional<Oturum> hesapOlustur(const QString& ad, AgKipi kip, QString* ifade, QString* hata,
        int olusturmaSinirMs = 30000);
    // mevcutAnahtar yalnız motorun açtığı hesabın kimliği `anahtarHesabi` ise (anahtarın üretildiği hesap; çağıranın
    // sakladığı, ör. `anytype.hesap`) denenir: tek ucuz JSON API çağrısıyla (GET /v2/spaces?limit=1) doğrulanır ve geçerliyse
    // yeniden kullanılır. Hesap tutmuyorsa, anahtar yoksa ya da geçersizse LocalLinkCreateApp ile yenisi üretilir. Güncel
    // anahtarı apiAnahtari() verir. acilisSinirMs: AccountSelect'in sınırı (hesap bu bilgisayarda yoksa ağdan iner, dakikalar
    // sürebilir; ağda da yoksa motor hiç yanıt vermeyebilir). (İfade karşılaştırılmaz: anahtar zinciri yoksa ifade saklanmaz, P46.)
    std::optional<Oturum> hesabaGir(const QString& ifade, AgKipi kip, QString* hata, const QString& mevcutAnahtar = QString(),
        const QString& anahtarHesabi = QString(), int acilisSinirMs = 30000);
    // Süren hesapOlustur/hesabaGir'i keser: bekleyen istek hemen hatayla döner, yenisi gönderilmez. Bekleme olay döngüsünden
    // (aynı iş parçacığı) çağrılır; motor komutu sürdürüyor olabilir, çağıran kapat()'la durdurmalı. Başka çağrıya dokunmaz.
    void acilisiKes();

    // Çağıranın saklaması içindir (SirDeposu); bu sınıf yalnız bellekte tutar.
    QByteArray apiAnahtari() const { return m_apiAnahtari; }
    bool hesapAcik() const { return m_hesapAcik; }

    // https://invite.any.coop/<cid>#<anahtar>
    // Uygulamada çağrılmaz (yalnız araclar/anytype-deneme): alanı paylaşıma açar (alan ayarına yazar). Uygulamada kullanılırsa
    // yazma kapısından (AnytypeServisi::yazabilir) geçmeli (Görev 8b SINIF tablosu).
    QString davetBaglantisi(const QString& alanId, QString* hata);

    // --- JSON API v2 (eşzamanlı; hata → *hata dolar, boş döner). Bearer = apiAnahtari(). ---
    // POST /v2/spaces?ids=full (Idempotency-Key). Dönen id "<cid>.<anahtar>" biçimidir; saklanacak biçim budur.
    QString alanOlustur(const QString& ad, QString* hata);
    // POST /v2/spaces/{alan}/properties ({key,name,format}); anahtarı belli bir özellik için tek yol (tür
    // tanımındaki property_definitions yalnız ad ya da var olan `property` anahtarını kabul eder). Dönen: özellik kimliği.
    QString ozellikOlustur(const QString& alan, const QJsonObject& tanim, QString* hata);
    // POST /v2/spaces/{alan}/types. Dönen: tür kimliği.
    QString turOlustur(const QString& alan, const QJsonObject& tanim, QString* hata);
    // PATCH /v2/spaces/{alan}/types/{tür}, op kanalı: {"ops":[{"op":"add_property","property":…,"section":…}]}. Türün öbür
    // özelliklerine dokunmaz; özellik türde zaten varsa bir şey değişmez (heart v0.51.15'te denendi). Bütün gövdeyle
    // `property_definitions` göndermek türün özellik listesini DEĞİŞTİRİR: kullanılmaz (K4). `bolum`: "featured", "hidden", boş.
    bool tureOzellikEkle(const QString& alan, const QString& tur, const QString& ozellik, const QString& bolum, QString* hata);
    // POST /v2/spaces/{alan}/objects, belge biçimi, template:"none". tekrarAnahtari → Idempotency-Key
    // (aynı anahtar aynı nesneyi döndürür). Dönen: nesne kimliği.
    QString nesneOlustur(const QString& alan, const QJsonObject& belge, const QString& tekrarAnahtari, QString* hata);
    // GET …/objects/{nesne}?ids=full. Hatada nullopt.
    std::optional<QJsonObject> nesneOku(const QString& alan, const QString& nesne, QString* hata);
    // PATCH …/objects/{nesne} {"ops":[…]}; en çok 512 işlem (fazlası hata, bölünmez). Yanıt created_blocks içerir.
    // Hatada nullopt. Yalnız geçici "sync tree is closed" hatası sınırlı yeniden denenir (en çok 5 deneme; bekleme
    // 0,5/1/2/4 sn): motor bu hatada değişikliği uygulamamıştır.
    // etag (nesneOku ya da önceki yamala yanıtının "etag"i) doluysa If-Match: nesne arada değiştiyse 409, uygulanmaz.
    std::optional<QJsonObject> yamala(const QString& alan, const QString& nesne, const QJsonArray& islemler, QString* hata,
        const QString& etag = {});
    // `bloklar`ı (belge biçimi; `indent` yok sayılır, girinti için `relative_indent`) iceriBlok'un içine (boşsa belgenin
    // en üstüne, sona) ekler. Her insert_blocks işlemi ≤256 blok, her PATCH ≤512 işlem (ve ≤1024 blok: motorun iş
    // sınırı altında kalmak için) taşır. *olusanKimlikler verilirse eklenen blokların kimlikleri bloklar sırasıyla
    // doldurulur. Hatada false (kısmen yazılmış olabilir).
    bool bloklariEkle(const QString& alan, const QString& nesne, const QString& iceriBlok, const QJsonArray& bloklar,
        QStringList* olusanKimlikler, QString* hata);
    // Aynısı, konumla: `capa` insert_blocks'un hedefi ({"after": id} | {"before": id} | {"inside": id, "position":
    // "first"|"last"} | {"position": "first"|"last"}; boşsa belgenin sonu). 256'dan çok blokta sıra korunur ("after" ve
    // "first" hedefinde işlemler sondan başa gönderilir: her biri aynı çapanın hemen yanına düşer).
    bool bloklariKonumaEkle(const QString& alan, const QString& nesne, const QJsonObject& capa, const QJsonArray& bloklar,
        QStringList* olusanKimlikler, QString* hata);
    // Çağrının hatası, isteğin motorda HİÇ uygulanmadığını kesin gösteriyor mu: istemci meşguldü / hesap yok (istek
    // gönderilmedi) ya da motor 4xx ile reddetti (PATCH atomiktir). Zaman aşımı, bağlantı kopması, 5xx: belirsiz.
    static bool uygulanmadigiKesin(const QString& hata);
    // Yanıt, alan bu cihazda daha yüklenirken verildi: eksik ya da boş olabilir (heart LoadingSpaceWarnings). O uyarıyı `path`
    // tanıtır: motor başarılı yanıtta `space_id` yolunu yalnız onda kullanır, alan yüklenince de kaldırır. Böyle bir liste ya da
    // arama başarı sayılmaz (jsonCagir): çağıran aradığını "yok" sanıp ikinci kez açardı.
    static bool alanYukleniyor(const QJsonObject& yanit);
    // Hata bu yüzden mi (uyarılı liste ya da motorun 503 space_loading'i): beklenir, alan inince geçer.
    static bool yuklenmeHatasi(const QString& hata);
    // Hata metninin günlüğe yazılan biçimi (A3-23): JSON API hatasından yalnız HTTP kodu ("HTTP 400"; yanıt yoksa "yanıt
    // alınamadı"), gRPC hatasından yöntem ve kod. Adresteki alan/nesne kimlikleri ve motorun iletisi atılır; Okur'un kendi
    // metinleri aynen kalır.
    static QString gunlukHatasi(const QString& hata);
    // POST …/search; tür api anahtarı (boş = tüm türler), suzgec filter dizesi. Sayfaları toplar. Satır yalnız id, name,
    // type taşır; istenen özellikler (ozellikler: anahtarlar) satırın "properties"ine gelir.
    QJsonArray ara(const QString& alan, const QString& tur, const QString& suzgec, QString* hata,
        const QStringList& ozellikler = {});

    // Genel JSON API çağrısı (eşitleme durumu, koleksiyon oluşturma gibi sarmalayıcısı olmayan uçlar için).
    // `yol` /v2/… biçiminde, kodlanmış olarak verilir; hata → *hata dolar, nullopt döner. `ust`: ek başlıklar (ör.
    // Idempotency-Key).
    std::optional<QJsonObject> istek(const QByteArray& yontem, const QString& yol,
        const std::optional<QJsonObject>& govde, QString* hata,
        const QList<std::pair<QString, QString>>& sorgu = {}, const QList<std::pair<QByteArray, QByteArray>>& ust = {});

    // AccountStop(false) (en çok 5 sn) + motor durdur (en çok 5 sn, sonra öldürülür): toplam ≤ 10 sn.
    // Başka bir çağrı sürerken (yeniden giriş) hiçbir şey yapmaz.
    void kapat();

    // --- Yalnız sınama için ---
    // JSON API işlemlerini motorsuz bir sahte sunucuya bağlar.
    void jsonApiBagla(const QUrl& taban, const QByteArray& anahtar)
    {
        m_jsonApi = taban;
        m_apiAnahtari = anahtar;
    }
    // kapat()'ı motorsuz sınamak için hesabı açık sayar.
    void hesapAcikIsaretle(bool acik) { m_hesapAcik = acik; }
    // Bir sonraki JSON API / anahtar adımını (hesap Create/Select'ten sonra) hataya zorlar; bir kez geçerli.
    void sonrakiJsonApiAdiminiBozdur() { m_jsonApiAdiminiBozdur = true; }
    // AccountLocalLinkCreateApp'in bu nesnede kaç kez çağrıldığı.
    int uygulamaBaglantisiSayisi() const { return m_uygulamaBaglantisiSayisi; }
    // Bu nesnenin JSON API'ye gönderdiği yazım istekleri (GET ve arama dışındakiler): "0 işlem" ölçüsü.
    int yazimIstegiSayisi() const { return m_yazimIstegiSayisi; }
    // "sync tree is closed" yeniden deneme beklemesinin tabanı (varsayılan 500 ms).
    void yenidenDenemeTabaniAyarla(int ms) { m_yenidenDenemeTabaniMs = ms; }

    MotorSureci* surec() { return &m_motor; }

    // Her istekten hemen önce sorulur (motor ve JSON API; hesabı kapatan AccountStop dışında): false → istek gönderilmez,
    // hata "istek gönderilmedi" (uygulanmadigiKesin). AnytypeServisi: bilgisayardaki Okur hesabı hâlâ bu kurulumun sahibi mi;
    // hesap bir işin ortasında değişirse işin sonraki yazımı da çıkmaz.
    void istekKapisiAyarla(std::function<bool()> kapi) { m_istekKapisi = std::move(kapi); }

signals:
    // Motor bir hesap oturumu sırasında beklenmedik biçimde çıktı. Durum sıfırlandı (hesap kapalı, belirteç ve anahtar
    // silindi); yeniden baslat() + hesabaGir() gerekir.
    void motorDustu(int kod);

private:
    using UstVeri = QList<std::pair<QByteArray, QByteArray>>;
    // Tek çağrı. Motor hata kodu ya da taşıma hatası → *hata dolar, boş döner.
    QByteArray cagir(const QString& yontem, const QByteArray& istek, bool onyukleme, QString* hata,
        int zamanAsimiMs = 30000);
    static bool motorHatasi(const MotorHatasi& h, const QString& yontem, QString* hata);
    std::optional<Oturum> jsonApiVeAnahtar(HesapYaniti hesap, const QString& mevcutAnahtar, QString* hata);
    // Oturum kurulumu yarıda kalınca: açık hesabı durdurur (en çok 5 sn), belirteç/anahtar/adresi siler.
    void geriAl();
    void durumuSifirla();
    bool anahtarGecerliMi();
    std::optional<QJsonObject> yamalaIc(const QString& alan, const QString& nesne, const QJsonArray& islemler,
        QString* hata, const QString& etag = {});
    void kapatIc();
    static void bekle(int ms);
    QString hesapKoku() const { return m_ayar.calismaDizini + QStringLiteral("/hesaplar"); }

    std::optional<QJsonObject> jsonCagir(const QByteArray& yontem, const QString& yol,
        const QList<std::pair<QString, QString>>& sorgu, const std::optional<QJsonObject>& govde,
        const QList<std::pair<QByteArray, QByteArray>>& ust, QString* hata);

    bool istekAcik(QString* hata) const;

    std::function<bool()> m_istekKapisi;
    MotorSureci m_motor;
    QUrl m_jsonApi;
    QNetworkAccessManager m_ag;
    MotorSureci::Ayar m_ayar;
    QByteArray m_token;
    QByteArray m_apiAnahtari;
    bool m_hesapAcik = false;
    bool m_aciliyor = false, m_kesildi = false;   // acilisiKes
    bool m_mesgul = false;   // bir çağrı iç olay döngüsünde: yeniden girişe izin yok
    bool m_jsonApiAdiminiBozdur = false;
    int m_uygulamaBaglantisiSayisi = 0;
    int m_yazimIstegiSayisi = 0;
    int m_yenidenDenemeTabaniMs = 500;
};

}  // namespace kelam::anytype
