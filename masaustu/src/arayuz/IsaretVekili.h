#pragma once

// İşaretlerin GUI tarafı (QML tekili IsaretVekili; C++ ile ornek() paylaşılır). Okuma modeli (IsaretOzeti) veri iş
// parçacığında kurulur ve VeriVekili üzerinden anlık görüntü olarak gelir; GUI iş parçacığında SQLite'a dokunulmaz.
//
// İyimser önbellek (SozlukVekili düzeni): yerel yazımlar (vurgu/not planı, yer imi ekle/sil) veri iş parçacığına
// kuyruklanır ve aynı anda son anlık görüntünün üstüne uygulanır; veri iş parçacığı bir eşitleme döngüsünde ağ
// beklerken de okuyucu ve Notlar hemen güncellenir. Her yazım artan bir sıra alır; gelen anlık görüntü o ana dek
// işlenmiş en büyük sırayı taşır (IsaretOzeti::sonYazim) ve yalnız ondan büyük sıradaki bekleyenler yeniden
// uygulanır (iki kez uygulanmaz). Veri iş parçacığı hazır değilse yazım düşer (özet değişmez, sıra verilmez).
// Veri iş parçacığı durunca özet ve bekleyenler boşalır; her bekleyen verildiği veri oturumuyla etiketlidir ve
// başka oturumun anlık görüntüsü gelince düşer. İyimser görüntü depodaki mezar taşlarını bilmez (yazıcı silinmiş
// kaydı diriltmez): fark bir sonraki anlık görüntüde düzelir.

#include "cekirdek/anytype/DefterKaydi.h"
#include "cekirdek/isaret/IsaretBelgeleri.h"
#include "cekirdek/isaret/IsaretOzeti.h"
#include "cekirdek/isaret/IsaretPlani.h"

#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QtQml/qqmlregistration.h>

#include <functional>

class QJSEngine;
class QQmlEngine;

namespace kelam {

class VeriServisi;
class VeriVekili;

class IsaretVekili : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    // Görünen özet her değiştiğinde artar (QML bağları bununla yenilenir).
    Q_PROPERTY(quint64 surum READ surum NOTIFY ozetDegisti)

public:
    static IsaretVekili* ornek();                          // VeriVekili::ornek()'e bağlı
    static IsaretVekili* create(QQmlEngine*, QJSEngine*);   // QML tekil fabrikası → ornek()
    // Varsayılan kurucu yok (bilerek): QML tekili create() ile kurulsun.
    explicit IsaretVekili(VeriVekili* veri, QObject* ebeveyn = nullptr);
    ~IsaretVekili() override;

    quint64 surum() const { return surum_; }
    // Bu veri oturumunun ilk anlık görüntüsü geldi: işaretlerin bugünkü hâli biliniyor (bilinmeyen not "silinmiş" sayılmaz).
    bool ozetVar() const { return ozetVar_; }
    // Son anlık görüntü + sırası anlık görüntünün sonYazim'ından büyük bekleyen iyimser yazımlar.
    const IsaretOzeti& ozet() const { return gorunen_; }
    QList<Isaret> kitapIsaretleri(const QString& kitap) const { return gorunen_.isaretler.value(kitap); }
    QList<YerImi> kitapYerImleri(const QString& kitap) const { return gorunen_.yerImleri.value(kitap); }
    // Verilen son yazım sırası ve henüz anlık görüntüye girmemiş yazım sayısı (sınamalar ve tanılama).
    quint64 yazimSayaci() const { return sira_; }
    int bekleyenYazimSayisi() const { return int(bekleyen_.size()); }

    // Yazımlar (IsaretYazici'nın yöntemleri). Boş plan, anahtarsız yer imi ve boş anahtarla silme yok sayılır.
    // Plan planiHazirla'dan geçmiş olmalı (eklenenlerin anahtarı ve konumları dolu).
    void planUygula(const IsaretPlani& plan);
    void yerImiYaz(const YerImi& y);
    void yerImiSil(const QString& anahtar);
    // Defter'de yazılan not (VeriServisi::defterNotuYaz): kaydın yanında biçimli hâli ve `not_yaz` işi. Dönen: yazımın
    // sırası; 0: düştü (veri iş parçacığı hazır değil).
    quint64 notYaz(const anytype::DefterYazimi& d);
    // Notun notYaz ile sıraya giren son yazımının sırası (yoksa 0): düşen yazımın ardında yenisi var mı.
    // İşaretin bu cihazda silinmesi de sayılır.
    quint64 sonNotYazimi(const QString& anahtar) const { return sonNotYazimi_.value(anahtar); }
    // Bu cihazda, hangi yoldan olursa olsun, verilen son silmesinin sırası (yoksa 0): kendi silmemiz dış silme sanılmaz.
    quint64 sonSilme(const QString& anahtar) const { return sonSilme_.value(anahtar); }
    // Son yazımının sonucu daha bilinmiyorsa sırası (yoksa 0); yazımı başka bir model başlatmış olabilir.
    quint64 yoldakiNotYazimi(const QString& anahtar) const;
    // Yazım düştü: iyimser hâli özetten hemen çıkar (anlık görüntü sıradaki yazımların ardından gelir). Notun ardında yeni yazımı
    // varsa kendiliğinden çağrılır; son yazımınkini, metni geri alan (DefterModeli, DefterBekleyenleri) çağırır.
    void yazimDustu(quint64 sira);

signals:
    void ozetDegisti();
    // notYaz'ın yazımı sıraya girdi (yayılan, modelin verdiği istektir: §7.9 kararından önceki metin ve taban). Sınamalar ve
    // ortak fikstür (defter-gruplama.json, `kayitlar`) dinler.
    void defterNotuIstendi(const kelam::anytype::DefterYazimi& d);

private:
    // false: düştü (kuyruğa girmedi). planYazici verilirse planı isaretPlaniYaz yerine o yazar (veri iş parçacığında;
    // sıra, hesap nesli).
    bool yaz(IsaretYazimi y, std::function<void(VeriServisi*, quint64, quint64)> planYazici = {});
    void anlikGoruntu(const IsaretOzeti& ozet);
    void bosalt();
    void yenidenKur();

    QPointer<VeriVekili> veri_;
    IsaretOzeti taban_;   // son anlık görüntü
    struct Bekleyen {
        IsaretYazimi yazim;
        quint64 nesil = 0;   // verildiği veri oturumu (VeriVekili::nesil)
        bool defterNotu = false;   // notYaz'ın yazımı
    };
    QList<Bekleyen> bekleyen_;   // sira > taban_.sonYazim
    IsaretOzeti gorunen_;
    QHash<QString, quint64> sonNotYazimi_, sonSilme_;
    quint64 sira_ = 0;
    quint64 surum_ = 0;
    bool ozetVar_ = false;
};

} // namespace kelam
