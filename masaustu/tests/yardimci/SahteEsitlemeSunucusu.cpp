#include "yardimci/SahteEsitlemeSunucusu.h"

#include "cekirdek/esitleme/Paket.h"

#include <QCryptographicHash>
#include <QThread>

namespace kelam::sinama {

class SahteEsitlemeSunucusu::Istemci : public EsitlemeSunucusu {
public:
    Istemci(SahteEsitlemeSunucusu& s, QString token) : s_(s), token_(std::move(token)) {}

    qint64 onay(bool kabul) override
    {
        s_.uc(token_, QStringLiteral("onay"));
        QMutexLocker k(&s_.kilit_);
        if (kabul) {
            s_.onaylar_[token_] = 1;
        } else {
            s_.kayitlar_.clear();
            s_.bloblar_.clear();
            ++s_.epoch_;
            for (auto it = s_.onaylar_.begin(); it != s_.onaylar_.end(); ++it)
                it.value() = 0;
        }
        return s_.epoch_;
    }

    GonderYaniti gonder(const QList<GidenDegisiklik>& d) override
    {
        s_.uc(token_, QStringLiteral("gonder"));
        Ayar ayar;
        {
            QMutexLocker k(&s_.kilit_);
            ayar = s_.ayar_;
        }
        if (paket::govde(d).size() > ayar.govdeSiniri)
            throw SunucuHatasi(413, QStringLiteral("body_too_large"), QStringLiteral("İstek çok büyük."));
        for (int i = 0; i < d.size(); ++i) {
            std::optional<QString> kod = ayar.reddet ? ayar.reddet(d[i]) : std::nullopt;
            if (!kod)
                kod = paket::yerelDenetim(d[i], s_.saat_());
            if (kod)
                throw SunucuHatasi(*kod == u"too_large" ? 413 : 400, *kod, QStringLiteral("Reddedildi"), i);
        }
        if (ayar.gonderIcinde)
            ayar.gonderIcinde(d);
        QMutexLocker k(&s_.kilit_);
        s_.onayli(token_);
        if (s_.ayar_.kotaDolu)
            throw SunucuHatasi(413, QStringLiteral("sync_quota"), QStringLiteral("Eşitleme alanı doldu."));
        GonderYaniti y;
        y.epoch = s_.epoch_;
        for (const GidenDegisiklik& g : d) {
            const QPair<QString, QString> a{g.ns, g.key};
            const auto it = s_.kayitlar_.constFind(a);
            if (it != s_.kayitlar_.cend() && g.hlc == it->hlc) {
                y.sonuclar.append({g.ns, g.key, true, it->seq, std::nullopt});
            } else if (it != s_.kayitlar_.cend() && g.hlc < it->hlc) {
                y.sonuclar.append({g.ns, g.key, false, it->seq,
                                   UzakKayit{g.ns, g.key, it->doc, it->hlc, it->silindi, it->seq}});
            } else {
                ++s_.seq_;
                s_.kayitlar_.insert(a, Kayit{g.silindi ? std::nullopt : g.doc, g.hlc, g.silindi, s_.seq_});
                y.sonuclar.append({g.ns, g.key, true, s_.seq_, std::nullopt});
            }
        }
        s_.gonderilenler_.append(d);
        return y;
    }

    CekYaniti cek(qint64 since, int limit) override
    {
        s_.uc(token_, QStringLiteral("cek"));
        std::function<void()> kanca;
        {
            QMutexLocker k(&s_.kilit_);
            kanca = s_.ayar_.cekIcinde;
        }
        if (kanca)
            kanca();
        QMutexLocker k(&s_.kilit_);
        s_.onayli(token_);
        QList<std::pair<QPair<QString, QString>, Kayit>> sirali;
        for (auto it = s_.kayitlar_.cbegin(); it != s_.kayitlar_.cend(); ++it)
            if (it->seq > since)
                sirali.append({it.key(), it.value()});
        std::sort(sirali.begin(), sirali.end(), [](const auto& a, const auto& b) { return a.second.seq < b.second.seq; });
        const int sinir = std::min(limit, s_.ayar_.sayfaSiniri);
        CekYaniti y;
        y.epoch = s_.epoch_;
        y.more = sirali.size() > sinir;
        for (int i = 0; i < std::min<qsizetype>(sinir, sirali.size()); ++i) {
            const auto& [a, r] = sirali[i];
            y.degisiklikler.append(UzakKayit{a.first, a.second, r.bozuk ? std::nullopt : r.doc, r.hlc, r.silindi, r.seq});
        }
        y.next = y.degisiklikler.isEmpty() ? since : y.degisiklikler.last().seq;
        return y;
    }

    void blobKoy(const QString& sha, const QByteArray& veri) override
    {
        s_.uc(token_, QStringLiteral("blobKoy"), sha);
        QMutexLocker k(&s_.kilit_);
        s_.onayli(token_);
        if (QString::fromLatin1(QCryptographicHash::hash(veri, QCryptographicHash::Sha256).toHex()) != sha)
            throw SunucuHatasi(400, QStringLiteral("bad_blob"), QStringLiteral("Geçersiz dosya."));
        s_.bloblar_.insert(sha, veri);
    }

    std::optional<QByteArray> blobAl(const QString& sha) override
    {
        s_.uc(token_, QStringLiteral("blobAl"), sha);
        QMutexLocker k(&s_.kilit_);
        s_.onayli(token_);
        const auto it = s_.bloblar_.constFind(sha);
        if (it == s_.bloblar_.cend())
            return std::nullopt;
        return *it;
    }

    HesapDurumu hesapDurumu() override
    {
        s_.uc(token_, QStringLiteral("hesapDurumu"));
        QMutexLocker k(&s_.kilit_);
        return HesapDurumu{s_.onaylar_.value(token_), s_.ayar_.inboxEpochYok ? 0 : s_.epoch_};
    }

private:
    SahteEsitlemeSunucusu& s_;
    const QString token_;
};

SahteEsitlemeSunucusu::SahteEsitlemeSunucusu(std::function<qint64()> saat) : saat_(std::move(saat))
{
}

std::unique_ptr<EsitlemeSunucusu> SahteEsitlemeSunucusu::istemci(const QString& token)
{
    return std::make_unique<Istemci>(*this, token);
}

void SahteEsitlemeSunucusu::uc(const QString& token, const QString& ad, const QString& ek)
{
    QMutexLocker k(&kilit_);
    cagrilar_.append(token + u':' + ad + (ek.isEmpty() ? QString() : u':' + ek));
    isParcaciklari_.append(QThread::currentThread());
    if (ayar_.agYok)
        throw AgHatasi("ağ yok");
    if (ayar_.yetkisizUclar.contains(ad) || ayar_.yetkisizTokenlar.contains(token))
        throw SunucuHatasi(401, QStringLiteral("unknown_user"), QStringLiteral("Bu kayıt sunucuda bulunamadı."));
    if (ayar_.destekYok && ad != u"hesapDurumu")
        throw SunucuHatasi(404, QStringLiteral("not_found"), QStringLiteral("Bulunamadı."));
    const auto it = sonrakiHatalar_.constFind(ad);
    if (it != sonrakiHatalar_.cend()) {
        const SunucuHatasi h = *it;
        sonrakiHatalar_.erase(it);
        throw h;
    }
}

void SahteEsitlemeSunucusu::onayli(const QString& token) const
{
    if (onaylar_.value(token) < 1)
        throw SunucuHatasi(403, QStringLiteral("sync_consent_required"), QStringLiteral("Eşitleme onayı gerekli."));
}

void SahteEsitlemeSunucusu::telefonYazar(const QString& ns, const QString& key, const std::optional<QJsonObject>& doc,
                                         const QString& hlc)
{
    QMutexLocker k(&kilit_);
    kayitlar_.insert({ns, key}, Kayit{doc, hlc, !doc, ++seq_});
}

void SahteEsitlemeSunucusu::bozukKayitEkle(const QString& ns, const QString& key, const QString& hlc)
{
    QMutexLocker k(&kilit_);
    kayitlar_.insert({ns, key}, Kayit{std::nullopt, hlc, false, ++seq_, true});
}

std::optional<SahteEsitlemeSunucusu::Kayit> SahteEsitlemeSunucusu::kayit(const QString& ns, const QString& key) const
{
    QMutexLocker k(&kilit_);
    const auto it = kayitlar_.constFind({ns, key});
    if (it == kayitlar_.cend())
        return std::nullopt;
    return *it;
}

QHash<QPair<QString, QString>, SahteEsitlemeSunucusu::Kayit> SahteEsitlemeSunucusu::kayitlar() const
{
    QMutexLocker k(&kilit_);
    return kayitlar_;
}

void SahteEsitlemeSunucusu::onayKaldir(const QString& token)
{
    QMutexLocker k(&kilit_);
    onaylar_[token] = 0;
}

void SahteEsitlemeSunucusu::onayVer(const QString& token)
{
    QMutexLocker k(&kilit_);
    onaylar_[token] = 1;
}

void SahteEsitlemeSunucusu::unut(const QString& ns, const QString& key)
{
    QMutexLocker k(&kilit_);
    kayitlar_.remove({ns, key});
}

void SahteEsitlemeSunucusu::bosalt()
{
    QMutexLocker k(&kilit_);
    kayitlar_.clear();
    bloblar_.clear();
    ++epoch_;
}

void SahteEsitlemeSunucusu::blobKoyDogrudan(const QString& sha, const QByteArray& veri)
{
    QMutexLocker k(&kilit_);
    bloblar_.insert(sha, veri);
}

QHash<QString, QByteArray> SahteEsitlemeSunucusu::bloblar() const
{
    QMutexLocker k(&kilit_);
    return bloblar_;
}

qint64 SahteEsitlemeSunucusu::epoch() const
{
    QMutexLocker k(&kilit_);
    return epoch_;
}

void SahteEsitlemeSunucusu::ayarla(const std::function<void(Ayar&)>& f)
{
    QMutexLocker k(&kilit_);
    f(ayar_);
}

void SahteEsitlemeSunucusu::sonrakiHata(const QString& uc, const SunucuHatasi& hata)
{
    QMutexLocker k(&kilit_);
    sonrakiHatalar_.insert(uc, hata);
}

QStringList SahteEsitlemeSunucusu::cagrilar() const
{
    QMutexLocker k(&kilit_);
    return cagrilar_;
}

QList<QThread*> SahteEsitlemeSunucusu::cagiranIsParcaciklari() const
{
    QMutexLocker k(&kilit_);
    return isParcaciklari_;
}

QList<QList<GidenDegisiklik>> SahteEsitlemeSunucusu::gonderilenler() const
{
    QMutexLocker k(&kilit_);
    return gonderilenler_;
}

} // namespace kelam::sinama
