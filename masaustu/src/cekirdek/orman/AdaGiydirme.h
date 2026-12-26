#pragma once

// Kotlin: forest3d/nature/IslandDressing.kt. Bir adada ağaçlarından başka büyüyen ve yatan her şey, KayKit
// örneklerinin kendi adalarını giydirdiği gibi: korularının kenarında ve teras iç köşelerinde yuvarlak çalı öbekleri
// (bir büyük, birkaç küçük), çimenlerin üstünde ve ağaç ve çalı diplerinde daha sık ot tutamları, düzlüklerde birkaç
// kaya grubu ve duvar diplerinde (duvara yaslanan) ve düşüş kenarlarında sivri kaya sıraları.
//
// Yerleşim yalnız adadan gelir (tohumu, sırası, zemini ve ağaç yerleri), günlerinden değil: ada ilk gününden bitmiş
// görünür, ağaçlar üstüne gelir. Günler yalnız çölün dokunduğunu değiştirir: orada ot kurur, kayalar kahverengileşir,
// çalılar gider (sivriler gri kalır) ve her kurumuş ağaç kendi iki üç kuru tutamını alır. Kayan nokta hesapları
// AdaGiydirme.cpp'de (-ffp-contract=off ile derlenir).

#include "cekirdek/orman/SahneTurleri.h"

#include <QList>
#include <QString>

#include <functional>

namespace kelam::orman {

class DogaAdasi;

// Kotlin: IslandDressing
namespace AdaGiydirme {

// Kotlin: Kind
enum class Tur {
    Ot,    // GRASS
    Cali,  // BUSH
    Kaya,  // BOULDER
    Sivri, // SPIRE
};

// Kotlin: Prop. Giydirmenin bir parçası, adanın kendi koordinatında, çöl dışındaki renginde. obek ait olduğu çalı
// öbeğinin numarası (başka her şeyde -1): öbek çölden bütün olarak çekilir. yaricap yerdeki izi.
struct Parca {
    Tur tur;
    QString model;
    int renk;
    float x;
    float y;
    float z;
    float yaw;
    float olcek;
    float yaricap;
    float faz;
    int obek = -1;
};

// Kotlin: MAX_CLUMPS. Bir adadaki en çok çalı öbeği (öbek numaraları 0..EN_COK_OBEK).
constexpr int EN_COK_OBEK = 14;

// Adanın kendi koordinatında (x, z) için bir yargı: çöl mü, kuru tutam kalır mı.
using Yerde = std::function<bool(float x, float z)>;

// Kotlin: layout. Adanın giydirmesi, yalnız adadan; DogaAdasi::giydirmeParcalari bir kez kurup tutar.
QList<Parca> yerlesim(const DogaAdasi& ada);

// Kotlin: dress(island, desert, tuft). Adanın giydirmesi dünya koordinatında (kaymaları eklenmiş), çöl uygulanmış:
// col adanın kendi koordinatında kumun nerede olduğunu söyler (boşsa hiçbir yer çöl değil). Kurumuş ağaçların kuru
// tutamlarından yalnız tutam'ın kalır dediği (adanın kendi koordinatında) girer; boşsa hepsi (Kotlin
// dress(island, desert)). Yakalamasız bir lambda bool biçimiyle belirsiz kalır: Yerde olarak verin.
QList<ModelOrnegi> giydir(const DogaAdasi& ada, const Yerde& col, const Yerde& tutam = {});

// Kotlin: NatureForest.dressingOf(island, withToday). Adanın kendi çölünde (colYargisi) giydirmesi; bugunlu ise
// bugünün yeri yeşil tutulur. Bugünün yeri yalnız son adada vardır: öbür adalar doludur (sonrakiYesil boş), onlarda
// iki biçim aynıdır (Kotlin island.dressed). Adada her biçim bir kez kurulur; iş parçacığı güvenli değil.
QList<ModelOrnegi> giydir(const DogaAdasi& ada, bool bugunlu);

// Kotlin: dryTufts. Adanın her kurumuş ağacının çevresinde iki üç kuru tutam, dünya koordinatında.
QList<ModelOrnegi> kuruTutamlar(const DogaAdasi& ada);

} // namespace AdaGiydirme

} // namespace kelam::orman
