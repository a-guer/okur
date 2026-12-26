#include "cekirdek/anytype/HesapBagi.h"

#include "cekirdek/depo/Depo.h"
#include "cekirdek/esitleme/EsitlemeMotoru.h"
#include "cekirdek/hesap/HesapDeposu.h"

#include <QCryptographicHash>

namespace kelam::anytype::hesap_bagi {

namespace {

QString kasa(const QString& sahip) { return KASA + sahip + QLatin1Char('.'); }

// İşlem içinde: damga `yeni` olur, etkin kurulum onunkiyle değişir.
void sahibiYap(Depo& depo, const QString& yeni, bool eskiDizin = false)
{
    const std::optional<QString> damga = depo.durum(SAHIP);
    if (!damga) {
        // Damgadan önceki (ya da hesapsız yapılmış) kurulum: yerinde kalır, adları değişmez.
        depo.durumYaz(SAHIP, yeni);
        if (!depo.durum(ESKI) && (eskiDizin || kurulumVar(depo)))
            depo.durumYaz(ESKI, yeni);
        return;
    }
    if (*damga == yeni)
        return;
    depo.durumOnekiTasi(ETKIN, kasa(*damga));
    if (depo.durumOnekiTasi(kasa(yeni), ETKIN) > 0 && kurulumVar(depo))
        depo.durumYaz(DONUS, QStringLiteral("1"));
    depo.durumYaz(SAHIP, yeni);
    depo.durumYaz(NESIL, QString::number(nesil(depo).toLongLong() + 1));
}

}  // namespace

QString etiket(const QString& kullanici)
{
    if (kullanici.isEmpty())
        return {};
    return QString::fromLatin1(QCryptographicHash::hash(kullanici.toUtf8(), QCryptographicHash::Sha256).toHex().left(32));
}

std::optional<QString> simdiki(const Depo& depo)
{
    const QString veri = depo.durum(esitleme_durum::HESAP).value_or(QString());
    const QString bagli = depo.durum(HesapDeposu::KULLANICI).value_or(QString());
    if (!veri.isEmpty() && !bagli.isEmpty() && veri != bagli)
        return std::nullopt;
    if (veri.isEmpty() && bagli.isEmpty())
        return depo.durum(SAHIP).value_or(QString());
    return etiket(bagli.isEmpty() ? veri : bagli);
}

QString nesil(const Depo& depo) { return depo.durum(NESIL).value_or(QStringLiteral("0")); }

bool kurulumVar(const Depo& depo)
{
    return depo.durum(ETKIN + QLatin1String("hesap")) || depo.durum(ETKIN + QLatin1String("alan"));
}

bool uygun(const Depo& depo, const QString& sahip, const std::optional<QString>& n)
{
    return simdiki(depo) == sahip && depo.durum(SAHIP).value_or(QString()) == sahip && (!n || nesil(depo) == *n);
}

std::optional<QString> uzlastir(Depo& depo, bool eskiDizin)
{
    std::optional<QString> sahip = simdiki(depo);
    if (!sahip || uygun(depo, *sahip))
        return sahip;
    const bool tamam = depo.islem([&] {
        sahip = simdiki(depo);   // veri iş parçacığı arada hesap değiştirmiş olabilir
        if (sahip && !sahip->isEmpty())
            sahibiYap(depo, *sahip, eskiDizin);
    });
    if (!tamam)
        throw DepoHatasi("Anytype kurulumunun hesap bağı yazılamadı");
    return sahip;
}

void degistir(Depo& depo, const std::optional<QString>& onceki, const QString& yeni)
{
    if (onceki && !onceki->isEmpty() && !depo.durum(SAHIP))
        sahibiYap(depo, etiket(*onceki));
    sahibiYap(depo, etiket(yeni));
}

QString ek(const Depo& depo, const QString& sahip)
{
    if (sahip.isEmpty() || depo.durum(ESKI) == sahip)
        return {};
    return QLatin1Char('.') + sahip;
}

}  // namespace kelam::anytype::hesap_bagi
