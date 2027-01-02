#include "cekirdek/anytype/NotEsitleyici.h"

#include "cekirdek/anytype/AnyBlockCevirici.h"
#include "cekirdek/anytype/AnytypeIstemcisi.h"
#include "cekirdek/anytype/DefterKaydi.h"
#include "cekirdek/anytype/KisaTarih.h"
#include "cekirdek/anytype/NotBloklari.h"
#include "cekirdek/anytype/SayfaAgaci.h"
#include "cekirdek/depo/Depo.h"
#include "cekirdek/depo/Hlc.h"
#include "cekirdek/isaret/IsaretRenkleri.h"
#include "cekirdek/isaret/IsaretYazici.h"

#include <QDateTime>
#include <QLoggingCategory>
#include <QRegularExpression>
#include <QJsonDocument>

#include <algorithm>
#include <utility>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcNotEsitleyici, "kelam.anytype.not")

namespace kelam::anytype {

namespace {

using Karar = NotEsitleyici::Karar;

const QString OP = u"op"_s;
const QString ID = u"id"_s;
const QString ZEMIN = u"background_color"_s;
const QString NIYET = u"notyazim"_s;
// A2-37: kapı kapalıyken yazılamayan kayıt: {"t": sayfanın o anki kaydı, "k": bu cihazın uyguladığı hâl} (EslemeKaydi::yaz).
const QString& KAYIT_BEKLER = SayfaYazici::KAYIT_BEKLER_DEFTERI;
const QString YAZDIGIMIZ[] = {u"z"_s, u"t"_s, u"o"_s};   // niyette kendi yazdığımız hâllerin özetleri
constexpr int OTE_SINIRI = 8;
const QString ONCEKI_SURUM = u"Önceki sürüm"_s;
const QString OKURDAKI_SURUM = u"Okur'daki sürüm"_s;
const QString SURUM_BILINMIYOR = u"-"_s;   // EslemeKaydi::Not::surum: özet henüz okunmadı
const QString IZIN_YOK = u"Anytype'a yazım şu an kapalı (yazma kapısı kapalı, kaydetmeyen kip ya da oturum belirsiz)"_s;

Karar kararVer(bool okurDegisti, bool anytypeDegisti, qint64 okurMs, qint64 anytypeMs)
{
    if (okurDegisti && anytypeDegisti) return okurMs > anytypeMs ? Karar::Ikisi_OkurYeni : Karar::Ikisi_AnytypeYeni;
    if (okurDegisti) return Karar::YalnizOkur;
    return anytypeDegisti ? Karar::YalnizAnytype : Karar::Degismedi;
}

// En uzun ortak alt dizi: eşleşen (a, b) indisleri. Ortak baş ve son ayrılır; kalan çok büyükse eşlenmez (sırayla yazılır).
QList<std::pair<int, int>> ortakDizi(const QStringList& a, const QStringList& b)
{
    QList<std::pair<int, int>> r, sonlar;
    int bas = 0, as = int(a.size()), bs = int(b.size());
    while (bas < as && bas < bs && a[bas] == b[bas]) {
        r << std::pair{bas, bas};
        ++bas;
    }
    while (as > bas && bs > bas && a[as - 1] == b[bs - 1]) sonlar.prepend({--as, --bs});
    const int n = as - bas, m = bs - bas;
    if (n > 0 && m > 0 && qint64(n) * m <= 4'000'000) {
        QList<int> t((n + 1) * (m + 1), 0);
        auto h = [&](int i, int j) -> int& { return t[i * (m + 1) + j]; };
        for (int i = n - 1; i >= 0; --i)
            for (int j = m - 1; j >= 0; --j)
                h(i, j) = a[bas + i] == b[bas + j] ? h(i + 1, j + 1) + 1 : std::max(h(i + 1, j), h(i, j + 1));
        for (int i = 0, j = 0; i < n && j < m;) {
            if (a[bas + i] == b[bas + j])
                r << std::pair{bas + i++, bas + j++};
            else if (h(i + 1, j) >= h(i, j + 1))
                ++i;
            else
                ++j;
        }
    }
    return r + sonlar;
}

// Bir notun bloklarında yapılacak iş: son sırayla satırlar ve işlemler.
struct NotYazimi {
    struct Satir {
        QString id;          // boş: eklenecek
        QJsonObject blok;    // yazımdan sonraki hâli
        bool silinir = false, kayittanDuser = false;
        int islem = -1, sira = -1;   // eklemenin işlemi ve yükteki sırası
    };
    QList<Satir> satirlar;
    QList<QJsonObject> islemler;
};

class Esitleme {
public:
    Esitleme(SayfaHedefi& hedef, const NotEsitleyici::Baglam& b, const QJsonObject& okunan, EslemeKaydi kayit,
        NotEsitleyici::Sonuc* sonuc, QString* hata, bool tarama)
        : tarama_(tarama), hedef_(hedef), b_(b), nesne_(nesneGovdesi(okunan)), ham_(nesne_.value(u"blocks"_s).toArray()), agac_(ham_),
          kayit_(std::move(kayit)), sonuc_(sonuc), hata_(hata)
    {
        etag_ = okunan.value(u"etag"_s).toString(nesne_.value(u"etag"_s).toString());
        degisme_ = tarihOzelligi(nesne_, u"last_modified_date"_s).value_or(0);
        simdi_ = b_.saat ? b_.saat() : QDateTime::currentMSecsSinceEpoch();
        sahipleriKur();
        niyetler_ = QJsonDocument::fromJson(defterOku(NIYET).toUtf8()).object();
        niyetleriCoz();
        butce_ = std::max(1, int(SayfaYazici::IS_RENDER_BUTCESI / std::max(1, int(ham_.size()))));
        for (const QString& id : kayit_.kimlikler()) okurBloguVar_ = okurBloguVar_ || agac_.bul(id) >= 0;
        eklemeBelirsiz_ = !defterOku(u"yetim"_s).isEmpty() || !defterOku(SayfaYazici::DUZEN_DEFTERI).isEmpty();
        // R2-m1: önceki yerel kip okumalarında bloğu yok görülen notlar (anahtar → {"h": Okur HLC'si, "z": ilk görülme}).
        eskiGozlem_ = QJsonDocument::fromJson(defterOku(KAYIT_BEKLER).toUtf8()).object().value(u"s"_s).toObject();
    }

    // false: hata (*hata dolu). Düşen ya da ertelenen notun kaydı olduğu gibi kalır.
    // beklemez: kaydı bu cihaz yazdı ama düzenleme metni bilinmiyor; BEKLEME_MS geçmeden de yazılır.
    bool notuEsitle(const QString& n, const QString* duzenleme, bool beklemez,
        const QList<NotEsitleyici::OncekiSurum>& oncekiler = {})
    {
        ertelendi_ = false;
        bekletildi_ = false;
        oncekiler_ = &oncekiler;
        beklemez_ = beklemez;
        const EslemeKaydi::Not once = kayit_.notlar.value(n);
        const bool tamam = notIsi(n, duzenleme);
        if (!tamam || ertelendi_) {   // kapıyı bekleyen (bekletildi_) de: kaydı kapı açılınca yazılır
            kayit_.notlar[n] = once;
            sahipleriKur();
        }
        return tamam;
    }

    // Değişen kayıt parçalarını yazar, niyet defterini kapatır.
    bool kaydiYaz()
    {
        geriOku();
        surumleriGuncelle();
        // Kapıya bir kez bakılır: silmenin yolu (kayıt yazımı ya da gözlem) ile kaydın yolu ayrılmasın.
        const bool acik = !b_.yazimIzni || b_.yazimIzni();
        const bool kapali = !acik && yerelSurer();
        if (kapali) silmeleriGozlemeCevir();
        const QJsonObject set = kayit_.degisenParcalar(nesne_.value(u"properties"_s).toObject());
        // A2-37: kapı kapalıyken tarama kaydı yazmaz (kapıyı bekleyen iş yazar); Anytype'ta silinen not yine Okur'da silinir
        // (R2-m1: ikinci okumada).
        const bool kayitBekler = !set.isEmpty() && kapali;
        const bool yerelBekler = kayitBekler || (!yeniGozlem_.isEmpty() && kapali);
        if (yerelBekler) {
            sonuc_->kayitBekliyor = true;
            // Bu cihazın uyguladığı hâl yerelde bekler (sayfanın bugünkü kaydının üstüne): sonraki çekme onunla karar verir
            // (Okur'a indirdiği kendi yazımı Okur'un değişikliği sanmaz), kapıyı bekleyen iş onu ve sayfanın en yeni hâlini yazar.
            // "s": silinmesi ikinci okumayı bekleyen notlar.
            QJsonObject bekleyen{{u"t"_s, EslemeKaydi::parcalardan(nesne_.value(u"properties"_s).toObject()).yaz()},
                {u"k"_s, kayit_.yaz()}};
            if (!yeniGozlem_.isEmpty()) bekleyen[u"s"_s] = yeniGozlem_;
            defterYaz(KAYIT_BEKLER, QString::fromUtf8(QJsonDocument(bekleyen).toJson(QJsonDocument::Compact)));
        }
        if (!set.isEmpty() && !kayitBekler) {
            if (!acik) {
                if (hata_) *hata_ = IZIN_YOK;
                return false;
            }
            // Okunan hâlin üzerine (If-Match): öbür cihazın aynı anda yazdığı parça ezilmez. Okur'da silme de ancak bu yazım
            // kabul edilirse: çöpe atılmış sayfanın okunuşunda çöp bayrağı gecikebilir, motor yazımı yine de reddeder. Arada
            // kesilirse not yalnız kayıttan çıkmıştır; SayfaYazici yeniden ekler, kaybolmaz.
            if (!silinecekler_.isEmpty() && etag_.isEmpty()) {
                if (hata_) *hata_ = u"sayfanın sürümü (etag) bilinmiyor, not silinmedi"_s;
                return false;
            }
            if (!hedef_.yamalaKosullu(QJsonArray{QJsonObject{{OP, u"set_properties"_s}, {u"set"_s, set}}}, etag_, hata_)) return false;
        }
        if (!yerelBekler && !defterOku(KAYIT_BEKLER).isEmpty())
            defterYaz(KAYIT_BEKLER, QString());   // kayıt yazıldı (ya da sayfadakiyle aynı): bekleyen hâl biter
        for (const Silinecek& s : std::as_const(silinecekler_))
            if (b_.sil(s.n, s.hlc)) sonuc_->degisen << s.n;   // silinemediyse kullanıcı tam şimdi yazdı: not sayfaya geri eklenir
        // Kayıt yazılmadıysa niyetler (yarım kalmış yazımlarımızın izi) kapanmaz: kapıyı bekleyen iş onları kullanır.
        if (sonuc_->kayitBekliyor) return true;
        // Yalnız bu işte ele alınan (ya da kayıttan çıkmış) notların niyeti kapanır.
        const QJsonObject once = niyetler_;
        for (const QString& n : once.keys())
            if (islenen_.contains(n) || !kayit_.notlar.contains(n)) niyetler_.remove(n);
        if (!once.isEmpty()) niyetleriYaz();
        return true;
    }

    // kaydiYaz'dan sonra: sayfadaki notların düzenleme metni. Yazılıp geri okunamamış not verilmez.
    QHash<QString, std::optional<QString>> metinler() const
    {
        QHash<QString, std::optional<QString>> l;
        for (auto it = kayit_.notlar.cbegin(); it != kayit_.notlar.cend(); ++it) {
            QList<int> yerler;
            for (const QString& id : it->bloklar)
                if (const int i = agac_.bul(id); i >= 0) yerler << i;
            if (yerler.isEmpty() || yerler.size() != it->bloklar.size() || (!taze_ && islenen_.contains(it.key()))) continue;
            std::sort(yerler.begin(), yerler.end());
            QJsonArray icerik;
            for (const int i : std::as_const(yerler)) icerik << ham_[i];
            l.insert(it.key(), NotBloklari::metin(icerik));
        }
        return l;
    }

    // kaydiYaz'dan sonra, metinler() ile aynı notlar için: notun Okur'un yazdığı sürüm grupları (başlık ve altındakiler).
    QHash<QString, QList<NotEsitleyici::SurumBlogu>> surumler() const
    {
        QHash<QString, QList<NotEsitleyici::SurumBlogu>> l;
        const QHash<QString, std::optional<QString>> notlar = metinler();
        for (auto it = notlar.cbegin(); it != notlar.cend(); ++it) {
            const QMap<QString, QString>& surum = kayit_.notlar.value(it.key()).surum;
            QList<int> kokler;
            for (auto s = surum.cbegin(); s != surum.cend(); ++s) {
                const int i = agac_.bul(s.key());
                if (i < 0) continue;
                const int e = agac_.b[i].ebeveyn;
                if (e >= 0 && surum.contains(agac_.b[e].id)) continue;
                kokler << i;
            }
            std::sort(kokler.begin(), kokler.end());
            QList<NotEsitleyici::SurumBlogu>& liste = l[it.key()];
            for (const int k : std::as_const(kokler)) {
                const int girinti = ham_[k].toObject().value(u"indent"_s).toInt() + 1;
                QJsonArray cocuklar;
                for (int j = k + 1; j < ham_.size() && altinda(j, k); ++j) {
                    QJsonObject o = ham_[j].toObject();
                    o[u"indent"_s] = std::max(0, o.value(u"indent"_s).toInt() - girinti);
                    cocuklar << o;
                }
                liste << NotEsitleyici::SurumBlogu{NotBloklari::duzMetin(QJsonArray{ham_[k]}).trimmed(),
                    NotBloklari::metin(cocuklar).value_or(NotBloklari::duzdenMetin(NotBloklari::duzMetin(cocuklar)))};
            }
        }
        return l;
    }

    const EslemeKaydi& kayit() const { return kayit_; }
    // Bütçe doldu (iş sürecek). Kapıyı bekleyen not (bekletildi_) taramayı durdurmaz: öbür notlar Okur'a inmeyi sürdürür.
    bool ertelendi() const { return ertelendi_ && !bekletildi_; }

private:
    // Bir notun iki tarafının karşılaştırması.
    struct NotIsi {
        QString n;
        OkurNotu okur;
        const QString* duzenleme = nullptr;   // yalnız kaydın bugünkü metniyse
        QList<int> yerler;                    // sayfadaki satırları (katılanlar dahil)
        QJsonArray icerik;
        QString ozet;
        qint64 okurMs = 0;
        bool okurYazisi = false;              // Okur'da notun yazısı var
        bool okurDegisti = false, anytypeDegisti = false;
        bool yazilabilir = false;             // düzenleme metniyle gösterilebilir
        QString okurAdi;
    };

    bool notIsi(const QString& n, const QString* duzenleme)
    {
        const auto okur = b_.oku(n);
        if (!okur) return true;   // bu cihazda kayıt (henüz) yok: silinmiş sayılmaz
        NotIsi x;
        x.n = n;
        x.okur = *okur;
        // Bayat iş (kaydın metni o zamandan beri değişmiş, not silinmiş ya da silme geri alınmış) tarama gibi yürür.
        if (duzenleme && NotEsitleyici::guncel(*okur, *duzenleme)) x.duzenleme = duzenleme;
        x.okurYazisi = !okur->silindi && (x.duzenleme ? !x.duzenleme->trimmed().isEmpty() : okur->isaret.notlu());
        x.okurMs = Hlc::ms(okur->hlc);
        EslemeKaydi::Not& kn = kayit_.notlar[n];
        QJsonObject niyet = niyetler_.value(n).toObject();
        if (niyet.value(u"e"_s).toString() != kn.ozet) niyet = {};   // kayıt o zamandan beri yenilenmiş
        if (niyet.value(u"b"_s).isArray()) {
            // Bir önceki iş blokları yazdı, kaydı yazamadan kesildi: kimlikler bizim.
            kn.bloklar.clear();
            for (const QJsonValue& v : niyet.value(u"b"_s).toArray()) kn.bloklar << v.toString();
            if (niyet.value(u"k"_s).isArray()) kn.kendi = niyet.value(u"k"_s).toVariant().toStringList();
            sahipleriKur();
        }
        x.okurDegisti = okur->hlc > kn.hlc;
        // Kaydın HLC'si renk gibi başka bir alan için ilerlemişse metin Okur'da değişmemiştir (bloksuzNot'tan önce: Anytype'ta
        // silinen not yalnız renk değişti diye geri eklenmesin, dal denetimi m2). Sayfada kaydı yazılamamış bir yazımımız
        // duruyorsa kayıttaki metne dönmek de değişikliktir.
        if (!okur->silindi && niyet.isEmpty() && !kn.duzOzet.isEmpty()
            && kn.duzOzet == NotBloklari::duzOzet(okur->isaret.notMetni))
            x.okurDegisti = false;
        for (const QString& id : std::as_const(kn.bloklar))
            if (const int i = agac_.bul(id); i >= 0) x.yerler << i;
        std::sort(x.yerler.begin(), x.yerler.end());
        if (x.yerler.isEmpty()) return bloksuzNot(x);
        if (okur->silindi && !x.duzenleme) {
            // Okur'da silinen notun blokları yalnız kendi işinde silinir; servis o işi ekler. Kayıttakinden yeni olmayan mezarda
            // o iş de bir şey silmez (öbür cihazın yazımı bu cihaza inmemiş): bildirilmez.
            if (x.okurDegisti) sonuc_->silinenler << n;
            return true;
        }
        kn.kendi << satirlariKat(kn, *okur, &x.yerler);

        for (const int i : std::as_const(x.yerler)) x.icerik << ham_[i];
        x.ozet = NotBloklari::ozet(x.icerik);
        x.yazilabilir = NotBloklari::metin(x.icerik).has_value();
        x.anytypeDegisti = x.ozet != kn.ozet
            && std::none_of(std::begin(YAZDIGIMIZ), std::end(YAZDIGIMIZ), [&](const QString& a) { return x.ozet == niyet.value(a).toString(); });
        if (!oncekiler_->isEmpty()) {
            QList<QJsonObject> ekler;
            for (const NotEsitleyici::OncekiSurum& o : *oncekiler_)
                ekler << surumIslemleri(x.yerler, ONCEKI_SURUM, o.ad, o.zaman, o.bloklar);
            if (!yaz(n, NotYazimi{}, ekler, x.ozet)) return false;
            if (ertelendi_) return true;
            sonuc_->oncekilerEklendi = true;
        }
        x.okurAdi = b_.cihaz.isEmpty() || Hlc::cihazi(okur->hlc) == b_.cihaz ? b_.cihazAdi : u"başka cihaz"_s;

        if (ayniMi(x)) {
            // İki taraf zaten aynı (yankı, aynı değişiklik iki yoldan, yalnız renk değişmiş).
            kaydet(x, x.ozet, okur->hlc, x.anytypeDegisti ? degisme_ : x.okurMs, okur->isaret.notMetni);
            return zeminiTazele(x);
        }
        if (x.duzenleme && x.okurYazisi) x.okurDegisti = true;   // yalnız biçimi değişmiş olabilir
        switch (const Karar karar = kararVer(x.okurDegisti, x.anytypeDegisti, x.okurMs, degisme_)) {
        case Karar::Degismedi:
            kaydet(x, x.ozet, okur->hlc, x.okurMs, okur->isaret.notMetni);
            return zeminiTazele(x);
        case Karar::YalnizAnytype:
        case Karar::Ikisi_AnytypeYeni:
            if (okur->silindi) return okurdaSilinmis(x, karar);
            if (bekler(x)) return true;
            if (const auto l = karar == Karar::Ikisi_AnytypeYeni ? ikiEk(x, false) : std::nullopt) return birlestir(x, *l);
            return anytypeGecer(x, karar);
        case Karar::YalnizOkur:
        case Karar::Ikisi_OkurYeni:
            if (!x.okurYazisi) return okurdaSilinmis(x, karar);
            if (bekler(x)) return true;
            if (const auto l = karar == Karar::Ikisi_OkurYeni ? ikiEk(x, true) : std::nullopt) return birlestir(x, *l);
            return okurGecer(x, karar);
        }
        return true;
    }

    // Metni değişmeyen vurgu notunun satırları vurgunun rengindeki Okur zeminini alır (§7.10, Görev 9b): yeni yazılan
    // satır, zeminsiz eski not ya da vurgunun rengi değişmiş. P45: yalnız Okur'un yazdığı satırlarda (`kendi`) ve yalnız
    // zemini hiç olmayan ya da Okur'un son yazdığı zemini (kayıtta `zemin`) taşıyan satırda; kullanıcının değiştirdiğine ya
    // da kaldırdığına dokunulmaz. Salt okunur nota (kullanıcının biçimi var) yazılmaz (m1). Özet değişmez. Motor zemin
    // güncellemesini reddederse (4xx) zemin atlanır, sayfanın eşitlemesi sürer (I1).
    bool zeminiTazele(const NotIsi& x)
    {
        const QString zemin = NotEsitleyici::vurguZemini(x.okur.isaret);
        if (zemin.isEmpty() || ertelendi_ || x.okur.silindi || !x.yazilabilir) return true;
        EslemeKaydi::Not& kn = kayit_.notlar[x.n];
        const QSet<QString> kendi(kn.kendi.begin(), kn.kendi.end());
        QList<QJsonObject> islemler;
        QStringList yazilan;
        for (const int i : x.yerler) {
            const QString id = agac_.b[i].id;
            const QJsonObject b = ham_[i].toObject();
            if (!kendi.contains(id) || !NotBloklari::yaziBlogu(b)) continue;
            QString simdiki = b.value(ZEMIN).toString();
            if (simdiki == u"default"_s) simdiki.clear();
            if (simdiki == zemin) continue;
            const auto yazdigi = kn.zemin.constFind(id);
            if (yazdigi == kn.zemin.cend() ? !simdiki.isEmpty() : simdiki != *yazdigi) continue;   // kullanıcınınki
            islemler << QJsonObject{{OP, u"update_block"_s}, {ID, id}, {u"set"_s, QJsonObject{{ZEMIN, zemin}}}};
            yazilan << id;
        }
        if (islemler.isEmpty()) return true;
        const QString onceki = hata_ ? *hata_ : QString();
        sonHata_.clear();
        if (!yaz(x.n, NotYazimi{}, islemler, x.ozet)) {
            if (!AnytypeIstemcisi::uygulanmadigiKesin(sonHata_)) return false;
            // Ad, başlık ya da metin yazılmaz (günlük kuralı).
            static const QRegularExpression kod(uR"(HTTP (\d{3}))"_s);
            qCWarning(lcNotEsitleyici).noquote()
                << u"Vurgu notunun zemin yazılamadı, atlandı (HTTP %1)"_s.arg(kod.match(sonHata_).captured(1));
            if (hata_) *hata_ = onceki;
            return true;
        }
        if (ertelendi_) return true;
        for (const QString& id : std::as_const(yazilan)) kn.zemin.insert(id, zemin);
        // Notun artık olmayan satırlarının izleri düşer.
        const QSet<QString> bloklar(kn.bloklar.begin(), kn.bloklar.end());
        for (auto it = kn.zemin.begin(); it != kn.zemin.end();) it = bloklar.contains(it.key()) ? std::next(it) : kn.zemin.erase(it);
        return true;
    }

    bool ayniMi(const NotIsi& x) const
    {
        if (!x.okurYazisi) return false;
        return x.duzenleme ? NotBloklari::ozet(NotBloklari::bloklar(*x.duzenleme)) == x.ozet
                           : NotBloklari::ayniMetin(NotBloklari::duzMetin(x.icerik), x.okur.isaret.notMetni);
    }

    // Biçimli hâlini yazan cihazın işi önce gelsin.
    bool bekler(const NotIsi& x) const
    {
        return !beklemez_ && !x.duzenleme && x.okurDegisti && x.okurMs <= simdi_ && simdi_ - x.okurMs < NotEsitleyici::BEKLEME_MS;
    }

    // Son eşitlemenin izleri. Satırları henüz yazılmadıysa (yalnız karşılaştırma) sayfadakilerdir.
    void kaydet(const NotIsi& x, const QString& ozet, const QString& hlc, qint64 zaman, const QString& okurMetni, bool yazildi = false)
    {
        EslemeKaydi::Not& kn = kayit_.notlar[x.n];
        const bool degisti = kn.ozet != ozet || kn.hlc < hlc;
        if (!yazildi) {
            kn.bloklar.clear();
            for (const int i : x.yerler) kn.bloklar << agac_.b[i].id;
        }
        if (degisti) kn.zaman = zaman;
        kn.ozet = ozet;
        kn.hlc = std::max(kn.hlc, hlc);
        if (degisti) kn.duzOzet = NotBloklari::duzOzet(okurMetni);
        sahipleriKur();
        islenen_ << x.n;
    }

    // Notun yazısı Okur'da silinmiş. Blokları yalnız notun kendi işi, Anytype'ta dokunulmamışsa siler; dokunulmuşsa yazı
    // sayfada kullanıcının bloğu olarak kalır. Komşuluk kuralıyla katılmış satırı kullanıcı yazmıştır: hep kalır, serbesttir.
    bool okurdaSilinmis(const NotIsi& x, Karar karar)
    {
        if (!x.duzenleme) {
            sonuc_->silinenler << x.n;
            return true;
        }
        const QStringList& kendi = kayit_.notlar[x.n].kendi;
        const QSet<QString> okurun(kendi.begin(), kendi.end());
        QList<int> silinecek;
        QJsonArray silinecekler;   // biçimine yalnız silinecek satırların bakılır, kullanıcının katılan satırınınkine değil
        for (const int i : x.yerler)
            if (okurun.contains(agac_.b[i].id)) {
                silinecek << i;
                silinecekler << ham_[i];
            }
        // Okur'un yazdığı sürüm blokları da gider (P24); kullanıcının değiştirdiği kalır.
        if (karar == Karar::YalnizOkur && NotBloklari::metin(silinecekler)
            && !yaz(x.n, planla(silinecek, {}, false), surumSilmeleri(x.n), x.ozet))
            return false;
        if (ertelendi_) return true;
        for (const int i : x.yerler) birakilan_.insert(agac_.b[i].id);
        kayittanCikar(x.n);
        return true;
    }

    // İki taraf da son ortak hâlin (`kayit.ozet`) sonuna yalnız satır eklemişse (P27) birleşik not: ortak satırlar (sayfadaki
    // hâliyle), eski ek, yeni ek. Kanıtlanamıyorsa nullopt: önceki sürüm saklanır.
    std::optional<QJsonArray> ikiEk(const NotIsi& x, bool okurYeni) const
    {
        const EslemeKaydi::Not& kn = kayit_.notlar[x.n];
        const qsizetype k = kn.bloklar.size();
        if (!x.yazilabilir || !x.okurYazisi || k == 0 || x.icerik.size() < k) return std::nullopt;
        const auto dilim = [](const QJsonArray& l, qsizetype bas, qsizetype son) {
            QJsonArray r;
            for (qsizetype i = bas; i < son; ++i) r << l[i];
            return r;
        };
        const auto satirlar = [](const QJsonArray& l) {
            QStringList r;
            for (const QJsonValue& v : l)
                if (const QString s = NotBloklari::duzMetin(QJsonArray{v}).trimmed(); !s.isEmpty()) r << s;
            return r;
        };
        const QJsonArray ortak = dilim(x.icerik, 0, k);
        if (NotBloklari::ozet(ortak) != kn.ozet) return std::nullopt;
        const QJsonArray okur = okurBloklari(x);
        QJsonArray anytypeEki = dilim(x.icerik, k, x.icerik.size());
        QJsonArray okurEki;
        if (x.duzenleme) {
            if (okur.size() < k || NotBloklari::ozet(dilim(okur, 0, k)) != kn.ozet) return std::nullopt;
            okurEki = dilim(okur, k, okur.size());
        } else {
            const QStringList t = satirlar(ortak);   // düz metinde boş satır sayılmaz
            if (satirlar(okur).mid(0, t.size()) != t) return std::nullopt;
            okurEki = dilim(okur, t.size(), okur.size());
        }
        // Genel denetim I-2 sigortası: iki ekin ortak satır öneki ortak kısma katılır, bir kez sayılır. Taban bayatsa (yerel taban
        // öbür cihazın kayıt yazımıyla ya da çıkışla düştü) iki taraf da bu cihazın Okur'a indirdiği eki taşır.
        QJsonArray ortakEk;
        {
            const auto satir = [](const QJsonValue& v) { return NotBloklari::duzMetin(QJsonArray{v}).trimmed(); };
            qsizetype oi = 0, ai = 0, oSon = 0, aSon = 0;
            for (;;) {
                while (oi < okurEki.size() && satir(okurEki[oi]).isEmpty()) ++oi;
                while (ai < anytypeEki.size() && satir(anytypeEki[ai]).isEmpty()) ++ai;
                if (oi >= okurEki.size() || ai >= anytypeEki.size() || satir(okurEki[oi]) != satir(anytypeEki[ai])) break;
                oSon = ++oi;
                aSon = ++ai;
            }
            if (aSon > 0) {
                ortakEk = dilim(anytypeEki, 0, aSon);   // sayfadaki hâliyle
                anytypeEki = dilim(anytypeEki, aSon, anytypeEki.size());
                okurEki = dilim(okurEki, oSon, okurEki.size());
            }
        }
        // Kesilen bir birleştirmenin yeniden denenmesinde bir taraf öbürünün ekini zaten taşır.
        const QStringList o = satirlar(okurEki), a = satirlar(anytypeEki);
        const QList<QJsonArray> ekler = NotBloklari::icerir(o, a) ? QList{okurEki}
            : NotBloklari::icerir(a, o)                           ? QList{anytypeEki}
            : okurYeni                                            ? QList{anytypeEki, okurEki}
                                                                  : QList{okurEki, anytypeEki};
        QJsonArray l = ortak;
        for (const QJsonValue& v : std::as_const(ortakEk)) l << v;
        for (const QJsonArray& e : ekler)
            for (const QJsonValue& v : e) l << v;
        return l;
    }

    // Önce Okur'a: sayfa yazılırken kesilirse sonraki iş iki eki yine görür. Ters sırada, Okur'a yazılamayan birleşik not
    // sonraki işte yalnız Okur'un değişikliği sanılıp Anytype'ın ekini silerdi.
    bool birlestir(const NotIsi& x, const QJsonArray& bloklar)
    {
        if (kapiBekletir()) {
            // R2-I1: kapı kapalı. Birleşik metin Okur'a yazılsa kayıt ilerleyemez (sayfa yazılmadı); sonraki çekme Okur'un metnini
            // eski ortak hâle göre okur ve Anytype'ın ekini ikinci kez eklerdi. Birleştirme kapıyı bekler; Okur'un metni kalır.
            ertelendi_ = bekletildi_ = true;
            sonuc_->kayitBekliyor = true;
            return true;
        }
        const QString duz = NotBloklari::duzMetin(bloklar);
        QString hlc = x.okur.hlc;
        if (!NotBloklari::ayniMetin(duz, x.okur.isaret.notMetni)) {
            const auto yeni = b_.yaz(x.n, x.okur.hlc, duz);
            if (!yeni) {
                sonuc_->devamVar = true;   // kullanıcı tam bu sırada Okur'da yazdı: sonraki iş yeniden karar verir
                return true;
            }
            hlc = *yeni;
            sonuc_->degisen << x.n;
        }
        QString yeniOzet;
        if (!yaz(x.n, planla(x.yerler, bloklar, false), {}, x.ozet, &yeniOzet)) return false;
        if (!ertelendi_) kaydet(x, yeniOzet, hlc, std::max(x.okurMs, degisme_), duz, true);
        return true;
    }

    bool anytypeGecer(const NotIsi& x, Karar karar)
    {
        if (karar == Karar::Ikisi_AnytypeYeni && x.okurYazisi) {
            if (b_.oncekiSakla && kapiBekletir()) {
                // A2-37: kapı kapalı; Okur'un sürümü Okur'a yazmadan önce saklanır (kesilirse kaybolmaz), kapı açılınca notun
                // altına eklenir. Anytype'ınki şimdi iner.
                b_.oncekiSakla(x.n, x.okurAdi, x.okurMs, okurBloklari(x));
                sonuc_->kayitBekliyor = true;
            } else {
                if (!yaz(x.n, NotYazimi{}, surumIslemleri(x.yerler, ONCEKI_SURUM, x.okurAdi, x.okurMs, okurBloklari(x)), x.ozet)) return false;
                if (ertelendi_) return true;
            }
        }
        const QString duz = NotBloklari::duzMetin(x.icerik);
        const auto hlc = b_.yaz(x.n, x.okur.hlc, duz);
        if (!hlc) {
            sonuc_->devamVar = true;   // kullanıcı tam bu sırada Okur'da yazdı: sonraki iş yeniden karar verir
            return true;
        }
        sonuc_->degisen << x.n;
        if (b_.anytypeYazdi) b_.anytypeYazdi(x.n, *hlc, degisme_);
        kaydet(x, x.ozet, *hlc, degisme_, duz);
        if (duz.trimmed().isEmpty() == x.okurYazisi) sonuc_->sayfaYaz = true;   // not olmaktan çıktı ya da not oldu
        return true;
    }

    bool okurGecer(const NotIsi& x, Karar karar)
    {
        if (!x.yazilabilir) {
            if (!yaz(x.n, NotYazimi{}, surumIslemleri(x.yerler, OKURDAKI_SURUM, x.okurAdi, x.okurMs, okurBloklari(x)), x.ozet)) return false;
            if (!ertelendi_) kaydet(x, x.ozet, x.okur.hlc, x.okurMs, x.okur.isaret.notMetni);
            return true;
        }
        QList<QJsonObject> ekler;
        if (karar == Karar::Ikisi_OkurYeni) ekler = surumIslemleri(x.yerler, ONCEKI_SURUM, u"Anytype"_s, degisme_, x.icerik);
        QJsonArray hedefler;
        if (x.duzenleme)
            hedefler = NotBloklari::bloklar(*x.duzenleme);
        else
            for (const QString& s : x.okur.isaret.notMetni.split(u'\n'))
                hedefler << QJsonObject{{u"type"_s, u"paragraph"_s}, {u"text"_s, kacis(s)}};
        QString yeniOzet;
        if (!yaz(x.n, planla(x.yerler, hedefler, !x.duzenleme), ekler, x.ozet, &yeniOzet)) return false;
        if (!ertelendi_) kaydet(x, yeniOzet, x.okur.hlc, x.okurMs, x.okur.isaret.notMetni, true);
        return true;
    }

    static QJsonArray okurBloklari(const NotIsi& x)
    {
        return x.duzenleme ? NotBloklari::bloklar(*x.duzenleme) : NotBloklari::duzMetinden(x.okur.isaret.notMetni);
    }

    // ---- Blokların sahibi ----

    void sahipleriKur()
    {
        okurun_ = kayit_.kimlikler();
        notBlogu_.clear();
        for (auto it = kayit_.notlar.cbegin(); it != kayit_.notlar.cend(); ++it)
            for (const QString& id : it->bloklar) notBlogu_.insert(id, it.key());
        for (auto it = niyetSahibi_.cbegin(); it != niyetSahibi_.cend(); ++it) {
            if (okurun_.contains(it.key())) continue;
            okurun_.insert(it.key());
            notBlogu_.insert(it.key(), it.value());
        }
        etiketli_.clear();
    }

    // Yarım kalan işlerin eklediği satırlar, hangi not önce ele alınırsa alınsın, baştan kendi notunundur. Kayıtta başka bir
    // notun olmuş satır (öbür cihaz katmış) onda kalır. Yanıtı gelmemiş eklemenin satırları yerlerinden ve beklenen özetten
    // tanınır; tanınamazsa bu işte nota bitişik hiçbir satır katılmaz.
    void niyetleriCoz()
    {
        for (const QString& n : niyetler_.keys()) {
            QJsonObject y = niyetler_.value(n).toObject();
            const bool belirsiz = y.contains(u"t"_s);
            const auto kn = kayit_.notlar.constFind(n);
            if (kn == kayit_.notlar.cend() || y.value(u"e"_s).toString() != kn->ozet) {
                satirBelirsiz_ = satirBelirsiz_ || belirsiz;
                continue;
            }
            QStringList b = kn->bloklar;
            if (y.value(u"b"_s).isArray()) {
                b.clear();
                for (const QJsonValue& v : y.value(u"b"_s).toArray()) b << v.toString();
            }
            b.removeIf([&](const QString& id) { return notBlogu_.value(id, n) != n; });
            QStringList kendi = y.contains(u"k"_s) ? y.value(u"k"_s).toVariant().toStringList() : kn->kendi;
            if (belirsiz) {
                if (const QStringList l = yarimSatirlar(y, b); !l.isEmpty()) {
                    const QSet<QString> bilinen(b.begin(), b.end());
                    for (const QString& id : l)
                        if (!bilinen.contains(id)) kendi << id;
                    b = l;
                    y[u"z"_s] = y.take(u"t"_s);
                } else {
                    satirBelirsiz_ = true;
                }
            }
            y[u"b"_s] = QJsonArray::fromStringList(b);
            y[u"k"_s] = QJsonArray::fromStringList(kendi);
            niyetler_[n] = y;
            for (const QString& id : std::as_const(b)) niyetSahibi_.insert(id, n);
            sahipleriKur();   // sonraki niyet aynı satırı kendinin saymasın
        }
    }

    // Yanıtı gelmemiş PATCH uygulanmışsa notun bütün blokları (bilinenler, aralarındaki ve uçlarındaki yeni satırlar); sayfa
    // beklenen hâlde değilse boş.
    QStringList yarimSatirlar(const QJsonObject& niyet, const QStringList& bilinen) const
    {
        const QList<int> satirlar = notSatirlari(agac_, bilinen);
        if (satirlar.isEmpty()) return {};
        QSet<int> l;
        for (const QString& id : bilinen)
            if (const int i = agac_.bul(id); i >= 0) l.insert(i);
        for (qsizetype k = 0; k + 1 < satirlar.size(); ++k)
            for (int i = agac_.kardes(satirlar[k], 1); i >= 0 && i != satirlar[k + 1]; i = agac_.kardes(i, 1))
                if (katilabilir(i)) l.insert(i);
        for (const int yon : {-1, 1}) {
            int i = yon < 0 ? satirlar.first() : satirlar.last();
            for (int k = niyet.value(yon < 0 ? u"u"_s : u"s"_s).toInt(); k > 0; --k) {
                i = agac_.kardes(i, yon);
                if (i < 0 || !katilabilir(i)) return {};
                l.insert(i);
            }
        }
        QList<int> yerler(l.begin(), l.end());
        std::sort(yerler.begin(), yerler.end());
        QJsonArray icerik;
        QStringList kimlikler;
        for (const int i : std::as_const(yerler)) {
            icerik << ham_[i];
            kimlikler << agac_.b[i].id;
        }
        return NotBloklari::ozet(icerik) == niyet.value(u"t"_s).toString() ? kimlikler : QStringList();
    }

    // ---- Anytype'ta eklenen satırlar: hangi kullanıcı bloğu nota katılır ----

    QString duzu(int i) const { return NotBloklari::duzMetin(QJsonArray{ham_[i]}); }
    // Boşluksuz yazı: bölünen satırın parçaları böyle karşılaştırılır.
    static QString sikisik(QString s)
    {
        s.removeIf([](QChar c) { return c.isSpace(); });
        return s;
    }
    // Blok "Anytype'ta eklendi" etiketi mi, ya da (arada Okur bloğu olmadan) onun ardında mı? Bütün sayfa tek geçişte.
    bool etiketli(int i) const
    {
        if (etiketli_.isEmpty()) {
            static const QString etiket = NotBloklari::duzMetin(QJsonArray{QJsonObject{{u"text"_s, SayfaYazici::EKLENDI_ETIKETI}}});
            etiketli_.resize(agac_.b.size());
            QHash<int, bool> son;   // ebeveyn → önceki kardeş
            for (int k = 0; k < agac_.b.size(); ++k) {
                bool& e = son[agac_.b[k].ebeveyn];
                e = !okurun_.contains(agac_.b[k].id) && (e || (agac_.b[k].metin.contains(u"eklendi"_s) && duzu(k).trimmed() == etiket));
                etiketli_[k] = e;
            }
        }
        return etiketli_[i];
    }

    // Kullanıcının, notun satırı olabilecek yazı bloğu mu? Serbest kalanlar: yazı olmayan ya da düzenleme metniyle
    // gösterilemeyen bloklar (soluk başlıklar dahil), sürüm başlıkları, "Anytype'ta eklendi" etiketi ve ardındakiler.
    bool katilabilir(int i) const
    {
        if (okurun_.contains(agac_.b[i].id) || !NotBloklari::metin(QJsonArray{ham_[i]})) return false;
        const QString d = duzu(i);
        for (const QString& b : {ONCEKI_SURUM, OKURDAKI_SURUM})
            if (d.startsWith(b + u" · "_s)) return false;
        return !etiketli(i);
    }

    // Kayıtlı satır kısalmışsa (Anytype'ta Enter'la bölünmüş), eksilen parçayı taşıyan bitişik bloklar, satırdan dışa doğru.
    // Parçanın tamamı bulunamazsa boş. Kaydın eski metni Okur'daki nottur.
    QList<int> bolunmeParcalari(const EslemeKaydi::Not& kn, const OkurNotu& okur, int satir, int yon) const
    {
        const QString& m = okur.isaret.notMetni;
        const QString& id = agac_.b[satir].id;
        if (okur.silindi || (kn.duzOzet.isEmpty() ? okur.hlc > kn.hlc : kn.duzOzet != NotBloklari::duzOzet(m))) return {};
        QStringList satirlar = m.split(u'\n');
        QString eski;
        if (satirlar.size() == kn.bloklar.size()) {
            eski = sikisik(satirlar.value(kn.bloklar.indexOf(id)));
        } else if (id == (yon > 0 ? kn.bloklar.last() : kn.bloklar.first())) {
            satirlar.removeIf([](const QString& l) { return l.trimmed().isEmpty(); });
            if (!satirlar.isEmpty()) eski = sikisik(yon > 0 ? satirlar.last() : satirlar.first());
        }
        const QString kalan = sikisik(duzu(satir));
        if (kalan.size() >= eski.size() || !(yon > 0 ? eski.startsWith(kalan) : eski.endsWith(kalan))) return {};
        QString eksik = yon > 0 ? eski.mid(kalan.size()) : eski.left(eski.size() - kalan.size());
        QList<int> l;
        for (int i = agac_.kardes(satir, yon); i >= 0 && !eksik.isEmpty(); i = agac_.kardes(i, yon)) {
            if (!katilabilir(i) || eskiKomsu(kn, i)) return {};
            const QString p = sikisik(duzu(i));
            if (p.isEmpty()) return {};
            l << i;
            // Kullanıcı bölünen parçanın ucuna eklemiş de olabilir; çok kısa parçada bu rastlantı sayılır.
            if (p == eksik || (eksik.size() >= 4 && (yon > 0 ? p.startsWith(eksik) : p.endsWith(eksik)))) return l;
            if (!(yon > 0 ? eksik.startsWith(p) : eksik.endsWith(p))) return {};
            eksik = yon > 0 ? eksik.mid(p.size()) : eksik.left(eksik.size() - p.size());
        }
        return {};
    }

    // Notun ucundaki satıra bitişik, son eşitlemeden sonra belirmiş yazı blokları (kayıtlı komşuya, ilk boş satıra ya da
    // katılamayan bloğa kadar); komşu bilinmiyorsa yalnız bölünen satırın parçaları. Arada başka bir eski blok duruyorsa not ya
    // da komşusu onun üzerinden taşınmıştır: hiçbiri yeni değildir.
    QList<int> bitisikler(const EslemeKaydi::Not& kn, const OkurNotu& okur, int satir, int yon) const
    {
        QList<int> l;
        const auto ara = komsuyaKadar(agac_, satir, yon, kn.komsu.value(yon > 0, EslemeKaydi::BILINMEYEN_KOMSU));
        if (ara && !eskiKomsuVar(kn, *ara))
            for (const int i : *ara) {
                if (!katilabilir(i) || duzu(i).trimmed().isEmpty()) break;
                l << i;
            }
        const QList<int> parcalar = bolunmeParcalari(kn, okur, satir, yon);
        // İki notun arasındaki yeni satır üstteki notundur; alttaki notun bölünen satırının parçası değilse.
        const int otesi = agac_.kardes(l.isEmpty() ? satir : l.last(), yon);
        if (const QString baska = otesi < 0 ? QString() : notBlogu_.value(agac_.b[otesi].id); !l.isEmpty() && !baska.isEmpty()) {
            if (yon < 0) {
                l.clear();
            } else if (const auto o = b_.oku(baska); o && parcalar.isEmpty()) {
                const QList<int> onun = bolunmeParcalari(kayit_.notlar.value(baska), *o, otesi, -1);
                l.removeIf([&](int i) { return onun.contains(i); });
            }
        }
        return l.size() >= parcalar.size() ? l : parcalar;
    }

    bool eskiKomsu(const EslemeKaydi::Not& kn, int i) const
    {
        return kn.komsu.contains(agac_.b[i].id) || kn.ote.contains(agac_.b[i].id);
    }
    bool eskiKomsuVar(const EslemeKaydi::Not& kn, const QList<int>& ara) const
    {
        return std::any_of(ara.begin(), ara.end(), [&](int i) { return eskiKomsu(kn, i); });
    }

    // Notun ardışık iki satırı ve aralarındaki yabancı bloklar.
    struct Aralik {
        QString ust, alt;
        QList<int> bloklar;
        bool yaziVar = false;    // katılabilecek blok var
        bool baskaOkur = false;  // başka bir Okur bloğu var
    };
    QList<Aralik> araliklar(const QList<int>& satirlar) const
    {
        QList<Aralik> l;
        for (qsizetype k = 0; k + 1 < satirlar.size(); ++k) {
            Aralik a;
            a.ust = agac_.b[satirlar[k]].id;
            a.alt = agac_.b[satirlar[k + 1]].id;
            for (int i = agac_.kardes(satirlar[k], 1); i >= 0 && i != satirlar[k + 1]; i = agac_.kardes(i, 1)) {
                a.bloklar << i;
                a.baskaOkur = a.baskaOkur || okurun_.contains(agac_.b[i].id);
                a.yaziVar = a.yaziVar || katilabilir(i);
            }
            if (!a.bloklar.isEmpty()) l << a;
        }
        return l;
    }

    // Anytype'ta nota eklenmiş satırları `yerler`e katar. Dönen: katılanların, Okur'un bölünen satırından kopmuş olanları.
    QStringList satirlariKat(const EslemeKaydi::Not& kn, const OkurNotu& okur, QList<int>* yerler) const
    {
        // Sahibi bilinmeyen Okur bloğu olabilir: hiçbir blok kullanıcının diye katılmaz.
        if (eklemeBelirsiz_ || kayit_.eksikParca) return {};
        const QList<int> satirlar = notSatirlari(agac_, kn.bloklar);
        const QList<Aralik> ara = araliklar(satirlar);
        // Kayıttaki serbest aralıklardan biri bulunamıyorsa (satırlar taşınmış, aradaki yazı silinmiş) hangi yazının eski
        // olduğu bilinmez: bu kez hiçbiri katılmaz.
        bool tasindi = false;
        auto ayni = [&](const Aralik& a, qsizetype k) { return a.ust == kn.serbest[k] && a.alt == kn.serbest[k + 1]; };
        for (qsizetype k = 0; k + 1 < kn.serbest.size(); k += 2)
            tasindi = tasindi || std::none_of(ara.begin(), ara.end(), [&](const Aralik& a) { return (a.yaziVar || a.baskaOkur) && ayni(a, k); });
        if (tasindi) return {};
        QList<int> l;
        for (const Aralik& a : ara) {
            // Notun iki satırı arasındaki her yazı bloğu; arada başka bir Okur bloğu ya da eski komşu yoksa.
            bool katilmaz = a.baskaOkur || eskiKomsuVar(kn, a.bloklar);
            for (qsizetype k = 0; k + 1 < kn.serbest.size(); k += 2) katilmaz = katilmaz || ayni(a, k);
            if (katilmaz) continue;
            for (const int i : a.bloklar)
                if (katilabilir(i)) l << i;
        }
        if (!satirBelirsiz_) l << bitisikler(kn, okur, satirlar.first(), -1) << bitisikler(kn, okur, satirlar.last(), 1);
        *yerler << l;
        std::sort(yerler->begin(), yerler->end());
        yerler->erase(std::unique(yerler->begin(), yerler->end()), yerler->end());
        const QSet<int> katilan(l.begin(), l.end());
        const QSet<QString> kendi(kn.kendi.begin(), kn.kendi.end());
        // Gezinme sırasıyla (QSet sırası koşudan koşuya değişir; Android'in LinkedHashSet'iyle aynı sıra).
        QStringList bolunen;
        for (const int satir : satirlar)
            for (const int yon : {-1, 1}) {
                if (!kendi.contains(agac_.b[satir].id) || !katilan.contains(agac_.kardes(satir, yon))) continue;
                for (const int i : bolunmeParcalari(kn, okur, satir, yon))
                    if (katilan.contains(i) && !bolunen.contains(agac_.b[i].id)) bolunen << agac_.b[i].id;
            }
        return bolunen;
    }

    // Blok yazıldıysa sayfa yeniden okunur: özet motorun okuttuğu biçimden alınır (R14). Arada başkası yazdıysa (etag farklı)
    // beklenen özet kalır; onun değişikliği bizimki sanılmasın. Ele alınan notların komşuları öğrenilir.
    void geriOku()
    {
        bool taze = !yazildi_;
        if (yazildi_ && !etag_.isEmpty()) {
            QString h;
            const auto okunan = hedef_.oku(&h);
            const QJsonObject nesne = okunan ? nesneGovdesi(*okunan) : QJsonObject();
            if (okunan && okunan->value(u"etag"_s).toString(nesne.value(u"etag"_s).toString()) == etag_) {
                ham_ = nesne.value(u"blocks"_s).toArray();
                agac_ = Agac(ham_);
                etiketli_.clear();
                taze = true;
            }
        }
        taze_ = taze;
        if (eklemeBelirsiz_ || kayit_.eksikParca) return;
        for (auto it = kayit_.notlar.begin(); it != kayit_.notlar.end(); ++it) {
            const QString& n = it.key();
            // Tanınamayan yarım eklemenin ya da silinen nottan kalan satırı sonradan hiçbir nota yeni diye katılmasın: yanındaki
            // ele alınmamış notlarda da bugünkü komşular eskidir.
            const bool yeniden = satirBelirsiz_
                || std::any_of(it->komsu.begin(), it->komsu.end(), [&](const QString& id) { return birakilan_.contains(id); });
            if (!yeniden && !islenen_.contains(n)) continue;
            if (!taze) {
                if (yeniden) it->komsu.clear();
                continue;
            }
            QList<int> yerler;
            for (const QString& id : std::as_const(it->bloklar))
                if (const int i = agac_.bul(id); i >= 0) yerler << i;
            if (yerler.isEmpty()) continue;
            std::sort(yerler.begin(), yerler.end());
            // Bloğu eksikse fark sonraki taramada görülsün.
            if (yazildi_ && islenen_.contains(n) && yerler.size() == it->bloklar.size()) {
                QJsonArray icerik;
                for (const int i : std::as_const(yerler)) icerik << ham_[i];
                it->ozet = NotBloklari::ozet(icerik);
            }
            const QList<int> satirlar = notSatirlari(agac_, it->bloklar);
            it->komsu = {yeniKomsu(*it, satirlar.first(), -1), yeniKomsu(*it, satirlar.last(), 1)};
            it->ote = {otesi(it->komsu[0], -1), otesi(it->komsu[1], 1)};
            if (it->ote == QStringList{QString(), QString()}) it->ote.clear();
            if (!islenen_.contains(n)) continue;
            it->serbest.clear();
            for (const Aralik& a : araliklar(satirlar))
                if (a.yaziVar || a.baskaOkur) it->serbest << a.ust << a.alt;
        }
        if (!satirBelirsiz_) return;
        for (const QString& n : niyetler_.keys()) {   // komşular eski sayıldı: ekleme artık aranmaz
            QJsonObject y = niyetler_.value(n).toObject();
            for (const QString& a : {u"t"_s, u"u"_s, u"s"_s}) y.remove(a);
            niyetler_[n] = y;
        }
    }

    // Komşunun ötesindeki ilk dolu yazı bloğu. Uzağa bakılmaz: sayfanın sonuna yazılan her paragraf bütün notların kaydını
    // değiştirmesin.
    QString otesi(const QString& komsu, int yon) const
    {
        int i = agac_.bul(komsu);
        for (int k = 0; k < OTE_SINIRI && i >= 0; ++k) {
            i = agac_.kardes(i, yon);
            if (i >= 0 && katilabilir(i) && !duzu(i).trimmed().isEmpty()) return agac_.b[i].id;
        }
        return {};
    }

    // Enter'la açılmış, henüz doldurulmamış yeni satır eski komşu sayılmaz (dolunca nota katılır); ötesindeki ilk dolu blok
    // ise eskidir: boş satır silinse ya da dolsa da serbest kalır.
    QString yeniKomsu(const EslemeKaydi::Not& kn, int satir, int yon) const
    {
        const QString eski = kn.komsu.value(yon > 0, EslemeKaydi::BILINMEYEN_KOMSU);
        int i = agac_.kardes(satir, yon);
        if (komsuyaKadar(agac_, satir, yon, eski))
            while (i >= 0 && agac_.b[i].id != eski && katilabilir(i) && duzu(i).trimmed().isEmpty()) i = agac_.kardes(i, yon);
        return i < 0 ? QString() : agac_.b[i].id;
    }

    QString defterOku(const QString& ad) const { return b_.defter.oku ? b_.defter.oku(ad) : QString(); }
    void defterYaz(const QString& ad, const QString& deger) const
    {
        if (b_.defter.yaz) b_.defter.yaz(ad, deger);
    }
    void niyetleriYaz() const
    {
        defterYaz(NIYET, niyetler_.isEmpty() ? QString() : QString::fromUtf8(QJsonDocument(niyetler_).toJson(QJsonDocument::Compact)));
    }
    // A2-37: kapı kapalı ve tarama sürebilir: Anytype'a yazılacak olan bekletilir (hata değil).
    bool kapiBekletir() const { return b_.yazimIzni && !b_.yazimIzni() && yerelSurer(); }
    bool yerelSurer() const { return tarama_ && b_.yerelSurebilir && b_.yerelSurebilir(); }
    bool izinVar() const
    {
        if (!b_.yazimIzni || b_.yazimIzni()) return true;
        if (hata_) *hata_ = IZIN_YOK;
        return false;
    }

    void kayittanCikar(const QString& n)
    {
        kayit_.notlar.remove(n);
        for (auto* l : {&kayit_.bolumler, &kayit_.eski})
            for (auto& b : *l) b.notlar.removeAll(n);
        sahipleriKur();
        sonuc_->sayfaYaz = true;
    }

    // Kayıttaki notun hiçbir bloğu sayfada değil.
    bool bloksuzNot(const NotIsi& x)
    {
        // İki tarafta da yok; ya da kayıtta hiç bloğu yazılı değil (silindiği söylenemez, sayfaya yeniden eklenir).
        if (!x.okurYazisi || kayit_.notlar.value(x.n).bloklar.isEmpty()) {
            kayittanCikar(x.n);
            sonuc_->sayfadaYok = x.duzenleme && !x.okur.silindi;
            return true;
        }
        // Sağlam okunmuş bir sayfada, bölümü yerindeyken mi kaybolmuş? Notu hiçbir bölüm anmıyorsa bilinemez.
        bool anan = false, kayip = false;
        for (const auto& b : std::as_const(kayit_.bolumler))
            if (b.notlar.contains(x.n)) (agac_.bul(b.toggle) >= 0 ? anan : kayip) = true;
        if (kayit_.eksikParca || eklemeBelirsiz_ || !anan || kayip) {
            sonuc_->sayfaYaz = true;   // SayfaYazici bölümü ve notu geri koyar
            sonuc_->sayfadaYok = x.duzenleme != nullptr;
            return true;
        }
        if (x.duzenleme || x.okurDegisti) {
            // Anytype'ta silinmiş ama Okur'da sonradan yazılmış: not geri eklenir.
            kayittanCikar(x.n);
            sonuc_->sayfadaYok = x.duzenleme != nullptr;
            return true;
        }
        if (etag_.isEmpty()) return true;   // silme koşullu yazım ister
        Silinecek y{x.n, x.okur.hlc};
        if (kapiBekletir()) {
            // R2-m1: kapı kapalı; çöpe atılan sayfayı motorun reddeden If-Match'li kayıt yazımı yok, "is_archived" ise okunuşta
            // gecikebilir. Not ancak SILME_GOZLEMI_MS sonraki bir okumada (sayfa çöpte değilken) hâlâ yoksa silinir.
            if (!ikinciGozlem(x.n, x.okur.hlc)) return true;   // kayıt olduğu gibi: not sonraki okumada yeniden görülür
        } else {
            y.tekGozlem = true;
        }
        y.kayit = kayit_.notlar.value(x.n);
        for (auto* l : {&kayit_.bolumler, &kayit_.eski})
            for (qsizetype i = 0; i < l->size(); ++i)
                for (qsizetype j = 0; j < l->at(i).notlar.size(); ++j)
                    if (l->at(i).notlar[j] == x.n) y.yerleri << Silinecek::Yer{l == &kayit_.eski, i, j};
        silinecekler_ << y;   // kayıt yazılınca (kaydiYaz)
        kayittanCikar(x.n);
        return true;
    }

    // Anytype'ta bloğu kalmamış notun gözlemi: SILME_GOZLEMI_MS önce de yok görülmüşse true; değilse bu gözlem yazılır.
    bool ikinciGozlem(const QString& n, const QString& hlc)
    {
        const QJsonObject g = eskiGozlem_.value(n).toObject();
        const qint64 ilk = g.value(u"h"_s).toString() == hlc ? std::min(g.value(u"z"_s).toInteger(simdi_), simdi_) : simdi_;
        if (simdi_ - ilk >= NotEsitleyici::SILME_GOZLEMI_MS) return true;
        yeniGozlem_[n] = QJsonObject{{u"h"_s, hlc}, {u"z"_s, ilk}};
        return false;
    }

    // A2-53: kapı, tek gözlemle verilen silme kararından sonra kapandı; silmeyi koruyacak If-Match'li kayıt yazımı yok. Karar
    // gözleme döner: not kayda eski yerine geri konur, iş sürer.
    void silmeleriGozlemeCevir()
    {
        for (qsizetype i = silinecekler_.size() - 1; i >= 0; --i) {   // sondan: çıkarıldıkları sıranın tersi
            const Silinecek s = silinecekler_[i];
            if (!s.tekGozlem || ikinciGozlem(s.n, s.hlc)) continue;
            kayit_.notlar.insert(s.n, s.kayit);
            for (const Silinecek::Yer& y : s.yerleri) {
                QStringList& l = (y.eski ? kayit_.eski : kayit_.bolumler)[y.bolum].notlar;
                l.insert(std::min(y.sira, l.size()), s.n);
            }
            silinecekler_.removeAt(i);
        }
        sahipleriKur();
    }

    QString surumOzeti(int i) const
    {
        const QJsonObject b = ham_[i].toObject();
        return EslemeKaydi::metinOzeti(b.value(u"type"_s).toString() + u'\x1f' + b.value(u"text"_s).toString() + u'\x1f'
            + (b.value(u"checked"_s).toBool() ? u"1"_s : u"0"_s));
    }

    // Geri okunan sayfada: yeni sürüm bloklarının özeti, sayfadan kalkmışların kaydı silinir. Sayfa taze okunmadıysa beklenir.
    void surumleriGuncelle()
    {
        if (!taze_) return;
        for (auto& kn : kayit_.notlar)
            for (auto it = kn.surum.begin(); it != kn.surum.end();) {
                const int i = agac_.bul(it.key());
                if (i < 0) {
                    it = kn.surum.erase(it);
                    continue;
                }
                if (*it == SURUM_BILINMIYOR) *it = surumOzeti(i);
                ++it;
            }
    }

    // Notun Okur'un yazıp kullanıcının değiştirmediği sürüm blokları: her grubun (başlık ve altındakiler) bütünü bilinip
    // değişmemişse silinir, alttan üste (alt ağaç silme yok). Kullanıcının eklediği ya da değiştirdiği satırı olan grup kalır;
    // bir notun yanına taşınıp o nota katılmış satır da artık o notundur.
    QList<QJsonObject> surumSilmeleri(const QString& n) const
    {
        const QMap<QString, QString>& surum = kayit_.notlar.value(n).surum;
        const auto degismemis = [&](int i) {
            if (notBlogu_.contains(agac_.b[i].id)) return false;
            const QString o = surum.value(agac_.b[i].id);
            return !o.isEmpty() && o != SURUM_BILINMIYOR && o == surumOzeti(i);
        };
        QList<QJsonObject> l;
        for (auto it = surum.cbegin(); it != surum.cend(); ++it) {
            const int i = agac_.bul(it.key());
            if (i < 0) continue;
            const int e = agac_.b[i].ebeveyn;
            if (e >= 0 && surum.contains(agac_.b[e].id)) continue;   // kökü ayrıca ele alınır
            QList<int> grup{i};
            for (int j = i + 1; j < ham_.size() && altinda(j, i); ++j) grup << j;
            if (!std::all_of(grup.cbegin(), grup.cend(), degismemis)) continue;
            for (auto g = grup.crbegin(); g != grup.crend(); ++g) l << QJsonObject{{OP, u"delete_block"_s}, {ID, agac_.b[*g].id}};
        }
        return l;
    }

    // Notun son bloğunun altına soluk başlıklı sürüm bloğu; aynısı zaten oradaysa boş. 255 satırdan uzunu birden çok başlıkla.
    QList<QJsonObject> surumIslemleri(const QList<int>& yerler, const QString& baslik, const QString& ad, qint64 zaman,
        const QJsonArray& eski) const
    {
        const int son = yerler.last();
        const QSet<QString> okurun = kayit_.kimlikler();
        QStringList duranlar;   // notun ardındaki aynı başlıklı blokların içerik özetleri
        const QString onEk = u"%1 · %2 · "_s.arg(baslik, ad);
        const QList<int>& kardesler = agac_.kardesler(son);
        for (qsizetype k = kardesler.indexOf(son) + 1; k < kardesler.size(); ++k) {
            const int i = kardesler[k];
            if (okurun.contains(agac_.b[i].id)) {
                if (yerler.contains(i)) continue;
                break;
            }
            if (!NotBloklari::duzMetin(QJsonArray{ham_[i]}).startsWith(onEk)) continue;
            QJsonArray cocuklar;
            for (int j = i + 1; j < ham_.size() && altinda(j, i); ++j) cocuklar << ham_[j];
            duranlar << NotBloklari::ozet(cocuklar);
        }
        QList<QJsonObject> l;
        constexpr int PARCA = SayfaYazici::BLOK_SINIRI - 1;
        for (qsizetype a = 0; a < eski.size(); a += PARCA) {
            QJsonArray parca;
            for (qsizetype k = a; k < std::min<qsizetype>(a + PARCA, eski.size()); ++k) parca << eski[k];
            const QJsonArray bloklar = NotEsitleyici::surumBloklari(baslik, ad, zaman, parca);
            QJsonArray cocuklar;
            for (qsizetype k = 1; k < bloklar.size(); ++k) {
                QJsonObject o = bloklar[k].toObject();
                o[u"indent"_s] = o.take(u"relative_indent"_s);
                cocuklar << o;
            }
            if (duranlar.contains(NotBloklari::ozet(cocuklar))) continue;
            // Hepsi aynı bloğun ardına: sonra gelen öne düşer.
            l.prepend(QJsonObject{{OP, u"insert_blocks"_s}, {u"after"_s, agac_.b[son].id}, {u"blocks"_s, bloklar}});
        }
        return l;
    }

    bool altinda(int i, int ata) const
    {
        for (int e = agac_.b[i].ebeveyn; e >= 0; e = agac_.b[e].ebeveyn)
            if (e == ata) return true;
        return false;
    }

    // Notun bloklarını `hedefler`e çevirecek işlemler. duz: yalnız yazı karşılaştırılır ve yazılır (blok türü, kutu kalır).
    // Zemin burada yazılmaz (P45): yeni satırın zeminini zeminiTazele ayrı işlemle koyar ve kayda geçirir.
    NotYazimi planla(const QList<int>& yerler, const QJsonArray& hedefler, bool duz) const
    {
        auto anahtar = [&](const QJsonObject& o) {
            if (duz) return NotBloklari::duzMetin(QJsonArray{o});
            QJsonObject x = o;
            x.remove(u"indent"_s);
            return NotBloklari::ozet(QJsonArray{x});
        };
        QStringList a, h;
        for (const int i : yerler) a << anahtar(ham_[i].toObject());
        for (const QJsonValue& v : hedefler) h << anahtar(v.toObject());
        NotYazimi y;
        QList<QJsonObject> eklemeler, guncellemeler, silmeler;
        QSet<int> silinecek;
        auto mevcut = [&](int k) { return NotYazimi::Satir{agac_.b[yerler[k]].id, ham_[yerler[k]].toObject()}; };
        auto aralik = [&](int i, int iSon, int j, int jSon) {
            for (; i < iSon && j < jSon; ++i, ++j) {
                NotYazimi::Satir s = mevcut(i);
                const QJsonObject t = hedefler[j].toObject();
                QJsonObject set{{u"text"_s, t.value(u"text"_s)}};
                if (!duz) {
                    const QString tur = t.value(u"type"_s).toString();
                    if (tur != s.blok.value(u"type"_s).toString()) set[u"type"_s] = tur;
                    if (tur == u"checkbox"_s)
                        set[u"checked"_s] = t.value(u"checked"_s).toBool();
                    else if (s.blok.value(u"type"_s).toString() == u"checkbox"_s)
                        set[u"checked"_s] = QJsonValue::Null;   // kalan `checked`i motor başka türde reddeder
                }
                for (auto it = set.begin(); it != set.end(); ++it) s.blok[it.key()] = it.value();
                guncellemeler << QJsonObject{{OP, u"update_block"_s}, {ID, s.id}, {u"set"_s, set}};
                y.satirlar << s;
            }
            if (j < jSon) {
                // Önceki not bloğunun ardına; notun başına ekleniyorsa ilk bloğun önüne.
                const QJsonObject capa = i > 0 ? QJsonObject{{u"after"_s, agac_.b[yerler[i - 1]].id}}
                                               : QJsonObject{{u"before"_s, agac_.b[yerler[0]].id}};
                QList<QJsonObject> parcalar;
                for (; j < jSon; ++j) {
                    if (parcalar.isEmpty() || parcalar.last().value(u"blocks"_s).toArray().size() >= SayfaYazici::BLOK_SINIRI) {
                        QJsonObject op = capa;
                        op[OP] = u"insert_blocks"_s;
                        op[u"blocks"_s] = QJsonArray();
                        parcalar << op;
                    }
                    QJsonArray bl = parcalar.last().value(u"blocks"_s).toArray();
                    NotYazimi::Satir s;
                    const QJsonObject yuk = hedefler[j].toObject();
                    s.blok = yuk;
                    s.blok[u"indent"_s] = ham_[yerler[0]].toObject().value(u"indent"_s).toInt();   // özet için
                    s.islem = int(eklemeler.size() + parcalar.size()) - 1;
                    s.sira = int(bl.size());
                    bl << yuk;
                    parcalar.last()[u"blocks"_s] = bl;
                    y.satirlar << s;
                }
                if (i > 0 && parcalar.size() > 1) {
                    // "after": sonra uygulanan öne düşer, sondan başa gönderilir.
                    const int ilk = int(eklemeler.size()), n = int(parcalar.size());
                    std::reverse(parcalar.begin(), parcalar.end());
                    for (auto& s : y.satirlar)
                        if (s.islem >= ilk) s.islem = ilk + (n - 1 - (s.islem - ilk));
                }
                eklemeler << parcalar;
            }
            for (; i < iSon; ++i) {
                NotYazimi::Satir s = mevcut(i);
                s.silinir = true;
                silinecek.insert(yerler[i]);
                y.satirlar << s;
            }
        };
        int i = 0, j = 0;
        for (const auto& [x, z] : ortakDizi(a, h)) {
            aralik(i, x, j, z);
            y.satirlar << mevcut(x);
            i = x + 1;
            j = z + 1;
        }
        aralik(i, int(a.size()), j, int(h.size()));
        // Silme aşağıdan yukarı; altında kullanıcının bloğu olan satır silinmez, boşaltılıp kullanıcıya bırakılır.
        for (qsizetype k = y.satirlar.size() - 1; k >= 0; --k) {
            NotYazimi::Satir& s = y.satirlar[k];
            if (!s.silinir) continue;
            const int yer = agac_.bul(s.id);
            const QList<int>& c = agac_.cocuklar[yer];
            if (std::all_of(c.begin(), c.end(), [&](int x) { return silinecek.contains(x); })) {
                silmeler << QJsonObject{{OP, u"delete_block"_s}, {ID, s.id}};
                continue;
            }
            silinecek.remove(yer);
            s.silinir = false;
            s.kayittanDuser = true;
            guncellemeler << QJsonObject{{OP, u"update_block"_s}, {ID, s.id}, {u"set"_s, QJsonObject{{u"text"_s, QString()}}}};
        }
        y.islemler = eklemeler + guncellemeler + silmeler;
        return y;
    }

    // `ekler` (sürüm blokları) ve notun işlemleri, If-Match ile; belge büyükse birden çok PATCH. Her PATCH'ten önce beklenen
    // sonuç deftere yazılır: kesilirse sonraki iş kendi yazdığını kullanıcının değişikliği sanmaz.
    bool yaz(const QString& n, NotYazimi y, const QList<QJsonObject>& ekler, const QString& simdikiOzet, QString* yeniOzet = nullptr)
    {
        const int ekSayisi = int(ekler.size());
        const QList<QJsonObject> hepsi = ekler + y.islemler;
        if (yeniOzet) *yeniOzet = simdikiOzet;
        if (hepsi.isEmpty()) return true;
        if (kapiBekletir()) {
            // A2-37: bu notun Anytype'a yazımı kapıyı bekler; notun kaydı olduğu gibi kalır (notuEsitle), tarama sürer.
            ertelendi_ = bekletildi_ = true;
            sonuc_->kayitBekliyor = true;
            return true;
        }
        if (harcanan_ > 0 && harcanan_ + hepsi.size() > butce_) {
            ertelendi_ = true;
            sonuc_->devamVar = true;
            return true;
        }
        harcanan_ += int(hepsi.size());
        const QString kayitOzeti = kayit_.notlar.value(n).ozet;   // niyet yalnız bu kaydın üstüne geçerli
        QHash<QString, int> sirasi;   // güncellenen/silinen blok → işlemin sırası
        for (int k = 0; k < hepsi.size(); ++k)
            if (hepsi[k].contains(ID)) sirasi.insert(hepsi[k].value(ID).toString(), k);
        // `biten` işlem uygulandığında notun kimliği bilinen blokları; `eklenen`: yanıtı henüz gelmemiş eklemeler de.
        // `uclar`: ilk ve son bilinen bloğun dışında kalan eklemeler.
        auto durum = [&](int biten, QJsonArray* kimlikler, bool eklenen = false, std::pair<int, int>* uclar = nullptr) {
            QJsonArray l;
            int bas = 0, son = 0;
            bool bilinen = false;
            for (const auto& s : std::as_const(y.satirlar)) {
                if (s.id.isEmpty()) {
                    if (!eklenen || s.islem + ekSayisi >= biten) continue;
                    l << s.blok;
                    ++(bilinen ? son : bas);
                    continue;
                }
                const int k = sirasi.value(s.id, -1);
                const bool uygulandi = k >= 0 && k < biten;
                if (uygulandi && (s.silinir || s.kayittanDuser)) continue;
                l << (uygulandi || k < 0 ? QJsonValue(s.blok) : ham_[agac_.bul(s.id)]);
                if (kimlikler) *kimlikler << s.id;
                bilinen = true;
                son = 0;
            }
            if (uclar) *uclar = {bas, son};
            return NotBloklari::ozet(l);
        };
        const int boy = SayfaYazici::paketBoyu(int(ham_.size()) + SayfaYazici::BLOK_SINIRI);
        for (int bas = 0; bas < hepsi.size();) {
            if (!izinVar()) return false;
            QJsonArray paket;
            int son = bas;
            for (; son < hepsi.size() && paket.size() < boy; ++son) paket << hepsi[son];
            const QJsonValue oncekiNiyet = niyetler_.value(n);
            if (!y.satirlar.isEmpty()) {
                QJsonArray kimlikler;
                std::pair<int, int> uclar;
                const QString simdi = durum(bas, &kimlikler);
                QJsonObject niyet{{u"z"_s, durum(son, nullptr)}, {u"t"_s, durum(son, nullptr, true, &uclar)}, {u"b"_s, kimlikler},
                    {u"k"_s, QJsonArray::fromStringList(kayit_.notlar[n].kendi)}, {u"u"_s, uclar.first}, {u"s"_s, uclar.second},
                    {u"e"_s, kayitOzeti}};
                if (bas > 0) niyet[u"o"_s] = simdi;
                niyetler_[n] = niyet;
                niyetleriYaz();
            }
            QString h;
            const auto yanit = hedef_.yamalaKosullu(paket, etag_, &h);
            if (!yanit) {
                if (!y.satirlar.isEmpty() && AnytypeIstemcisi::uygulanmadigiKesin(h)) {
                    niyetler_[n] = oncekiNiyet;   // tanımsızsa çıkar
                    niyetleriYaz();
                }
                if (hata_) *hata_ = h;
                sonHata_ = h;
                return false;
            }
            etag_ = yanit->value(u"etag"_s).toString();
            yazildi_ = true;
            const QJsonObject olusan = yanit->value(u"created_blocks"_s).toObject();
            // Bu paketteki sürüm eklemelerinin blokları Okur'undur (özetleri kaydiYaz geri okunan hâlden çıkarır).
            for (int k = bas; k < std::min(son, ekSayisi); ++k) {
                if (hepsi[k].value(OP).toString() != u"insert_blocks"_s) continue;
                for (qsizetype j = 0; j < hepsi[k].value(u"blocks"_s).toArray().size(); ++j)
                    if (const QString id = olusan.value(u"ops[%1].blocks[%2]"_s.arg(k - bas).arg(j)).toString(); !id.isEmpty())
                        kayit_.notlar[n].surum.insert(id, SURUM_BILINMIYOR);
            }
            for (auto& s : y.satirlar) {
                const int k = s.islem + ekSayisi;
                if (s.islem < 0 || k < bas || k >= son) continue;
                s.id = olusan.value(u"ops[%1].blocks[%2]"_s.arg(k - bas).arg(s.sira)).toString();
                if (s.id.isEmpty()) {
                    if (hata_) *hata_ = u"not yazımı: yanıtta eklenen bloğun kimliği yok"_s;
                    return false;
                }
                kayit_.notlar[n].kendi << s.id;
            }
            if (!y.satirlar.isEmpty()) {
                QJsonArray kimlikler;
                const QString z = durum(son, &kimlikler);
                niyetler_[n] = QJsonObject{{u"z"_s, z}, {u"b"_s, kimlikler}, {u"k"_s, QJsonArray::fromStringList(kayit_.notlar[n].kendi)},
                    {u"e"_s, kayitOzeti}};
                niyetleriYaz();
                if (yeniOzet) *yeniOzet = z;
                QStringList l;
                for (const QJsonValue& v : std::as_const(kimlikler)) l << v.toString();
                kayit_.notlar[n].bloklar = l;
            }
            bas = son;
        }
        return true;
    }

    const bool tarama_;   // düzenlemesiz iş (kitap_cek): kapı kapalıyken Okur'a inenler yerelde uygulanabilir (A2-37)
    SayfaHedefi& hedef_;
    const NotEsitleyici::Baglam& b_;
    QJsonObject nesne_;
    QJsonArray ham_;
    Agac agac_;
    EslemeKaydi kayit_;
    NotEsitleyici::Sonuc* sonuc_;
    QString* hata_;
    QString etag_;
    QString sonHata_;   // yaz'ın son düşen PATCH'inin hatası (zeminiTazele ret mi diye bakar)
    qint64 degisme_ = 0, simdi_ = 0;
    // not → {"z": yazımdan sonraki özet, "b": [kimliği bilinen bloklar], "k": [Okur'unkiler], "e": kaydın o zamanki özeti}; yanıt gelene kadar
    // ayrıca "t": eklenenlerle özet, "u"/"s": notun başına/sonuna eklenen satır sayısı, "o": bir önceki PATCH'ten sonraki özet.
    QJsonObject niyetler_;
    QHash<QString, QString> niyetSahibi_;   // yarım kalan işlerin blokları → notu
    QSet<QString> okurun_;               // kayıttaki ve niyetlerdeki bütün bloklar
    QHash<QString, QString> notBlogu_;   // blok → notu
    mutable QList<bool> etiketli_;       // boş: hesaplanacak
    QSet<QString> islenen_;
    QSet<QString> birakilan_;            // bu işte kayıttan çıkan notların blokları
    // Anytype'ta silinmiş not: kayıttan çıkarıldı, Okur'da kayıt yazılınca silinir.
    struct Silinecek {
        struct Yer {
            bool eski;   // EslemeKaydi::eski'de mi (değilse bolumler)
            qsizetype bolum, sira;
        };
        QString n, hlc;   // beklenen Okur HLC'si
        bool tekGozlem = false;   // kapı açıkken karar verildi: kayıt yazılmadan silinmez (A2-53)
        EslemeKaydi::Not kayit = {};   // geri konacak hâl
        QList<Yer> yerleri = {};
    };
    QList<Silinecek> silinecekler_;
    bool okurBloguVar_ = false, eklemeBelirsiz_ = false, satirBelirsiz_ = false, ertelendi_ = false, beklemez_ = false, yazildi_ = false;
    bool bekletildi_ = false;   // bu notun Anytype'a yazımı kapıyı bekliyor (A2-37); ertelendi_ ile birlikte
    QJsonObject eskiGozlem_, yeniGozlem_;   // R2-m1: silinmesi ikinci okumayı bekleyen notlar (önceki / bu okuma)
    bool taze_ = true;   // ham_, son yazımdan sonraki sayfa
    const QList<NotEsitleyici::OncekiSurum>* oncekiler_ = nullptr;
    int butce_ = 1, harcanan_ = 0;
};

}  // namespace

bool NotEsitleyici::guncel(const OkurNotu& okur, const QString& duzenleme)
{
    const bool yazisi = !okur.silindi && okur.isaret.notlu();
    if (duzenleme.trimmed().isEmpty()) return !yazisi;
    return !okur.silindi && NotBloklari::ayniMetin(NotBloklari::duzMetin(NotBloklari::bloklar(duzenleme)), okur.isaret.notMetni);
}

NotEsitleyici::Karar NotEsitleyici::karar(const OkurNotu& okurNotu, const EslemeKaydi::Not& kayit,
    const QJsonArray& anytypeBloklari, qint64 anytypeDegisme)
{
    return kararVer(okurNotu.hlc > kayit.hlc, NotBloklari::ozet(anytypeBloklari) != kayit.ozet, Hlc::ms(okurNotu.hlc),
        anytypeDegisme);
}

NotEsitleyici::Karar NotEsitleyici::karar(const QString& okurHlc, const QString& okurMetni, const EslemeKaydi::Not& kayit,
    const QJsonArray& anytypeBloklari, qint64 anytypeDegisme)
{
    return kararVer(okurHlc > kayit.hlc && NotBloklari::duzOzet(okurMetni) != kayit.duzOzet,
        NotBloklari::ozet(anytypeBloklari) != kayit.ozet, Hlc::ms(okurHlc), anytypeDegisme);
}

QJsonArray NotEsitleyici::surumBloklari(const QString& baslik, const QString& cihazAdi, qint64 zaman, const QJsonArray& eski,
    const QTimeZone& dilim)
{
    const QString tarih = kisa_tarih::dakika(zaman, dilim);
    QJsonArray l{QJsonObject{{u"type"_s, u"paragraph"_s},
        {u"text"_s, u"<font color=\"grey\">%1 · %2 · %3</font>"_s.arg(kacis(baslik), kacis(cihazAdi), kacis(tarih))}}};
    const int girinti = eski.isEmpty() ? 0 : eski[0].toObject().value(u"indent"_s).toInt();
    int onceki = 0;
    for (const QJsonValue& v : eski) {
        const QJsonObject e = v.toObject();
        QJsonObject o;
        static const QStringList yaziTurleri{u"paragraph"_s, u"heading_1"_s, u"heading_2"_s, u"heading_3"_s, u"quote"_s,
            u"bulleted_list_item"_s, u"numbered_list_item"_s, u"checkbox"_s};
        if (yaziTurleri.contains(e.value(u"type"_s).toString())) {
            for (const QString& a : {u"type"_s, u"text"_s, u"checked"_s, u"color"_s, u"background_color"_s})
                if (e.contains(a)) o[a] = e.value(a);
        } else {
            o = QJsonObject{{u"type"_s, u"paragraph"_s}, {u"text"_s, kacis(NotBloklari::duzMetin(QJsonArray{e}))}};
        }
        onceki = std::clamp(e.value(u"indent"_s).toInt() - girinti + 1, 1, onceki + 1);
        o[u"relative_indent"_s] = onceki;
        l << o;
    }
    return l;
}

NotEsitleyici::Baglam NotEsitleyici::depoBaglami(Depo& depo, Hlc& hlc)
{
    Baglam b;
    b.oku = [&depo](const QString& a) -> std::optional<OkurNotu> {
        const auto k = depo.kayit(isaret_ns::NOT, a);
        if (!k) return std::nullopt;
        OkurNotu n;
        n.hlc = k->hlc;
        n.silindi = k->silindi || !k->doc;
        if (k->doc) n.isaret = Isaret::belgeden(a, *k->doc, Hlc::ms(k->hlc));
        return n;
    };
    b.yaz = [&depo, &hlc](const QString& a, const QString& beklenen, const QString& metin) {
        return IsaretYazici(depo, hlc).notMetniYaz(a, beklenen, metin);
    };
    b.sil = [&depo, &hlc](const QString& a, const QString& beklenen) { return IsaretYazici(depo, hlc).notSil(a, beklenen); };
    b.anytypeYazdi = [&depo](const QString& a, const QString& h, qint64 zaman) { defter_kaydi::yazanYaz(depo, a, h, zaman); };
    b.cihaz = hlc.cihaz();
    return b;
}

bool NotEsitleyici::esitle(SayfaHedefi& hedef, const std::optional<Duzenleme>& duzenleme, Sonuc* sonuc, QString* hata)
{
    *sonuc = {};
    const auto okunan = hedef.oku(hata);
    if (!okunan) return false;
    const QJsonObject nesne = nesneGovdesi(*okunan);
    if (arsivde(nesne)) {
        sonuc->sayfadaYok = duzenleme.has_value();   // çöpteki sayfa: hiçbir not silinmez
        return true;
    }
    if (!nesne.value(u"blocks"_s).isArray() || !nesne.value(u"properties"_s).isObject()) {
        if (hata) *hata = u"kitap sayfası eksik okundu (blok ya da özellik yok)"_s;
        return false;
    }
    EslemeKaydi kayit = EslemeKaydi::parcalardan(nesne.value(u"properties"_s).toObject());
    if (kayit.yeniSurum) {
        sonuc->yeniSurum = true;
        if (hata) *hata = SayfaYazici::GUNCELLE_HATASI;
        return false;
    }
    if (kayit.bozuk) {
        sonuc->sayfaYaz = true;   // onarımı SayfaYazici yapar
        sonuc->sayfadaYok = duzenleme.has_value();
        return true;
    }
    // A2-37: kapı kapalıyken uygulanıp yazılamamış kayıt, sayfanın kaydı o zamandan beri değişmediyse geçer (arada gelen
    // çekme kendi indirdiğini Okur'un değişikliği sanmaz; kapı açılınca yazılan en yeni hâldir).
    if (const QJsonObject bekleyen = QJsonDocument::fromJson((b_.defter.oku ? b_.defter.oku(KAYIT_BEKLER) : QString()).toUtf8()).object();
        !kayit.eksikParca && !bekleyen.isEmpty() && bekleyen.value(u"t"_s).toString() == kayit.yaz())
        // Daha yeni bir Okur'un (sürüm düşürüldü) ya da bozuk k taban olmaz: boş kayıt sayılıp sayfanınkini boşaltırdı.
        if (EslemeKaydi k = EslemeKaydi::coz(bekleyen.value(u"k"_s).toString()); !k.bozuk && !k.yeniSurum) kayit = std::move(k);
    if (duzenleme && !kayit.notlar.contains(duzenleme->anahtar)) {
        sonuc->sayfadaYok = true;
        return true;
    }
    Esitleme e(hedef, b_, *okunan, kayit, sonuc, hata, !duzenleme);
    QString ret;   // motorun kalıcı reddi (4xx): öbür notlar sürer, iş yine de bitmiş sayılmaz
    for (const QString& n : duzenleme ? QStringList{duzenleme->anahtar} : QStringList(kayit.notlar.keys())) {
        if (!e.notuEsitle(n, duzenleme && duzenleme->metin ? &*duzenleme->metin : nullptr, duzenleme && !duzenleme->metin,
                duzenleme ? duzenleme->oncekiler : QList<OncekiSurum>())) {
            if (!hata || !AnytypeIstemcisi::uygulanmadigiKesin(*hata) || hata->contains(u"HTTP 409"_s)) return false;
            if (ret.isEmpty()) ret = *hata;
        }
        if (e.ertelendi()) break;
    }
    if (!e.kaydiYaz()) return false;
    sonuc->metinler = e.metinler();
    sonuc->surumler = e.surumler();
    sonuc->sayfadakiler = SayfaYazici::yazilmisBolumler(e.kayit());
    if (!ret.isEmpty()) *hata = ret;
    return ret.isEmpty();
}

QString NotEsitleyici::vurguZemini(const Isaret& isaret)
{
    return vurgusuz(isaret) ? QString() : anytypeRengi(isaret.renk);
}

}  // namespace kelam::anytype
