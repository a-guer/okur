#pragma once

// Kotlin: forest3d/nature/NatureForest.kt (TreeLook, NaturePlanting, NatureIsland, NatureForest, TreeSizes). Okuma
// geçmişinden büyüyen orman: büyük haritanın (DunyaPlani) parçaları sarmal sırayla, her biri yer yer dolan (sağlıklı
// günler yeşil uçtan, kurumuşlar çöl yanından) uçan bir ada; sonraki ancak o dolunca başlar. Son adada hep boş bir yer
// vardır: bugününki. Kayan nokta hesapları DogaOrmani.cpp'de (-ffp-contract=off ile derlenir).

#include "cekirdek/orman/AdaColu.h"
#include "cekirdek/orman/AdaGiydirme.h"
#include "cekirdek/orman/AdaYerleri.h"
#include "cekirdek/orman/AdaYuzeyi.h"
#include "cekirdek/orman/Biyom.h"
#include "cekirdek/orman/Levha.h"

#include <QDate>
#include <QList>
#include <QString>
#include <QStringList>
#include <QtGlobal>

#include <memory>
#include <optional>
#include <utility>

namespace kelam::orman {

class DunyaPlani;
struct PlanParcasi;
struct SahneOnbellegi;

// Kopyalanınca boş başlayan tembel önbellek alanı: kopya kaynağın önbelleğini okumaz ve paylaşmaz (kaynak o sırada
// başka bir iş parçacığında dolduruluyor olabilir). Taşımada değer taşınır.
template <class T>
struct KopyadaBos {
    T deger{};
    KopyadaBos() = default;
    KopyadaBos(const KopyadaBos&) {}
    KopyadaBos(KopyadaBos&&) noexcept = default;
    KopyadaBos& operator=(const KopyadaBos& diger)
    {
        if (this != &diger)
            deger = T{};
        return *this;
    }
    KopyadaBos& operator=(KopyadaBos&&) noexcept = default;
    ~KopyadaBos() = default;
};

// Kotlin: herkul/readingplan ForestTree (date, completed). Geçmişin bir günü; tür ormanda kullanılmaz.
struct OrmanAgaci {
    QDate tarih;
    bool tamam;
};

// Kotlin: TreeLook. Sağlıklı bir günün ağacı nasıl çizilir: paketin bir modeli hazır bir renkte (1..8), ölçekli ve
// y çevresinde döndürülmüş.
struct AgacGorunusu {
    QString model;
    int renk;
    float olcek;
    float yaw;
};

// Kotlin: NaturePlanting. Geçmiş bir günün yerindeki ağacı: tamam ise sağlıklı, değilse kurumuş.
struct Dikim {
    Yer yer;
    QDate tarih;
    bool tamam;
};

// Kotlin: LocalDate.toEpochDay. tarih geçerli olmalı (Kotlin'de geçersiz tarih yoktur): geçersizi qFatal.
qint64 epochGunu(const QDate& tarih);

// Kotlin: NatureIsland. Ormanın bir adası: yerel koordinatta zemini, dünyada (offX, offY, offZ)'ye konmuş, ve şimdiye
// dek dikilen günleri, eskiden yeniye. Tembel önbellekleri (giydirme, çöl) iş parçacığı güvenli değil: bir ada tek
// iş parçacığından kullanılır. Kopyası boş önbellekle başlar ve kaynağın önbelleğine dokunmaz.
class DogaAdasi {
public:
    DogaAdasi(int no, DogaArazisi arazi, AdaYuzeyi yuzey, float offX, float offY, float offZ, Biyom biyom,
              AdaPlani plan, QList<Dikim> dikimler, qint64 tohum, QList<int> levhaRenkleri);

    // Kotlin: index
    int no() const { return no_; }
    // Kotlin: terrain, surface
    const DogaArazisi& arazi() const { return arazi_; }
    const AdaYuzeyi& yuzey() const { return yuzey_; }
    // Kotlin: offsetX, offsetY, offsetZ
    float offX() const { return offX_; }
    float offY() const { return offY_; }
    float offZ() const { return offZ_; }
    // Kotlin: biome
    Biyom biyom() const { return biyom_; }
    // Kotlin: spots
    const AdaPlani& plan() const { return plan_; }
    // Kotlin: plantings
    const QList<Dikim>& dikimler() const { return dikimler_; }
    // Kotlin: seed. Ormanın tohumu: no ile adanın günleri dışında her şeyini belirler.
    qint64 tohum() const { return tohum_; }
    // Kotlin: slabColours. Arazinin her levhasının rengi (DogaOrmani::levhaRenkleri).
    const QList<int>& levhaRenkleri() const { return levhaRenkleri_; }

    // Kotlin: groundColourAt. Kendi koordinatında (x, z)'de yukarıdan görülen zeminin rengi (dışında tabanınki).
    int zeminRengi(float x, float z) const;
    // Kotlin: isFull
    bool dolu() const;
    // Kotlin: minX, maxX, minZ, maxZ. xz düzleminde dünya sınırları, dudaklar dahil.
    float minX() const;
    float maxX() const;
    float minZ() const;
    float maxZ() const;
    // Kotlin: nextGreen. Sonraki sağlıklı günün alacağı yer: yeşil sıranın ilk boş yeri.
    std::optional<Yer> sonrakiYesil() const;
    // Kotlin: dressing. Çalı, ot ve kayalar; yalnız adadan bir kez kurulur (AdaGiydirme::yerlesim). İş parçacığı
    // güvenli değil.
    const QList<AdaGiydirme::Parca>& giydirmeParcalari() const;
    // Kotlin: desert. Kurumuş günlerinden bir kez kurulan çöl yanı (AdaColu). İş parçacığı güvenli değil.
    const AdaColu& col() const;

private:
    // Kotlin: dressed ve NatureForest.todayDressing: AdaGiydirme::giydir(ada, bugunlu) bir kez kurup burada tutar.
    friend QList<ModelOrnegi> AdaGiydirme::giydir(const DogaAdasi& ada, bool bugunlu);

    int no_;
    DogaArazisi arazi_;
    AdaYuzeyi yuzey_;
    float offX_;
    float offY_;
    float offZ_;
    Biyom biyom_;
    AdaPlani plan_;
    QList<Dikim> dikimler_;
    qint64 tohum_;
    QList<int> levhaRenkleri_;
    mutable KopyadaBos<std::optional<QList<AdaGiydirme::Parca>>> giydirme_;
    mutable KopyadaBos<std::shared_ptr<const AdaColu>> col_;
    mutable KopyadaBos<std::optional<QList<ModelOrnegi>>> giyik_[2];
};

// Kotlin: NatureForest. Önbellekleri (adalarınki ve sahne önbelleği) iş parçacığı güvenli değil: bir orman tek iş
// parçacığından kullanılır. Kopyası bağımsızdır: adaları kendi deposunda, önbellekler boş başlar ve kaynağınkileri
// okumaz; böylece ormanı kopyalayıp kopyayı başka bir iş parçacığına vermek (kaynak kullanılırken bile) güvenlidir.
class DogaOrmani {
public:
    DogaOrmani(const DogaOrmani& diger);
    DogaOrmani(DogaOrmani&&) noexcept = default;
    DogaOrmani& operator=(const DogaOrmani& diger);
    DogaOrmani& operator=(DogaOrmani&&) noexcept = default;
    ~DogaOrmani() = default;

    // Kotlin: GENERATION. Ormanın büyüdüğü kuralların sürümü; bir kural sonucu değiştirdikçe artar.
    static constexpr int NESIL = 3;

    // Kotlin: grow. agaclar'dan (herhangi sırada) büyüyen orman: her girdiye bir dikim, eskiden yeniye; aynı tarihli
    // girdilerde sağlıklılar kurumuşlardan önce. Boş geçmiş ilkGun verilmişse ondan tohumlanır (okurun bugünü): o
    // gün kaydedilince ilk ada değişmez. Geçersiz tarihli girdiler (Kotlin'de olamaz) yok sayılır; geçersiz ilkGun
    // verilmemiş sayılır.
    static DogaOrmani buyut(QList<OrmanAgaci> agaclar, std::optional<QDate> ilkGun = {});

    const QList<DogaAdasi>& adalar() const { return adalar_; }
    qint64 tohum() const { return tohum_; }

    // Kotlin: todaySpot. Bugünün ağacının büyüdüğü yer: son adanın (sırası) yeşil sırasındaki ilk boş yeri.
    std::pair<int, Yer> bugununYeri() const;
    // Kotlin: todayLook. Gün tamamlanırsa bugünün ağacının görünüşü; gun geçersizse boş (Kotlin'de olamaz).
    std::optional<AgacGorunusu> bugununGorunusu(QDate gun) const;
    // Kotlin: lookFor. biyom'lu bir adanın yer'indeki, tarih günü sağlıklı ağaç: her seferinde aynı. tarih geçersizse
    // boş (Kotlin'de olamaz).
    static std::optional<AgacGorunusu> gorunusIcin(const Yer& yer, Biyom biyom, QDate tarih);
    // Kotlin: colours. parca'nın levha renkleri: taban levhası TABAN_ZEMINI; yükseltilmiş levha katının rengini büyük
    // haritadaki yaylasının ya da tepesinin ortasındaki biyomdan alır (iki parçaya yayılan yayla tek renk kalır).
    static QList<int> levhaRenkleri(DunyaPlani& plan, const PlanParcasi& parca);

    // DogaSahnesi'nin bu orman için bir kez kurduğu kum ve zemin (Kotlin NatureForest'ın sandOf ve groundOf tembel
    // alanları). Türü ve tanımı DogaSahnesi.cpp'de; shared_ptr silicisini orada kurulurken alır. Kopya boş önbellekle
    // başlar. İş parçacığı güvenli değil (sınıf notu).
    SahneOnbellegi& sahneOnbellegi() const;

private:
    DogaOrmani(QList<DogaAdasi> adalar, qint64 tohum);

    QList<DogaAdasi> adalar_;
    qint64 tohum_;
    mutable KopyadaBos<std::shared_ptr<SahneOnbellegi>> onbellek_;
};

// Kotlin: TreeSizes. Paketin sağlıklı ağaçlarının ölçek 1'deki boyları: taç yarıçapı (KayKit modelinin gövdesinden x
// ya da z boyunca en uzağa erişimi) ve yükseklik. Ham modellerin tacı neredeyse dört kat ayrışır; gorunusIcin her
// birini ortak bir taç boyuna ölçekler. Kurumuş günlerin çıplak ağaçları da burada.
namespace AgacBoylari {

// Kotlin: crownRadius, height. Bilinmeyen model Kotlin'de istisna; burada qFatal.
float tacYaricapi(const QString& model);
float yukseklik(const QString& model);
// Kotlin: BARE. Kurumuş günlerin çıplak ağaçları.
const QStringList& ciplaklar();
// Kotlin: models. Boyu bilinen bütün modeller.
QStringList modeller();

} // namespace AgacBoylari

} // namespace kelam::orman
