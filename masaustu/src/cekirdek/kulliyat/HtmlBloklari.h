#pragma once

// Pırlanta sayfa HTML'i → bloklar. Android Jsoup ile ağaçlar (parseBodyFragment); burada
// külliyattaki HTML'in alt kümesi için Jsoup'un (HTML5 ağaç kurucusunun) aynı ağacı kurduğu
// küçük bir ayrıştırıcı var: html::parcala. HtmlBloklari, HerkulCorpus.HtmlBlocks aktarımıdır:
// bölüm metni ve blok sınırları Android'dekiyle aynıdır; blok türleri, eğik/kalın sınıfları, bozuk
// <br>'ler ve not numarası masaüstünün ekidir ve metne dokunmaz.

#include "cekirdek/kulliyat/Modeller.h"

#include <QHash>
#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>

#include <optional>
#include <utility>

namespace kelam {

class MetinKurucu;

namespace html {

struct Dugum {
    bool metinMi = false;
    QString ad;                                       // öğe adı, küçük harf ("p", "o:p")
    QList<std::pair<QString, QString>> oznitelikler;  // ad küçük harf; yinelenen adda ilki
    QString metin;                                    // metin düğümü: varlıklar çözülmüş, CR olduğu gibi
    QList<int> cocuklar;                              // Agac::dugumler içindeki sıralar

    QString oznitelik(QStringView ad) const;          // yoksa boş
};

struct Agac {
    QList<Dugum> dugumler;
    QList<int> kokler;   // gövdenin doğrudan çocukları
    const Dugum& dugum(int i) const { return dugumler[i]; }
    bool metniVar(int i) const;   // Jsoup Element.hasText: boşluk dışı metin içeren alt düğüm var mı
};

// Gövde parçası olarak ayrıştırır (Jsoup.parseBodyFragment).
Agac parcala(const QString& html);

} // namespace html

// Sayfa HTML'ini bloklara böler; her metin düğümü bölüm metnine girer.
class HtmlBloklari {
public:
    explicit HtmlBloklari(MetinKurucu& metin) : m_metin(metin) {}
    QList<Blok> ayristir(const QString& html);
    // Son ayristir'in Görev 9 biçimli (InDesign, Word, Calibre) işaretlerinin hedefleri. Bu işaretlerin notu bölümde
    // (ya da kitapta) bulunmazsa işaret düz yazıya döner (Kulliyat): yalnız sınıfa bakan kural yanlış nota götürür (O16).
    const QSet<QString>& dogrulanacakHedefler() const { return m_dogrulanacak; }

private:
    struct Bicem {
        bool kalin = false;
        bool egik = false;
        bool arapca = false;
        bool alinti = false;       // blockquote içinde
        bool notBagi = false;      // not bağlantısı (<a>) içinde; bkz. Parca::numara
        std::optional<QString> hedef;
    };

    void gez(int dugum, const Bicem& bicem);
    void oge(int dugum, const Bicem& bicem);
    void basla(const QString& ad, const QString& siniflar, bool farsca = false, bool alinti = false);
    void bosalt();

    MetinKurucu& m_metin;
    html::Agac m_agac;
    QList<Blok> m_bloklar;
    // Kotlin'de çapa kümesi bloğa başvuruyla verilir ve sonradan da büyüyebilir; bu yüzden
    // kümeler ayrı tutulur, bloklar kümenin sırasını bilir.
    QList<QSet<QString>> m_capaKumeleri;
    QList<int> m_blokCapasi;
    int m_capa = 0;
    QStringList m_bekleyenNotlar;      // _idFootnote div kimlikleri: sonraki bloğun başındaki not
    QHash<QString, int> m_notCapalari; // açık bloğun Word not çapaları
    QSet<QString> m_dogrulanacak;
    std::optional<QList<Parca>> m_parcalar;
    BlokTuru m_tur = BlokTuru::Paragraf;
    bool m_wordNotu = false;
    int m_derinlik = 1;
    Hiza m_hiza = Hiza::IkiYana;
};

} // namespace kelam
