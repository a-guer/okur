#pragma once

// Kelime kartlarının (Tekrar) kuralı: saf hesap, telefonla birebir (docs/superpowers/specs/2026-12-26-kelime-kartlari-design.md;
// ortak örnekler e2e/src/test/resources/tekrar-ornekleri.json, tests/tst_kelime_tekrar.cpp).
//
// Kayıt: ad alanı `kelime_tekrar`, anahtar sozcukAnahtari, belge {basamak, vade, ilk, son, sayi, kapali} (ms). Gün, verilen
// dilimin takvim günüdür: vade o dilimde günün başıdır (yaz saati geçişinde de).

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <QTimeZone>

#include <array>
#include <optional>

namespace kelam {

struct TekrarKaydi {
    int basamak = 0;   // 0–6
    qint64 vade = 0;   // yerel gün başı; ilk 0 ise anlamsız
    qint64 ilk = 0;    // ilk sorulduğu an; 0: hiç sorulmadı (yeni kart)
    qint64 son = 0;    // son basış
    int sayi = 0;      // basış sayısı
    bool kapali = false;

    // taban'daki bilinmeyen alanlar korunur; 6 alanın hepsi yazılır.
    QJsonObject belge(const QJsonObject& taban = {}) const;
    // Eksik ya da bozuk alan 0/false; basamak 0–6'ya sıkışır.
    static TekrarKaydi belgeden(const QJsonObject& doc);
    bool operator==(const TekrarKaydi&) const = default;
};

namespace kelime_tekrar {

inline constexpr std::array<int, 6> ARALIKLAR{1, 3, 7, 16, 35, 90};   // gün; basamak n → ARALIKLAR[n − 1]
inline constexpr int GUNDE_YENI = 20;

enum class Dugme { TekrarSor, Biliyorum, Sorma, YenidenSor };

// Kartların ve okumanın günü: bilgisayarın yerel saati. QTimeZone::systemTimeZone() değil: Qt (6.8–6.12) dilimin adını bulamazsa
// (/etc/localtime zoneinfo'ya bağ değil düz dosya, ya da hiç yok) onun yerine UTC'den 1 sn ileri bir dilim döndürür.
inline QTimeZone yerelDilim()
{
    return QTimeZone(QTimeZone::LocalTime);
}

// `an`ın takvim gününden `gun` gün sonraki günün başı (ms).
qint64 gunBasi(qint64 an, const QTimeZone& dilim, int gun = 0);

// Düğmenin yazacağı kayıt. Biliyorum: basamak + 1, vade bugün + aralık; TekrarSor: basamak 0, vade bugün; ikisinde de
// son = simdi, sayi + 1, ilk 0 ise simdi. Sorma, YenidenSor: yalnız kapali
// (true, false); kart kaldığı basamaktan ve günden sürer.
TekrarKaydi basildi(const std::optional<TekrarKaydi>& once, Dugme dugme, qint64 simdi, const QTimeZone& dilim);

// Kelimelerim'deki bir sözcük.
struct Aday {
    QString anahtar;
    qint64 sonBakis = 0;
    bool kubbealti = false;   // Kubbealtı maddesi var
    QString tdvTur;           // "dogrudan" | "ilgili" | ""
    bool tdvGizli = false;    // TDV listesinden çıkarılmış
    std::optional<TekrarKaydi> kayit;

    bool operator==(const Aday&) const = default;
};

// Kart olur mu: Kubbealtı maddesi ya da listeden çıkarılmamış doğrudan TDV maddesi var ve kapatılmamış.
bool kartOlur(const Aday& a);

// O an sorulacak kartlar: vadesi gelenler (vade artan, eşitse anahtar), sonra yeniler (son bakış azalan, eşitse anahtar;
// günde en çok GUNDE_YENI: bugün ilk kez sorulanlar, kapatılanlar da, düşülür).
QStringList sira(const QList<Aday>& adaylar, qint64 simdi, const QTimeZone& dilim);

// Ekranın gösterme sırası: sira, ama bugün "Tekrar sor" denenler yenilerin de sonunda, basış sırasıyla.
QStringList gostermeSirasi(const QList<Aday>& adaylar, qint64 simdi, const QTimeZone& dilim);

// Kaydın vadesine kaç takvim günü var; vadesi geldiyse 0.
int kalanGun(const TekrarKaydi& k, qint64 simdi, const QTimeZone& dilim);

} // namespace kelime_tekrar
} // namespace kelam
