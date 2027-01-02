#include "arayuz/KelimelerModeli.h"

#include "arayuz/KutuphaneModeli.h"
#include "arayuz/SozlukVekili.h"
#include "arayuz/SureIzleyici.h"
#include "cekirdek/sozluk/PencereSunumu.h"

#include <QDateTime>
#include <QHash>
#include <QLocale>
#include <QSet>
#include <QtConcurrent>

#include <algorithm>

namespace kelam {

namespace {

const QString SITE_TDV = QStringLiteral("tdv");
const QString SITE_KUBBEALTI = QStringLiteral("kubbealti");

bool bosluk(const QString& s)
{
    return s.trimmed().isEmpty();
}

} // namespace

QString kelimeTarihi(qint64 ms)
{
    static const QLocale tr(QLocale::Turkish, QLocale::Turkey);
    return tr.toString(QDateTime::fromMSecsSinceEpoch(ms).date(), QStringLiteral("d MMMM yyyy"));
}

QString tdvUcuncuSatir(qint64 eklenme, int acilis, int notSayisi)
{
    QStringList l{kelimeTarihi(eklenme)};
    if (acilis > 0)
        l << QStringLiteral("TDV %1 kez").arg(acilis);
    if (notSayisi > 0)
        l << QStringLiteral("%1 not").arg(notSayisi);
    return l.join(QStringLiteral(" · "));
}

QString bosDurumMetni(int bolum, const QString& ara)
{
    if (!bosluk(ara))
        return QStringLiteral("Eşleşen kayıt yok");
    return bolum == 0 ? QStringLiteral("Henüz TDV maddesine bakılmadı") : QStringLiteral("Henüz bakılan kelime yok");
}

KelimelerModeli::KelimelerModeli(QObject* ebeveyn) : KelimelerModeli(SozlukVekili::ornek(), ortakKulliyat(), ebeveyn)
{
    sure_ = SureIzleyici::ornek();
    sureyiBildir();
}

KelimelerModeli::KelimelerModeli(SozlukVekili* vekil, std::shared_ptr<const Kulliyat> kulliyat, QObject* ebeveyn)
    : QAbstractListModel(ebeveyn), vekil_(vekil), kulliyat_(std::move(kulliyat))
{
    Q_ASSERT(vekil);
    araZamanlayici_.setSingleShot(true);
    araZamanlayici_.setInterval(ARAMA_GECIKMESI_MS);
    connect(&araZamanlayici_, &QTimer::timeout, this, [this] {
        uygulanan_ = ara_;
        yenile(false);
    });
    connect(vekil, &SozlukVekili::ozetDegisti, this, [this] { yenile(false); });
    yenile(true);
}

KelimelerModeli::~KelimelerModeli()
{
    if (sure_)
        sure_->yuzeyKalkti(this);
}

int KelimelerModeli::rowCount(const QModelIndex& ebeveyn) const
{
    return ebeveyn.isValid() ? 0 : int(satirlar_.size());
}

QVariant KelimelerModeli::data(const QModelIndex& i, int rol) const
{
    if (!checkIndex(i, CheckIndexOption::IndexIsValid | CheckIndexOption::ParentIsInvalid))
        return {};
    const Satir& s = satirlar_.at(i.row());
    switch (rol) {
    case SozcukRol:
        return s.sozcuk;
    case TdvIdRol:
        return s.tdvId;
    case KubbealtiIdRol:
        return s.kubbealtiId;
    case Qt::DisplayRole:
    case BaslikRol:
        return s.baslik;
    case TanimRol:
        return s.tanim;
    case AltRol:
        return s.alt;
    case AcilisRol:
        return s.acilis;
    case NotSayisiRol:
        return s.notSayisi;
    case TdvVarRol:
        return s.tdvVar;
    case BakisSayisiRol:
        return s.bakisSayisi;
    default:
        return {};
    }
}

QHash<int, QByteArray> KelimelerModeli::roleNames() const
{
    return {{SozcukRol, "sozcuk"},   {TdvIdRol, "tdvId"},         {KubbealtiIdRol, "kubbealtiId"},
            {BaslikRol, "baslik"},   {TanimRol, "tanim"},         {AltRol, "alt"},
            {AcilisRol, "acilis"},   {NotSayisiRol, "notSayisi"}, {TdvVarRol, "tdvVar"},
            {BakisSayisiRol, "bakisSayisi"}};
}

void KelimelerModeli::bolumAyarla(int b)
{
    b = b == 1 ? 1 : 0;
    if (b == bolum_)
        return;
    bolum_ = b;
    // Bölümün kayıtlı seçimi yeniden bulunur; yoksa ilk satır. Sıfırlamada kurulan temsilciler geçici -1'i okur:
    // seçim (aynı sayı ve kart olsa da) mutlaka bildirilir.
    secili_ = -1;
    bildirilenSecili_ = -2;
    yenile(true);
    emit degisti();
}

void KelimelerModeli::araAyarla(const QString& a)
{
    if (a == ara_)
        return;
    ara_ = a;
    emit degisti();
    if (a.isEmpty()) {
        // Boşaltma hemen (Android: debounce 0).
        araZamanlayici_.stop();
        if (!uygulanan_.isEmpty()) {
            uygulanan_.clear();
            yenile(false);
        }
        return;
    }
    araZamanlayici_.start();
}

void KelimelerModeli::siralamaAyarla(int s)
{
    s = std::clamp(s, int(Siralama::Eklenme), int(Siralama::EnCok));
    if (s == int(siralama_))
        return;
    siralama_ = Siralama(s);
    yenile(true);   // yeni sıra baştan gösterilir
    emit degisti();
}

QString KelimelerModeli::bosMetin() const
{
    return satirlar_.isEmpty() ? bosDurumMetni(bolum_, uygulanan_) : QString();
}

void KelimelerModeli::seciliAyarla(int satir)
{
    if (satir < -1 || satir >= satirlar_.size())
        return;
    secili_ = satir;
    seciliAnahtar_[bolum_] = satir >= 0 ? satirlar_.at(satir).anahtar : QString();
    seciliYenile();
    if (sure_ && satir >= 0)
        sure_->sozlugeBakildi();   // ekran açılırken kendiliğinden seçilen satıra bakılmış sayılmaz
}

void KelimelerModeli::ustteAyarla(bool ustte)
{
    ustte_ = ustte;
    sureyiBildir();
}

void KelimelerModeli::sureyiBildir()
{
    if (!sure_)
        return;
    if (ustte_)
        sure_->yuzey(this, SureIzleyici::Yuzey{{}, kartMaddesi_});
    else
        sure_->yuzeyKalkti(this);
}

QList<KelimelerModeli::Satir> KelimelerModeli::satirlariKur() const
{
    QList<Satir> l;
    if (!vekil_)
        return l;
    const SozlukOzeti& o = vekil_->ozet();
    if (bolum_ == 0) {
        for (const TdvSatiri& t : tdvSuz(o.tdvListesi(), uygulanan_, siralama_)) {
            Satir s;
            s.anahtar = t.tdvId;
            s.sozcuk = t.sozcuk;
            s.tdvId = t.tdvId;
            s.kubbealtiId = t.kubbealtiId;
            s.baslik = t.baslik;
            s.tanim = t.tanim.simplified();
            s.alt = tdvUcuncuSatir(t.eklenme, t.acilis, t.notSayisi);
            s.acilis = t.acilis;
            s.notSayisi = t.notSayisi;
            s.tdvVar = true;
            l << s;
        }
        return l;
    }
    for (const KelimeSatiri& k : kelimeSuz(o.kelimelerim(), uygulanan_, siralama_)) {
        Satir s;
        s.anahtar = k.sozcuk;
        s.sozcuk = k.sozcuk;
        if (const auto cift = sozcukCifti(k.sozcuk)) {
            s.tdvId = cift->first;
            s.kubbealtiId = cift->second;
        }
        s.baslik = k.gorunen;
        s.tanim = o.sozcukler.value(k.sozcuk).tdvTanim.simplified();
        s.alt = QStringLiteral("Son bakış: ") + kelimeTarihi(k.sonBakis);
        s.acilis = s.tdvId.isEmpty() ? 0 : o.acilis(SITE_TDV, s.tdvId);
        s.notSayisi = k.notSayisi;
        s.bakisSayisi = k.bakisSayisi;
        s.tdvVar = k.tdvVar;
        l << s;
    }
    return l;
}

void KelimelerModeli::yenile(bool sifirla)
{
    const int oncekiSayi = int(satirlar_.size());
    const int oncekiTdv = tdvSayisi_, oncekiKelime = kelimeSayisi_;

    QList<Satir> yeni = satirlariKur();
    if (vekil_) {
        tdvSayisi_ = int(vekil_->ozet().tdvListesi().size());
        kelimeSayisi_ = int(vekil_->ozet().sozcukler.size());
    }

    if (sifirla || satirlar_.isEmpty() || yeni.isEmpty()) {
        if (!(satirlar_.isEmpty() && yeni.isEmpty())) {
            beginResetModel();
            satirlar_ = std::move(yeni);
            endResetModel();
        }
    } else {
        // Artımlı: kaybolanlar çıkar, sonra yeni sıraya göre taşı / ekle / güncelle (liste kayması yerinde kalır).
        QSet<QString> yeniAnahtarlar;
        for (const Satir& s : yeni)
            yeniAnahtarlar.insert(s.anahtar);
        for (int i = int(satirlar_.size()) - 1; i >= 0;) {
            if (yeniAnahtarlar.contains(satirlar_.at(i).anahtar)) {
                --i;
                continue;
            }
            int j = i;
            while (j > 0 && !yeniAnahtarlar.contains(satirlar_.at(j - 1).anahtar))
                --j;
            beginRemoveRows({}, j, i);
            satirlar_.remove(j, i - j + 1);
            endRemoveRows();
            i = j - 1;
        }
        for (int i = 0; i < yeni.size(); ++i) {
            const Satir& y = yeni.at(i);
            if (i < satirlar_.size() && satirlar_.at(i).anahtar == y.anahtar) {
                if (!(satirlar_.at(i) == y)) {
                    satirlar_[i] = y;
                    emit dataChanged(index(i), index(i));
                }
                continue;
            }
            int j = -1;
            for (int k = i + 1; k < satirlar_.size() && j < 0; ++k)
                if (satirlar_.at(k).anahtar == y.anahtar)
                    j = k;
            if (j >= 0) {
                beginMoveRows({}, j, j, {}, i);
                satirlar_.move(j, i);
                endMoveRows();
                if (!(satirlar_.at(i) == y)) {
                    satirlar_[i] = y;
                    emit dataChanged(index(i), index(i));
                }
            } else {
                beginInsertRows({}, i, i);
                satirlar_.insert(i, y);
                endInsertRows();
            }
        }
        Q_ASSERT(satirlar_ == yeni);
    }

    // Seçim: kayıtlı kayıt; yoksa aynı sıradaki satır (ilk kurulumda ilk satır); liste boşsa -1. Arama sürerken
    // bulunamayan kayıt hatırlanır (arama gizlemiş olabilir; boşalınca seçim ona döner); aramasız bulunamayan kayıt
    // listeden gitmiştir, yerine geçen satır hatırlanır.
    int secim = -1;
    const QString& anahtar = seciliAnahtar_[bolum_];
    if (!anahtar.isEmpty())
        for (int i = 0; i < satirlar_.size() && secim < 0; ++i)
            if (satirlar_.at(i).anahtar == anahtar)
                secim = i;
    const bool gizli = secim < 0 && !anahtar.isEmpty() && !bosluk(uygulanan_);
    if (secim < 0 && !satirlar_.isEmpty())
        secim = std::clamp(secili_, 0, int(satirlar_.size()) - 1);
    secili_ = secim;
    if (!gizli)
        seciliAnahtar_[bolum_] = secim >= 0 ? satirlar_.at(secim).anahtar : QString();
    seciliYenile();

    // Boş metin son bildirilenle karşılaştırılır (uygulanan süzgeç yenile'den önce değişir).
    const QString bos = bosMetin();
    if (oncekiSayi != satirlar_.size() || oncekiTdv != tdvSayisi_ || oncekiKelime != kelimeSayisi_
        || bos != bildirilenBos_) {
        bildirilenBos_ = bos;
        emit degisti();
    }
}

QStringList KelimelerModeli::maddeSozcukleri(const Satir& s) const
{
    if (bolum_ != 0 || !vekil_)
        return {s.sozcuk};
    QStringList l{s.sozcuk};
    const SozlukOzeti& o = vekil_->ozet();
    for (auto it = o.sozcukler.cbegin(); it != o.sozcukler.cend(); ++it)
        if (it.value().tdvId == s.tdvId && it.key() != s.sozcuk)
            l << it.key();
    return l;
}

void KelimelerModeli::seciliYenile()
{
    QVariantMap kart;
    QVariantList notlar;
    std::optional<Bakis> ilk;
    kartMaddesi_.clear();
    if (secili_ >= 0 && vekil_) {
        const Satir& s = satirlar_.at(secili_);
        const SozlukOzeti& o = vekil_->ozet();
        const QStringList sozcukler = maddeSozcukleri(s);
        const Sozcuk temsilci = o.sozcukler.value(s.sozcuk);
        QString tanim = temsilci.tdvTanim;
        QList<SozcukNotu> hepsi;
        QHash<QString, QString> notSozcugu;   // not anahtarı → kendi sözcüğü
        for (const QString& k : sozcukler) {
            if (bosluk(tanim))
                tanim = o.sozcukler.value(k).tdvTanim;
            for (const Bakis& b : o.bakislar.value(k))
                if (!ilk || b.tarih < ilk->tarih || (b.tarih == ilk->tarih && b.anahtar < ilk->anahtar))
                    ilk = b;
            for (const SozcukNotu& n : o.notlar.value(k)) {
                hepsi << n;
                notSozcugu.insert(n.anahtar, k);
            }
        }
        std::sort(hepsi.begin(), hepsi.end(), [](const SozcukNotu& a, const SozcukNotu& b) {
            return a.guncelleme != b.guncelleme ? a.guncelleme > b.guncelleme : a.anahtar > b.anahtar;
        });
        // sozcuk: notun kendi sözcüğü (satır onu taşır: not uzaktan silinirse yazılan metin o sözcüğe yeni not olur; I-a).
        for (const SozcukNotu& n : hepsi)
            notlar << QVariantMap{{QStringLiteral("anahtar"), n.anahtar}, {QStringLiteral("metin"), n.metin},
                                  {QStringLiteral("sozcuk"), notSozcugu.value(n.anahtar)}};

        if (!s.tdvId.isEmpty() && !bosluk(tanim))
            kartMaddesi_ << TdvMaddesi{s.tdvId, bosluk(temsilci.tdvBaslik) ? s.baslik : temsilci.tdvBaslik};

        // İlk bakışın kaynağı ("Sözler · s. 312"): külliyattan, havuzda; aynı bakış için yeniden hazırlanmaz.
        if (!ilk) {
            kaynakBakisi_.clear();
            kaynak_.clear();
            ++kaynakNesli_;
        } else if (ilk->anahtar != kaynakBakisi_) {
            kaynakBakisi_ = ilk->anahtar;
            kaynak_.clear();
            const quint64 nesil = ++kaynakNesli_;
            if (kulliyat_)
                QtConcurrent::run([k = kulliyat_, b = *ilk, adlar = vekil_->eklenenKitapAdlari()] {
                    return gecisEtiketi(*k, b, adlar);
                })
                    .then(this, [this, nesil](const QString& etiket) {
                        if (nesil != kaynakNesli_)
                            return;   // bu arada başka kayıt seçildi
                        kaynak_ = etiket;
                        seciliYenile();
                    });
        }

        kart = {{QStringLiteral("baslik"), bosluk(temsilci.gorunen) ? s.baslik : temsilci.gorunen},
                {QStringLiteral("tanim"), tanim.simplified()},
                {QStringLiteral("alinti"), ilk ? kartAlintisi(*ilk) : QString()},
                {QStringLiteral("kaynak"), ilk ? kaynak_ : QString()}};
    } else {
        kaynakBakisi_.clear();
        kaynak_.clear();
        ++kaynakNesli_;
    }
    sureyiBildir();
    const QString sozcuk = seciliSozcuk();
    if (secili_ == bildirilenSecili_ && sozcuk == bildirilenSozcuk_ && kart == kart_ && notlar == notlar_)
        return;
    bildirilenSecili_ = secili_;
    bildirilenSozcuk_ = sozcuk;
    kart_ = kart;
    notlar_ = notlar;
    emit seciliDegisti();
}

void KelimelerModeli::listedenCikar(int satir)
{
    if (bolum_ != 0 || satir < 0 || satir >= satirlar_.size() || !vekil_)
        return;
    vekil_->listedenCikar(satirlar_.at(satir).tdvId);   // iyimser: ozetDegisti bu çağrının içinde gelir
}

void KelimelerModeli::satirAc(int satir)
{
    if (satir < 0 || satir >= satirlar_.size())
        return;
    const Satir& s = satirlar_.at(satir);
    if (s.tdvVar && !s.tdvId.isEmpty())
        emit maddeAcIstendi(SITE_TDV, s.tdvId);
    else if (!s.kubbealtiId.isEmpty())
        emit maddeAcIstendi(SITE_KUBBEALTI, s.kubbealtiId);
}

bool KelimelerModeli::notKaydet(const QString& anahtar, const QString& metin, const QVariant& kayit, const QString& sozcuk)
{
    if (!vekil_)
        return true;
    if (anahtar.isEmpty())
        return true;
    // Var olan not kendi sözcüğünde (TDV satırında maddenin başka sözcüğünün notu olabilir).
    const SozlukOzeti& o = vekil_->ozet();
    for (auto it = o.notlar.cbegin(); it != o.notlar.cend(); ++it) {
        for (const SozcukNotu& n : it.value()) {
            if (n.anahtar != anahtar)
                continue;
            // Genel denetim I-3 (Görev 9 K1): odak alındığındaki kayıtlı metin (kayit) bugünküyle aynı değilse not arada
            // (başka cihazda, Anytype'ta) değişmiş: kullanıcının metni onun üstüne yazılmaz, yeni not olur; boşaltmak silmez.
            if (kayit.isValid() && kayit.toString().trimmed() != n.metin) {
                if (!bosluk(metin) && metin.trimmed() != n.metin)
                    vekil_->notKaydet(it.key(), QString(), metin);
                return true;
            }
            if (bosluk(metin))
                vekil_->notSil(anahtar);
            else if (metin.trimmed() != n.metin)
                vekil_->notKaydet(it.key(), anahtar, metin);
            return true;
        }
    }
    // Dar denetim I-a: not bu arada (başka cihazda, Anytype'ta) silindi. Boş metin için yapılacak bir şey yok; yazılan metin
    // kaybolmaz: satırın sözcüğünün kaydı varsa ona yeni not olur. Kaydı da yoksa false: çağıran metni yerel depoya koyar
    // ("Yazılamayan notlar").
    if (bosluk(metin))
        return true;
    if (!sozcuk.isEmpty() && o.sozcukler.contains(sozcuk))
        return !vekil_->notKaydet(sozcuk, QString(), metin).isEmpty();
    return false;
}

void KelimelerModeli::notEkle(const QString& sozcuk, const QString& metin)
{
    if (vekil_ && !sozcuk.isEmpty() && !bosluk(metin))
        vekil_->notKaydet(sozcuk, QString(), metin);
}

void KelimelerModeli::notSil(const QString& anahtar)
{
    if (vekil_ && !anahtar.isEmpty())
        vekil_->notSil(anahtar);
}

QVariantMap KelimelerModeli::satir(int satir) const
{
    if (satir < 0 || satir >= satirlar_.size())
        return {};
    const Satir& s = satirlar_.at(satir);
    return {{QStringLiteral("sozcuk"), s.sozcuk}, {QStringLiteral("tdvId"), s.tdvId},
            {QStringLiteral("kubbealtiId"), s.kubbealtiId}, {QStringLiteral("baslik"), s.baslik},
            {QStringLiteral("tdvVar"), s.tdvVar}};
}

} // namespace kelam
