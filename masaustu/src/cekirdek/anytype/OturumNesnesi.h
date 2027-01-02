#pragma once

// Oturum kaydının Anytype'taki yeri (tasarım §5.5): "Kitaplar" alanında, `okur_oturum_turu` türünde tek nesne; kayıt
// gizli `okur_oturum` özelliğinde JSON olarak durur. Yalnız AnytypeIstemcisi'yle konuşur (tek kapı, §9.1). Eşzamanlıdır
// (istemci gibi): çağıran servis iş parçacığıdır.

#include "cekirdek/anytype/AnytypeIstemcisi.h"
#include "cekirdek/anytype/OturumDenetcisi.h"

#include <QString>

namespace kelam::anytype {

class OturumNesnesi : public OturumKaynagi {
public:
    static const QString OZELLIK;   // okur_oturum
    static const QString TUR;       // okur_oturum_turu

    // onbellekKimlik: önceki oturumdan bilinen nesne kimliği (varsa aramadan doğrulanır).
    OturumNesnesi(AnytypeIstemcisi& istemci, QString alan, QString onbellekKimlik = {});

    // Özelliği ve türü (yoksa) kurar, nesneyi bulur ya da oluşturur. Birden çok nesne varsa (iki cihaz aynı anda
    // oluşturmuş) kimliği küçük olan seçilir: iki cihaz da aynı nesneye yakınsar.
    bool hazirla(QString* hata);
    QString nesneKimligi() const { return nesne_; }
    // Yinelenen oturum nesnelerini (iki cihaz eşitlenmeden oluşturduysa sonradan görünür) birleştirir: aramayı yeniden
    // yapar, kimliği en küçük olana geçer. Geçildiyse true (kayıt yeni nesneden okunur). Arama hatası nesneyi değiştirmez.
    bool yenidenTara(QString* hata);

    std::optional<OturumKaydi> oku(QString* hata) override;
    bool yaz(const OturumKaydi& kayit, QString* hata) override;

private:
    QJsonArray sayfalar(const QString& yol, QString* hata);
    AnytypeIstemcisi& istemci_;
    QString alan_;
    QString nesne_;
};

}  // namespace kelam::anytype
