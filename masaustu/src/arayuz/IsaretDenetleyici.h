#pragma once

// Okuyucunun işaret işlemleri (QML IsaretDenetleyici; seçim çubuğu ve vurgu menüsü, okuma araçları Task 5). Okuyucunun
// seçiminden ya da çizilen bir işaretten Android'in düzenlemelerini kurar ve IsaretVekili'ne yazar (iyimser: okuyucu
// aynı olay döngüsü turunda yeni listeyi alır, çapalama işi çizer). GUI iş parçacığında; külliyata ve SQLite'a
// dokunmaz (bölüm metni okuyucunun yüklü bölümünden).
//
//   vurgula(yuva)       ReaderViewModel.replaceAnnotationRange: seçim → araligiDegistir(highlight, renkBasvurusu);
//                       yuva verilmezse (< 0) renk kendiliğinden (Görev 9b, §7.10): seçimin başladığı kitap sayfasında
//                       kullanılmayan ilk yuva (anytype::vurguRenkYuvasi; örtülen/kırpılan vurgular kalan hâlleriyle);
//                       P44: "Not al" notlarına dokunulmaz, notlu vurgu korunur (yeni vurgu çakışmayan parçalara);
//                       seçim tümüyle notlu vurgunun içindeyse vurgu olmaz, bildirim(NOTLU_VURGU_KORUNDU);
//                       mevcut = bölümün çapalanmış işaretleri (Android _readerNotes: çözülmüş aralıklarla,
//                       çözülemeyenler yok). Seçim temizlenir.
//   notAl()             "Not al" (Görev 9, §7.1): seçimden taslak {isaret (Isaret), anahtar, bolum, nokta, yeni: true, sayfa: kitap sayfasının kimliği}; kayıt
//                       yazmaz (Defter taslağı ilk yazıyla kaydeder: DefterModeli::notAl). Seçim metni boyamaz (NOT_RENGI);
//                       not noktası seçimin bittiği cümlenin sonu (anytype::cumleSonu; endLocatorJson). Seçim temizlenir.
//                       Seçim yoksa boş. notAl(anahtar): var olan işaretin (vurgunun notu) kaydı, yeni: false.
//   sayfaNotu()         "Sayfaya not" (tasarım 2026-12-24 §3): seçimsiz notAl. Ekranda biten son cümle (anytype::
//                       sayfaNotuAraligi) seçilip "Not al" denmiş gibi, aynı harita; ayrıca notlu: o kitap sayfasında yazılı
//                       vurgusuz not var (Defter ona yönlendirir), sira: notun ekran sayfası. Çift sayfada `tercih` (son
//                       basılan ekran sayfası; gösterilmiyorsa sol), onda yazı yoksa öbürü. Yazı
//                       yoksa (yalnız resim) boş. Kayıt yazmaz, seçime dokunmaz.
//   kopyala()           seçimin düz metni panoya (QClipboard).
//   isaret(anahtar)     {anahtar, tur, yuva (palette yoksa -1), not, secili, bolum, bas, son (çözülmüş; yoksa kayıtlı)}
//   renkDegistir        yalnız color = renkBasvurusu(yuva, tur), yerinde (konumlar ve not aynen); bölüm notunda no-op.
//   notYaz              yalnız note (boş → düz vurgu; metni boyamayan kayıt silinir, P38).
//   sil(anahtar)        ReaderViewModel.removeAnnotationRange: araligiKaldir(çözülmüş bas, son, tur, anahtar; P44:
//                       aralıktaki "Not al" notları ve öbür notlu işaretler kalır); bölüm notu ya
//                       da çözülmemiş işaret doğrudan silinir.
//   yerImiDegistir()    gösterilen sayfada yer imi varsa siler ("Yer imi kaldırıldı"), yoksa konumHami'nde yeniYerImi
//                       ("Yer imi eklendi").
//   yerImiSil(anahtar)  açık kitabın o yer imini siler ("Yer imi kaldırıldı"; İçindekiler'in Yer imleri sekmesi).

#include "arayuz/OkuyucuDenetleyici.h"   // QML özelliğinin türü tam tanımlı olmalı
#include "cekirdek/isaret/IsaretBelgeleri.h"

#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

#include <functional>
#include <memory>
#include <optional>

namespace kelam {

class IsaretVekili;

class IsaretDenetleyici : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(kelam::OkuyucuDenetleyici* okuyucu READ okuyucu WRITE setOkuyucu NOTIFY okuyucuDegisti)
    // Seçim çubuğunun renk noktaları: varsayılan palet (yuva 0–5, "#RRGGBB").
    Q_PROPERTY(QStringList palet READ palet CONSTANT)

public:
    // Seçim tümüyle notlu bir vurgunun içindeyken Vurgula'nın kısa bilgisi (P44).
    static inline const QString NOTLU_VURGU_KORUNDU = QStringLiteral("Notlu vurgu korundu; üstüne yeni vurgu yapılmadı");

    explicit IsaretDenetleyici(QObject* ebeveyn = nullptr);   // IsaretVekili::ornek(), duvar saati
    IsaretDenetleyici(IsaretVekili* vekil, std::function<qint64()> saat, QObject* ebeveyn = nullptr);
    ~IsaretDenetleyici() override;

    OkuyucuDenetleyici* okuyucu() const { return okuyucu_; }
    void setOkuyucu(OkuyucuDenetleyici* okuyucu);

    Q_INVOKABLE void vurgula(int yuva = -1);   // yuva < 0: kendiliğinden (anytype::vurguRenkYuvasi)
    Q_INVOKABLE QVariantMap notAl(const QString& anahtar = QString());
    Q_INVOKABLE QVariantMap sayfaNotu(int tercih = -1);
    Q_INVOKABLE QString sayfaKimligi(int sira) const;   // ekran sayfasının kitap sayfası (sayfaNotu().sayfa gibi); yoksa boş
    Q_INVOKABLE void kopyala();
    Q_INVOKABLE QVariantMap isaret(const QString& anahtar) const;
    Q_INVOKABLE void renkDegistir(const QString& anahtar, int yuva);
    Q_INVOKABLE void notYaz(const QString& anahtar, const QString& metin);
    Q_INVOKABLE void sil(const QString& anahtar);
    Q_INVOKABLE void yerImiDegistir();
    Q_INVOKABLE void yerImiSil(const QString& anahtar);
    QStringList palet() const;

signals:
    void okuyucuDegisti();
    void bildirim(const QString& metin);

private:
    std::optional<Isaret> kayitli(const QString& anahtar) const;   // açık kitabın (kayıtlı ofsetlerle)
    // Bölümün çapalanmış işaretleri, Isaret olarak (bas/son çözülmüş; çözülemeyenler yok).
    QList<Isaret> cozulmusMevcut(int bolum) const;

    QPointer<IsaretVekili> vekil_;
    std::function<qint64()> saat_;
    QPointer<OkuyucuDenetleyici> okuyucu_;
};

} // namespace kelam
