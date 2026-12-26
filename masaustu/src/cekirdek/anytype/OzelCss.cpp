#include "cekirdek/anytype/OzelCss.h"

#include <QList>
#include <QStringView>

#include <utility>

using namespace Qt::StringLiterals;

namespace kelam::anytype {

namespace {

const QString kBaslangic = u"/* okur:baslangic */"_s;
const QString kSon = u"/* okur:son */"_s;

// Dosyadan çıkarılacak [bas, son) aralığı: tam bir Okur bölümü ya da eşi olmayan tek bir işaret.
struct Aralik {
    qsizetype bas;
    qsizetype son;
    bool bolum;
    bool satirPaylasimi = false; // aynı satırda başka yazı var
};

// Aralığın çevresindeki satırda yalnız boşluk varsa aralığı satır başına ve satır sonunun ardına genişletir. Satırı
// kullanıcının içeriğiyle paylaşıyorsa olduğu gibi bırakır (`satirPaylasimi`): o satırın öbür karakterleri ve satır sonu
// kullanıcınındır.
Aralik satiraGenislet(const QString& m, Aralik a)
{
    const auto bosluk = [](QChar c) { return c == u' ' || c == u'\t'; };
    a.satirPaylasimi = true;
    qsizetype b = a.bas;
    while (b > 0 && bosluk(m[b - 1]))
        --b;
    if (b > 0 && m[b - 1] != u'\n')
        return a;
    qsizetype s = a.son;
    while (s < m.size() && bosluk(m[s]))
        ++s;
    if (s < m.size() && m[s] == u'\r')
        ++s;
    if (s < m.size() && m[s] != u'\n')
        return a;
    return {b, qMin(s + 1, m.size()), a.bolum};
}

// Çıkarılacak bütün aralıklar, dosyadaki sırayla. Bitiş, kendinden önceki en yakın (kullanılmamış) başlangıçla eşleşir ve
// arası tam bölümdür. Eşi olmayan işaretin çevresinde neyin Okur'un olduğu bilinemez: yalnız işaretin satırı alınır; satırı
// başka yazıyla paylaşıyorsa o da alınmaz (A3-12: kullanıcının yorumunun kapanışı olabilir). Tek istisna: bırakılan bir
// başlangıçtan sonraki eşsiz bitişten işaretin kendisi alınır; ikisi de kalsaydı aradaki bölüm çıkınca birbiriyle eşleşir,
// sonraki çağrı aralarındaki kullanıcı kurallarını bölüm sanıp silerdi.
QList<Aralik> okurAraliklari(const QString& m)
{
    QList<Aralik> sonuc;
    qsizetype acik = -1;
    bool baslangicKaldi = false;
    const auto yetim = [&](qsizetype yer, const QString& isaret) {
        const Aralik a = satiraGenislet(m, {yer, yer + isaret.size(), false});
        if (!a.satirPaylasimi || (baslangicKaldi && isaret == kSon))
            sonuc.append(a);
        else if (isaret == kBaslangic)
            baslangicKaldi = true;
    };
    qsizetype yer = 0;
    while (true) {
        const qsizetype b = m.indexOf(kBaslangic, yer);
        const qsizetype s = m.indexOf(kSon, yer);
        if (b < 0 && s < 0)
            break;
        if (s < 0 || (b >= 0 && b < s)) {
            if (acik >= 0)
                yetim(acik, kBaslangic);
            acik = b;
            yer = b + kBaslangic.size();
        } else {
            yer = s + kSon.size();
            if (acik >= 0)
                sonuc.append(satiraGenislet(m, {acik, yer, true}));
            else
                yetim(s, kSon);
            acik = -1;
        }
    }
    if (acik >= 0)
        yetim(acik, kBaslangic);
    return sonuc;
}

QString birTurBirlestir(const QString& mevcut, const QString& okurBolumu)
{
    QString sonuc;
    const auto bolumuEkle = [&] {
        if (!sonuc.isEmpty() && !sonuc.endsWith(u'\n'))
            sonuc += u'\n';
        sonuc += okurBolumu;
    };
    bool eklendi = false;
    qsizetype yer = 0;
    for (const Aralik& a : okurAraliklari(mevcut)) {
        sonuc += QStringView(mevcut).sliced(yer, a.bas - yer);
        if (a.bolum && !eklendi) {
            bolumuEkle();
            eklendi = true;
        }
        yer = a.son;
    }
    sonuc += QStringView(mevcut).sliced(yer);
    if (!eklendi)
        bolumuEkle();
    return sonuc;
}

QString birTurCikar(const QString& mevcut)
{
    QString sonuc;
    qsizetype yer = 0;
    for (const Aralik& a : okurAraliklari(mevcut)) {
        sonuc += QStringView(mevcut).sliced(yer, a.bas - yer);
        yer = a.son;
    }
    return sonuc + mevcut.sliced(yer);
}

// Bir tam bölümle aynı satırdaki yetim işaret ancak bölüm ayrılınca kendi satırında yalnız kalır: sonuç değişmeyene dek
// yinelenir. Her yeni tur en az bir işaret eksiltir.
template <typename Tur> QString durulanaDek(QString metin, const Tur& tur)
{
    while (true) {
        QString yeni = tur(metin);
        if (yeni == metin)
            return metin;
        metin = std::move(yeni);
    }
}

} // namespace

QString okurBolumu(const QByteArray& yaziTipiTtf)
{
    // Yalnız Arapça aralıklar Okur Herkul'le çizilir; Latin harfler Anytype'ın kendi yazı tipinde kalır.
    // Editör kuralı: Anytype editörünün metin alanları (`.editable`, boş satır ipucu `.placeholder`; anytype-ts
    // src/ts/component/form/editable.tsx) font ailesini gövdeden ('Inter', src/scss/common.scss) devralır; ailenin
    // başına "Okur Herkul" konur, aile unicode-range sayesinde yalnız Arapça karakterlerde kullanılır.
    // Satır içi kod (`.markup`) kendi ailesini ('Plex') korur.
    return kBaslangic + u"\n"_s
        + u"@font-face {\n"_s
        + u"  font-family: \"Okur Herkul\";\n"_s
        + u"  src: url(data:font/ttf;base64,"_s + QString::fromLatin1(yaziTipiTtf.toBase64()) + u");\n"_s
        + u"  unicode-range: U+0600-06FF, U+0750-077F, U+08A0-08FF, U+FB50-FDFF, U+FE70-FEFF;\n"_s
        + u"}\n"_s
        + u".block.blockText .editableWrap .editable,\n"_s
        + u".block.blockText .editableWrap .placeholder {\n"_s
        + u"  font-family: \"Okur Herkul\", \"Inter\", sans-serif;\n"_s
        + u"}\n"_s
        + kSon + u"\n"_s;
}

QString birlestir(const QString& mevcut, const QString& okurBolumu)
{
    return durulanaDek(mevcut, [&](const QString& m) { return birTurBirlestir(m, okurBolumu); });
}

QString cikar(const QString& mevcut)
{
    return durulanaDek(mevcut, birTurCikar);
}

} // namespace kelam::anytype
