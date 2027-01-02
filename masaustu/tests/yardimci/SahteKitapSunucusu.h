#pragma once

// KitapSunucusu'nun bellekteki sahtesi: çağrıları kaydeder; yükleme için ofset/uyuşmazlık, paket için
// app/src/test/resources/kitaplarim/v1 (dondurulmuş) fikstürünü (manifest + dosyalar) sunar.

#include "cekirdek/kitaplarim/KitapSunucusu.h"

#include <QCryptographicHash>
#include <QHash>
#include <QList>
#include <QMap>
#include <QPair>
#include <QStringList>

#include <functional>
#include <optional>

namespace kelam::sinama {

// Asıl dosyanın içeriğinden sunucunun vereceği kitap kimliği (server `kimlik_ozeti`): md ve textpack'te
// sha256("okur-<biçim>:" + sha), ötekilerde dosyanın sha'sı; "u-" + ilk 32 onaltılık hane.
inline QString asilKimligi(const QByteArray& veri, const QString& bicim = QStringLiteral("epub"))
{
    QByteArray ozet = QCryptographicHash::hash(veri, QCryptographicHash::Sha256).toHex();
    if (bicim == QLatin1String("md") || bicim == QLatin1String("textpack"))
        ozet = QCryptographicHash::hash("okur-" + bicim.toLatin1() + ':' + ozet, QCryptographicHash::Sha256).toHex();
    return QStringLiteral("u-") + QString::fromLatin1(ozet.left(32));
}

class SahteKitapSunucusu : public KitapSunucusu {
public:
    // ---- ayar ----
    bool var = false;                       // yuklemeBaslat → var
    qint64 baslangicAlinan = 0;             // yuklemeBaslat → alinan
    QList<qint64> uyusmazlikAlinanlari;     // her parcaGonder önce bunlardan birini tüketip uyusmazlik döner
    QString fiksturKlasoru;                 // .../kitaplarim/v1
    QString paketKimligi;                   // paket()/dosyaParcasi() bu fikstürü sunar
    QString bozukYol;                       // bu dosyanın ilk baytı bozuk gelir
    QByteArray asil;                        // asilParcasi'nın sunduğu içerik
    qint64 asilBildirilenBoyut = -1;        // >=0 ise durum() asil.size() yerine bunu bildirir
    QString asilAdi = QStringLiteral("asil.epub");
    QString durumDegeri = QStringLiteral("hazir");   // durum() yanıtının `durum`u
    int oturumAzami = 0;                    // >0 ise bu kadar açık yükleme varken yenisi 429 cok_fazla_yukleme alır
    bool iptaleUlasilamaz = false;          // yuklemeIptal ağ hatası verir
    std::optional<Kanit> kanit;             // yuklemeBaslat → kanit (yanıtlanana dek; tek kullanımlık)
    QString kanitOzeti;                     // beklenen yanıt; tutmazsa 400 kanit_uyusmuyor
    QString kanitHatasi;                    // doluysa kanitGonder bu kodla (kanitHataDurumu) geri çevrilir
    int kanitHataDurumu = 0;

    // PDF (Aşama 3).
    QHash<int, QByteArray> sayfalar;        // sayfa numarası → görüntü; olmayan 404 sayfa_yok
    bool sayfaUlasilamaz = false;           // sayfaGoruntusu ağ hatası ("ag") verir
    bool bilgiUlasilamaz = false;           // bilgiYaz ağ hatası verir

    // Grupla paylaşma (Aşama 4).
    QList<GrupKitabi> grup;                 // sunucudaki liste; damgası içeriğinden türer
    QHash<QString, QByteArray> kapaklar;    // kitap kimliği → kapak
    bool cevrimdisi = false;                // Aşama 4 uçları ağ hatası verir
    bool grupUcuYok = false;                // eski sunucu: liste 404
    QString grupHatasi;                     // doluysa Aşama 4 uçları bu kodla (grupHataDurumu) geri çevirir
    int grupHataDurumu = 0;
    bool grupta = false;                    // birak() yanıtı

    // Bağlantıdan ekle önizlemesi: kanca yoksa 404 not_found (önizlemesiz eski sunucu). Kancalar sınamanın; çağrılar
    // akışın iş havuzundan gelir (kayıt tutan kanca kendi kilidini kullanır).
    std::function<OnizlemeYaniti(const QByteArray& html, const QString& kodlama)> onizlemeBaslatKancasi;
    std::function<OnizlemeYaniti(const QString& kimlik)> onizlemeAlKancasi;
    std::function<OnizlemeYaniti(const QJsonArray& parcalar)> onizlemeMdKancasi;
    std::function<void(const QString& kimlik)> onizlemeSilKancasi;

    // ---- kayıt ----
    int cagriSayisi = 0;                    // her uç çağrısı
    QList<qint64> ofsetler, boylar;         // parcaGonder
    QStringList istenenDosyalar;            // dosyaParcasi yolları (sırayla)
    int asilParcaSayisi = 0;
    int yuklemeBaslatSayisi = 0;
    QStringList acikOturumlar;              // başlamış, tamamlanmamış ve kapatılmamış yüklemeler
    QStringList iptalIstekleri;             // yuklemeIptal kimlikleri (sırayla)
    QStringList kanitYanitlari;             // kanitGonder özetleri
    QStringList listeIstekleri;             // grupKitaplari'na verilen damgalar
    QStringList kapakIstekleri, eklenenler, birakilanlar;   // grupKapagi, ekle, birak kimlikleri
    QList<QPair<QString, QString>> paylasilanlar;           // paylas (kimlik, ad)
    QStringList sayfaIstekleri;             // sayfaGoruntusu: "<kitap>/<n>"
    QList<QStringList> bilgiler;            // bilgiYaz: {kitap, baslik, yazar}

    OnayDurumu onayDurumu() override;
    void onay(bool kabul) override;
    YuklemeBaslangici yuklemeBaslat(QString sha256, qint64 boyut, QString ad, QString bicim) override;
    ParcaSonucu parcaGonder(QString yuklemeId, qint64 ofset, QByteArray parca) override;
    void yuklemeIptal(QString yuklemeId) override;
    KitapDurumuYaniti durum(QString kitap) override;
    PaketManifesti paket(QString kitap) override;
    QByteArray dosyaParcasi(QString kitap, QString yol, qint64 ofset) override;
    QByteArray asilParcasi(QString kitap, qint64 ofset) override;
    void sil(QString kitap) override;
    QByteArray sayfaGoruntusu(const QString& kitap, int sayfa) override;
    void bilgiYaz(const QString& kitap, const QString& baslik, const QString& yazar) override;
    QString kanitGonder(QString yuklemeId, QString ozet) override;
    void paylas(QString kitap, QString ad) override;
    bool birak(QString kitap) override;
    QString ekle(QString kitap) override;
    std::optional<GrupListesi> grupKitaplari(QString surum) override;
    QByteArray grupKapagi(QString kitap, qint64 ofset) override;
    OnizlemeYaniti onizlemeBaslat(const QByteArray& html, const QString& kodlama) override;
    OnizlemeYaniti onizlemeAl(const QString& kimlik) override;
    OnizlemeYaniti onizlemeMd(const QJsonArray& parcalar) override;
    void onizlemeSil(const QString& kimlik) override;

private:
    void grupDenetle() const;
    QString sha_;
    qint64 boyut_ = 0, alinan_ = 0;
};

} // namespace kelam::sinama
