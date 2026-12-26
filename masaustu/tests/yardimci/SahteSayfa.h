#pragma once

// Motorun blok ağacının küçük benzetimi (Anytype JSON API v2): SayfaYazici ve NotEsitleyici sınamaları.

#include "cekirdek/anytype/EslemeKaydi.h"
#include "cekirdek/anytype/SayfaYazici.h"

#include <QDateTime>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QRegularExpression>
#include <QTimeZone>

#include <algorithm>
#include <functional>
#include <optional>
#include <utility>

namespace kelam::anytype {

using namespace Qt::StringLiterals;

// ---- Sahte sayfa: motorun blok ağacı (yalnız Okur'un kullandığı işlemler) ----
class SahteSayfa : public SayfaHedefi {
public:
    struct Dugum {
        QJsonObject alan;   // type, text, align…
        QString ebeveyn;
        QStringList cocuk;
    };
    QHash<QString, Dugum> d;
    QStringList kok;
    QJsonObject ozellikler;
    int sayac = 0;
    int surum = 1;             // etag; her değişiklikte artar
    qint64 degisme = 0;        // last_modified_date (ms); 0 → özellik yok
    bool arsiv = false;
    bool arsivGecikir = false;   // çöpte, ama okunuşta henüz görünmüyor (motor bayrağı gecikmeli koyar); yazım reddedilir
    int okumaHatasi = 0;       // >0: n. okuma düşer
    int okumaSayisi = 0;
    int yamaSayisi = 0, eklemeSayisi = 0, enCokIslem = 0, enCokBlok = 0;
    QList<QJsonArray> yamalar;
    QList<QJsonObject> eklemeler;   // bloklariEkle hedefleri
    std::function<QString(const QString&)> kanonik;   // motorun yazılanı kanonikleştirmesi
    // kanonik adlandırılmış kurallardan kurulduysa (ortak::kanonikKur) adları: örnek fikstüre "kanonik" olarak girer.
    QStringList kanonikKurallari;
    // Bu cihazın yerel durumu (SayfaYazici::YerelDefter): yarıda kalan eklemelerin izi, bozuk kaydın kopyası.
    QHash<QString, QString> defter;

    // Kesinti benzetimi: n. (1'den) bloklariEkle / yamala çağrısı düşer.
    enum class Kesinti { Dusur, YanitKayip, EksikKimlik, Reddet };   // Reddet: motor 4xx (uygulanmadı, kesin)
    int ekleHatasi = 0;
    Kesinti ekleKesintisi = Kesinti::Dusur;
    int yamaHatasi = 0;
    // Bir sonraki koşullu yama uygulanır ama yanıtı gelmez.
    bool yanitKaybi = false;
    bool etagsiz = false;   // yanıtlarda etag yok
    // Motor biçimi kipi (Aşama 3 Görev 5, C2): özellikler yazıldığı gibi saklanır ama motorun (heart v0.51.15; ölçüm
    // tst_anytype_sayfa_motor test_motor_ozellik_bicimleri) biçiminde okunur: seçim (`secimler`deki anahtar) tek öğeli ad
    // dizisidir (boşsa []), tarih milisaniyesizdir (…T09:30:00.000Z yazılır, …T09:30:00Z okunur); `false` ve `0` olduğu gibi
    // döner. Özelliğin tutmadığı seçenek adı yazılamaz: yamanın bütünü reddedilir (K5'in dayanağı).
    bool motorBicimi = false;
    QHash<QString, QStringList> secimler{{QStringLiteral("okur_durum"), {QStringLiteral("Okunuyor"), QStringLiteral("Bitti")}}};
    QJsonObject motorOzellikleri(const QJsonObject& oz) const
    {
        static const QRegularExpression kesirli(QStringLiteral("^(\\d{4}-\\d{2}-\\d{2}T\\d{2}:\\d{2}:\\d{2})\\.\\d+Z$"));
        QJsonObject o;
        for (auto it = oz.begin(); it != oz.end(); ++it) {
            const QJsonValue v = it.value();
            if (secimler.contains(it.key()) && v.isString())
                o[it.key()] = v.toString().isEmpty() ? QJsonArray() : QJsonArray{v};
            else if (const auto m = kesirli.match(v.toString()); v.isString() && m.hasMatch())
                o[it.key()] = QString(m.captured(1) + QStringLiteral("Z"));
            else
                o[it.key()] = v;
        }
        return o;
    }
    // Motorun kalıcı reddi (4xx): doğru dönen yama uygulanmaz.
    std::function<bool(const QJsonArray&)> reddet;
    // Bir sonraki koşullu yamadan hemen önce (okuma ile yazma arasında değişiklik); bir kez.
    std::function<void(SahteSayfa&)> kosulluOncesi;
    int islemSirasi = 0;
    QJsonObject olusan;   // son yamanın created_blocks'u
    // Her yamala'dan önce (eşzamanlı kullanıcı düzenlemesi).
    std::function<void(SahteSayfa&)> yamaOncesi;
    // Veriyle anlatılan koşullu kesinti (kosulluOncesi'nin ortak fikstüre girebilen hâli): `kosulluKesintiSirasi`. (1'den,
    // kosulluSayisi gibi baştan sayılır) koşullu yamadan hemen önce etag değişir, yama düşer ya da yanıtı kaybolur.
    // Dikkat (Yama, Görev 3 denetimi M2): `yamaHatasi = yamaSayisi + 1` etag, arşiv ve ret denetimlerinden ÖNCE kurulur ve
    // yalnız bir sonraki yamala'da tüketilir. Aynı koşullu yama etag uyuşmazlığı (ya da arşiv/ret) ile dönerse hata kurulu
    // kalır ve aynı işteki ya da sonraki işteki ilk yamala'yı düşürür; "n. koşullu yama düşer" değildir. Bugünkü rastgele
    // sınama işten sonra yamaHatasi = 0 yaptığı için sızmıyor. Kotlin sahte sayfası bu sırayı birebir izlemeli; davranış
    // değişirse ortak fikstürler (sayfa.json, not_esitle.json) yeniden üretilir.
    enum class KosulluKesinti { Yok, Etag, Yama, Yanit };
    KosulluKesinti kosulluKesinti = KosulluKesinti::Yok;
    int kosulluKesintiSirasi = 0;
    int kosulluSayisi = 0;
    // Ortak fikstür (OrtakSenaryo.h): açıkken SayfaHedefi çağrıları sırayla `cagrilar`a yazılır
    // ({"tur": "oku" | "ekle" (capa, bloklar) | "yamala" (islemler) | "yamalaKosullu" (etag, islemler)}).
    bool cagrilariKaydet = false;
    QJsonArray cagrilar;
    void cagri(QJsonObject o)
    {
        if (cagrilariKaydet && !icCagri) cagrilar.append(o);
    }
    bool icCagri = false;   // yamalaKosullu'nun içindeki yamala kendi başına sayılmaz

    QStringList& liste(const QString& e) { return e.isEmpty() ? kok : d[e].cocuk; }

    QString metinAyarla(const QString& t) const { return kanonik ? kanonik(t) : t; }

    bool hedef(const QJsonObject& op, QString* ebeveyn, int* konum, QString* hata)
    {
        auto var = [&](const QString& id) {
            if (!d.contains(id)) {
                *hata = u"bilinmeyen blok "_s + id;
                return false;
            }
            return true;
        };
        if (op.contains(u"after"_s)) {
            const QString x = op.value(u"after"_s).toString();
            if (!var(x)) return false;
            *ebeveyn = d[x].ebeveyn;
            *konum = int(liste(*ebeveyn).indexOf(x)) + 1;
        } else if (op.contains(u"before"_s)) {
            const QString x = op.value(u"before"_s).toString();
            if (!var(x)) return false;
            *ebeveyn = d[x].ebeveyn;
            *konum = int(liste(*ebeveyn).indexOf(x));
        } else if (op.contains(u"inside"_s)) {
            const QString x = op.value(u"inside"_s).toString();
            if (!var(x)) return false;
            *ebeveyn = x;
            *konum = op.value(u"position"_s).toString() == u"first"_s ? 0 : int(d[x].cocuk.size());
        } else {
            ebeveyn->clear();
            *konum = op.value(u"position"_s).toString() == u"first"_s ? 0 : int(kok.size());
        }
        return true;
    }

    bool ekle(const QString& ebeveyn, int konum, const QJsonArray& bloklar, QStringList* kimlikler, QString* hata)
    {
        QStringList yigin;
        int pos = konum;
        for (const QJsonValue& v : bloklar) {
            QJsonObject b = v.toObject();
            if (b.contains(u"id"_s)) {
                *hata = u"insert_blocks kimlik taşıyamaz"_s;
                return false;
            }
            const int r = b.value(u"relative_indent"_s).toInt();
            b.remove(u"relative_indent"_s);
            b.remove(u"indent"_s);
            b[u"text"_s] = metinAyarla(b.value(u"text"_s).toString());
            const QString id = u"b%1"_s.arg(++sayac);
            if (r == 0) {
                d.insert(id, Dugum{b, ebeveyn, {}});
                liste(ebeveyn).insert(pos++, id);
                yigin = {id};
            } else {
                if (r > yigin.size()) {
                    *hata = u"relative_indent sıçradı"_s;
                    return false;
                }
                const QString e = yigin[r - 1];
                d.insert(id, Dugum{b, e, {}});
                d[e].cocuk.append(id);
                yigin = yigin.mid(0, r);
                yigin.append(id);
            }
            if (kimlikler) kimlikler->append(id);
        }
        return true;
    }

    void altAgaciSil(const QString& id)
    {
        for (const QString& c : d[id].cocuk) altAgaciSil(c);
        d.remove(id);
    }

    bool altinda(const QString& id, const QString& ata) const
    {
        for (QString e = id; !e.isEmpty(); e = d.value(e).ebeveyn)
            if (e == ata) return true;
        return false;
    }

    bool islemUygula(const QJsonObject& op, QString* hata)
    {
        const QString tur = op.value(u"op"_s).toString();
        const QString id = op.value(u"id"_s).toString();
        if (tur == u"insert_blocks"_s) {
            QString e;
            int k = 0;
            if (!hedef(op, &e, &k, hata)) return false;
            if (op.value(u"blocks"_s).toArray().size() > 256) {
                *hata = u"256'dan çok blok"_s;
                return false;
            }
            QStringList kimlikler;
            if (!ekle(e, k, op.value(u"blocks"_s).toArray(), &kimlikler, hata)) return false;
            for (int j = 0; j < kimlikler.size(); ++j) olusan[u"ops[%1].blocks[%2]"_s.arg(islemSirasi).arg(j)] = kimlikler[j];
            return true;
        }
        if (tur == u"set_properties"_s) {
            const QJsonObject s = op.value(u"set"_s).toObject();
            if (motorBicimi)
                for (auto it = s.begin(); it != s.end(); ++it)
                    if (secimler.contains(it.key()) && !secimler.value(it.key()).contains(it.value().toString())) {
                        // Motorun iletisi (heart v0.51.15; tst_anytype_sayfa_motor test_motor_ozellik_bicimleri; ipucu hariç).
                        *hata = u"JSON API PATCH /v2/x: HTTP 400 validation_failed: option does not exist [ops[%1].set.%2: "
                                 "property \"%2\" has no option named \"%3\", and this request did not ask to create one]"_s
                                    .arg(QString::number(islemSirasi), it.key(), it.value().toString());
                        return false;
                    }
            for (auto it = s.begin(); it != s.end(); ++it) ozellikler[it.key()] = it.value();
            return true;
        }
        if (!d.contains(id)) {
            *hata = tur + u": bilinmeyen blok "_s + id;
            return false;
        }
        if (tur == u"update_block"_s) {
            const QJsonObject s = op.value(u"set"_s).toObject();
            for (auto it = s.begin(); it != s.end(); ++it)
                if (it.value().isNull())
                    d[id].alan.remove(it.key());   // motor: açık null alanı siler
                else
                    d[id].alan[it.key()] = it.key() == u"text"_s ? QJsonValue(metinAyarla(it.value().toString())) : it.value();
            if (d[id].alan.contains(u"checked"_s) && d[id].alan.value(u"type"_s).toString() != u"checkbox"_s) {
                *hata = u"JSON API PATCH /v2/x: HTTP 400 validation_failed: property \"checked\" is not allowed"_s;
                return false;
            }
            return true;
        }
        if (tur == u"move_block"_s) {
            for (const char* a : {"after", "before", "inside"})
                if (op.contains(QLatin1String(a)) && altinda(op.value(QLatin1String(a)).toString(), id)) {
                    *hata = u"kendi alt ağacına taşıma"_s;
                    return false;
                }
            liste(d[id].ebeveyn).removeAll(id);
            QString e;
            int k = 0;
            if (!hedef(op, &e, &k, hata)) return false;
            d[id].ebeveyn = e;
            liste(e).insert(k, id);
            return true;
        }
        if (tur == u"delete_block"_s) {
            // Okur alt ağaç silmez (görmediği kullanıcı çocuğu da giderdi): recursive hiç kullanılmamalı.
            if (op.contains(u"recursive"_s)) {
                *hata = u"recursive silme yasak"_s;
                return false;
            }
            if (!d[id].cocuk.isEmpty()) {   // motorun iletisi (heart v2 edit.go)
                *hata = u"JSON API PATCH /v1/x: HTTP 400 validation_failed: block \"%1\" has %2 descendant blocks; "
                         "set recursive to delete them"_s.arg(id).arg(d[id].cocuk.size());
                return false;
            }
            liste(d[id].ebeveyn).removeAll(id);
            altAgaciSil(id);
            return true;
        }
        *hata = u"bilinmeyen işlem "_s + tur;
        return false;
    }

    // --- SayfaHedefi ---
    bool bloklariEkle(const QJsonObject& capa, const QJsonArray& bloklar, QStringList* kimlikler, QString* hata) override
    {
        cagri({{u"tur"_s, u"ekle"_s}, {u"capa"_s, capa}, {u"bloklar"_s, bloklar}});
        ++eklemeSayisi;
        eklemeler << capa;
        if (kimlikler) kimlikler->clear();
        if (bloklar.size() > 1024) {
            *hata = u"bir PATCH'te 1024'ten çok blok"_s;
            return false;
        }
        QString e;
        int k = 0;
        if (!hedef(capa, &e, &k, hata)) return false;
        if (eklemeSayisi == ekleHatasi) {
            *hata = ekleKesintisi == Kesinti::Reddet ? u"JSON API PATCH /v1/x: HTTP 400 validation_failed: sınama"_s
                                                    : u"sınama: ekleme düştü"_s;
            if (ekleKesintisi == Kesinti::Dusur || ekleKesintisi == Kesinti::Reddet) return false;
            QStringList l;
            ekle(e, k, bloklar, &l, hata);
            if (ekleKesintisi == Kesinti::YanitKayip) return false;   // motor uyguladı, yanıt gelmedi
            if (kimlikler) *kimlikler = l.mid(0, l.size() - 1);
            return true;
        }
        return ekle(e, k, bloklar, kimlikler, hata);
    }
    bool yamala(const QJsonArray& islemler, QString* hata) override
    {
        cagri({{u"tur"_s, u"yamala"_s}, {u"islemler"_s, islemler}});
        ++yamaSayisi;
        if (yamaOncesi) yamaOncesi(*this);
        if (yamaSayisi == yamaHatasi) {
            *hata = u"sınama: yama düştü"_s;
            return false;
        }
        enCokIslem = std::max(enCokIslem, int(islemler.size()));
        yamalar << islemler;
        if (islemler.size() > 512) {
            *hata = u"512'den çok işlem"_s;
            return false;
        }
        // Toplu ve atomik: kopyada uygula, başarıysa al.
        SahteSayfa kopya = *this;
        for (int i = 0; i < islemler.size(); ++i) {
            kopya.islemSirasi = i;
            if (!kopya.islemUygula(islemler[i].toObject(), hata)) return false;
        }
        d = kopya.d;
        kok = kopya.kok;
        ozellikler = kopya.ozellikler;
        sayac = kopya.sayac;
        olusan = kopya.olusan;
        ++surum;
        return true;
    }
    std::optional<QJsonObject> yamalaKosullu(const QJsonArray& islemler, const QString& etag, QString* hata) override
    {
        cagri({{u"tur"_s, u"yamalaKosullu"_s}, {u"etag"_s, etag}, {u"islemler"_s, islemler}});
        if (kosulluOncesi) std::exchange(kosulluOncesi, {})(*this);
        if (++kosulluSayisi == kosulluKesintiSirasi) {
            switch (std::exchange(kosulluKesinti, KosulluKesinti::Yok)) {
            case KosulluKesinti::Etag: ++surum; break;
            case KosulluKesinti::Yama: yamaHatasi = yamaSayisi + 1; break;
            case KosulluKesinti::Yanit: yanitKaybi = true; break;
            case KosulluKesinti::Yok: break;
            }
        }
        if (!etag.isEmpty() && etag != etagi()) {
            *hata = u"JSON API PATCH /v2/x: HTTP 409 etag_mismatch"_s;
            return std::nullopt;
        }
        if (arsiv || arsivGecikir) {
            *hata = u"JSON API PATCH /v2/x: HTTP 409 object_archived"_s;
            return std::nullopt;
        }
        if (reddet && reddet(islemler)) {
            *hata = u"JSON API PATCH /v2/x: HTTP 400 validation_failed: sınama"_s;
            return std::nullopt;
        }
        olusan = QJsonObject();
        icCagri = true;
        const bool tamam = yamala(islemler, hata);
        icCagri = false;
        if (!tamam) return std::nullopt;
        if (yanitKaybi) {
            yanitKaybi = false;
            *hata = u"sınama: yanıt gelmedi"_s;
            return std::nullopt;
        }
        return QJsonObject{{u"etag"_s, etagsiz ? QString() : etagi()}, {u"created_blocks"_s, olusan}};
    }
    QString etagi() const { return u"e%1"_s.arg(surum); }
    std::optional<QJsonObject> oku(QString* hata) override
    {
        cagri({{u"tur"_s, u"oku"_s}});
        if (++okumaSayisi == okumaHatasi) {
            if (hata) *hata = u"sınama: okuma düştü"_s;
            return std::nullopt;
        }
        QJsonArray bloklar;
        std::function<void(const QString&, int)> gez = [&](const QString& id, int girinti) {
            QJsonObject o = d[id].alan;
            o[u"id"_s] = id;
            o[u"indent"_s] = girinti;
            bloklar.append(o);
            for (const QString& c : d[id].cocuk) gez(c, girinti + 1);
        };
        for (const QString& id : kok) gez(id, 0);
        QJsonObject oz = ozellikler;
        if (motorBicimi) oz = motorOzellikleri(oz);
        if (degisme > 0) oz[u"last_modified_date"_s] = QDateTime::fromMSecsSinceEpoch(degisme, QTimeZone::UTC).toString(Qt::ISODate);
        if (arsiv) oz[u"is_archived"_s] = true;
        QJsonObject o{{u"blocks"_s, bloklar}, {u"properties"_s, oz}, {u"etag"_s, etagsiz ? QString() : etagi()}};
        return o;
    }

    // --- kullanıcının Anytype'taki eylemleri ---
    QString kullaniciEkle(const QJsonObject& hedefOp, const QString& metin)
    {
        QString e, hata;
        int k = 0;
        if (!hedef(hedefOp, &e, &k, &hata)) return {};
        QStringList id;
        ekle(e, k, QJsonArray{QJsonObject{{u"type"_s, u"paragraph"_s}, {u"text"_s, metin}}}, &id, &hata);
        return id.value(0);
    }

    QJsonArray bloklarListesi() { return oku(nullptr)->value(u"blocks"_s).toArray(); }

    // "girinti|tür|metin" satırları.
    QStringList duzen()
    {
        QStringList s;
        for (const QJsonValue& v : bloklarListesi()) {
            const QJsonObject o = v.toObject();
            s << u"%1|%2|%3"_s.arg(o.value(u"indent"_s).toInt()).arg(o.value(u"type"_s).toString(),
                     o.value(u"text"_s).toString());
        }
        return s;
    }
    QString metni(const QString& id) const { return d.value(id).alan.value(u"text"_s).toString(); }
    EslemeKaydi kayit() const { return EslemeKaydi::parcalardan(ozellikler); }
};

// Sayfanın yanındaki yerel defter.
inline SayfaYazici::YerelDefter defteri(SahteSayfa& s)
{
    SayfaYazici::YerelDefter d;
    d.oku = [&s](const QString& ad) { return s.defter.value(ad); };
    d.yaz = [&s](const QString& ad, const QString& deger) { s.defter.insert(ad, deger); };
    return d;
}

}  // namespace kelam::anytype
