#pragma once

// Anytype sayfasının JSON API okunuşu üzerinde ortak yardımcılar (SayfaYazici, NotEsitleyici): düz blok listesinden ağaç,
// nesne gövdesi, çöp denetimi, tarih özellikleri.

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>

#include <optional>
#include <utility>

namespace kelam::anytype {

struct SayfaBlogu {
    QString id, tur, metin, hiza;
    int ebeveyn = -1;
};

// Motor hizasız bloğu "left" diye okuyabilir: ikisi aynı.
QString hizaNormal(const QString& h);

struct Agac {
    QList<SayfaBlogu> b;
    QList<QList<int>> cocuklar;   // indis → doğrudan çocuklar, sırayla
    QHash<QString, int> sira;     // kimlik → indis
    QList<int> ustler;            // üst düzey bloklar, sırayla
    QHash<int, int> ustSira;      // indis → üst düzeydeki sırası

    explicit Agac(const QJsonArray& bloklar);
    int bul(const QString& id) const { return id.isEmpty() ? -1 : sira.value(id, -1); }
    // Bloğun kardeşleri (kendisi dahil), sırayla.
    const QList<int>& kardesler(int i) const { return b[i].ebeveyn < 0 ? ustler : cocuklar[b[i].ebeveyn]; }
    // Hemen önceki (yon < 0) ya da sonraki kardeş; yoksa -1.
    int kardes(int i, int yon) const;
};

// Notun satırlarından sayfada olanlar, sırayla; yalnız ilkinin kardeşleri (kullanıcının başka bir bloğun altına aldığı satır
// notun sınırı sayılmaz).
QList<int> notSatirlari(const Agac& a, const QStringList& kimlikler);
// Satırdan `komsu`ya (EslemeKaydi::Not::komsu; boş: kardeşlerin ucuna) kadar aradaki kardeşler, satırdan dışa doğru.
// nullopt: komşu o yanda değil ya da bilinmiyor.
std::optional<QList<int>> komsuyaKadar(const Agac& a, int satir, int yon, const QString& komsu);

// En uzun artan alt dizi (değerler farklı): `ogeler` (konum, değer); sonuç dizideki konumlar.
QSet<int> enUzunArtan(const QList<std::pair<int, int>>& ogeler);

// Okuma yanıtının nesnesi ("object" zarfı varsa içi).
QJsonObject nesneGovdesi(const QJsonObject& o);
// Nesne çöpte mi (API v2: "archived"; özellik olarak da gelebilir).
bool arsivde(const QJsonObject& nesne);
// Tarih özelliği (`created_date`, `last_modified_date`…), ms; yoksa nullopt.
std::optional<qint64> tarihOzelligi(const QJsonObject& nesne, const QString& ad);

}  // namespace kelam::anytype
