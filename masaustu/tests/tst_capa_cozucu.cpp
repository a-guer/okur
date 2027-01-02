// Android HighlightAnchorResolverTest'in 8 durumu: aynı girdiler, aynı beklenen aralıklar.
#include <QtTest>

#include "cekirdek/konum/CapaCozucu.h"

using namespace kelam;
using namespace Qt::StringLiterals;

using Aralik = CapaCozucu::Aralik;

namespace {

// findOverlappingResolvedNotes: seçimin çözülmüş aralığıyla kesişen (aynı bölümdeki) not aralıkları.
struct Not {
    int bolum, bas, son;
    QString secili;
    bool operator==(const Not&) const = default;
};

QList<Not> kesisenNotlar(const QString& metin, const QList<Not>& notlar, int bolum, int depoBas, int depoSon,
                         const QString& secili, const QString& basJson, const QString& sonJson)
{
    const auto referans = CapaCozucu::referans(basJson, sonJson, secili);
    const auto secim = CapaCozucu::coz(metin, depoBas, depoSon, secili, referans);
    if (!secim)
        return {};
    QList<Not> sonuc;
    for (const Not& n : notlar)
        if (n.bolum == bolum && n.bas < secim->son && n.son > secim->bas)
            sonuc.append(n);
    return sonuc;
}

} // namespace

class TstCapaCozucu : public QObject {
    Q_OBJECT

private slots:
    void sifir_tabanli_bozuk_araligi_benzersiz_alintiyla_onarir()   // repairsBadZeroBasedRangeUsingUniqueQuote
    {
        const QString metin = u"Opening text. Sentence A is here. Closing text."_s;
        const QString alinti = u"Sentence A is here."_s;
        QCOMPARE(CapaCozucu::coz(metin, 0, int(alinti.size()), alinti), std::optional(Aralik{14, 14 + int(alinti.size())}));
    }

    void tekrarlanan_alintida_baglamla_secer()   // usesContextToDisambiguateRepeatedQuote
    {
        const QString metin = u"first before repeated sentence after one. second before repeated sentence after two."_s;
        const QString alinti = u"repeated sentence"_s;
        const int beklenen = int(metin.lastIndexOf(alinti));
        MetinReferansi r;
        r.exact = alinti;
        r.prefix = u"second before "_s;
        r.suffix = u" after two"_s;
        QCOMPARE(CapaCozucu::coz(metin, 1, int(alinti.size()) + 1, alinti, r),
                 std::optional(Aralik{beklenen, beklenen + int(alinti.size())}));
    }

    void baglamsiz_tekrarda_ilerlemeyle_secer()   // usesProgressionWhenRepeatedQuoteHasNoContext
    {
        const QString metin = u"same sentence. middle middle middle. same sentence."_s;
        const QString alinti = u"same sentence"_s;
        const int beklenen = int(metin.lastIndexOf(alinti));
        MetinReferansi r;
        r.exact = alinti;
        r.progression = 0.9;
        QCOMPARE(CapaCozucu::coz(metin, 1, int(alinti.size()) + 1, alinti, r),
                 std::optional(Aralik{beklenen, beklenen + int(alinti.size())}));
    }

    void v2_konumu_yanlis_ama_metni_tutan_araligi_reddeder()   // v2PositionRejectsWrongButTextuallyValidDuplicateRange
    {
        const QString metin = u"same sentence. middle middle middle. same sentence."_s;
        const QString alinti = u"same sentence"_s;
        const int beklenen = int(metin.lastIndexOf(alinti));
        MetinReferansi r;
        r.exact = alinti;
        r.textPosition = beklenen;
        r.textLength = int(metin.size());
        r.progression = 0.9;
        QCOMPARE(CapaCozucu::coz(metin, 0, int(alinti.size()), alinti, r),
                 std::optional(Aralik{beklenen, beklenen + int(alinti.size())}));
    }

    void html_ve_okuyucu_bosluk_farklarini_esler()   // matchesHtmlAndReaderWhitespaceDifferences
    {
        const QString metin = u"alpha\n\tbeta gamma"_s;
        const QString alinti = u"alpha beta​gamma"_s;
        QCOMPARE(CapaCozucu::coz(metin, 9, 12, alinti), std::optional(Aralik{0, int(metin.size())}));
    }

    void alinti_yoksa_bos()   // returnsNullWhenQuoteCannotBeFound
    {
        QCOMPARE(CapaCozucu::coz(u"chapter text"_s, 0, 4, u"missing sentence"_s), std::nullopt);
    }

    void secim_tek_kelimeyken_kayitli_vurguyu_bulur()   // findsSavedHighlightWhenWebSelectionIsOnlyOneWordInsideIt
    {
        const QString metin = u"Opening text. Sentence A is highlighted. Closing text."_s;
        const QString cumle = u"Sentence A is highlighted."_s;
        const int cumleBas = int(metin.indexOf(cumle));
        const QString kelime = u"highlighted"_s;
        const Not n{2, cumleBas, cumleBas + int(cumle.size()), cumle};
        QCOMPARE(kesisenNotlar(metin, {n}, 2, 0, int(kelime.size()), kelime, {}, {}), QList<Not>{n});
    }

    void cozulemeyen_secim_vurguyla_eslesmez()   // doesNotMatchHighlightWhenWebSelectionCannotBeResolved
    {
        const Not n{2, 0, 10, u"chapter"_s};
        QVERIFY(kesisenNotlar(u"chapter text"_s, {n}, 2, 0, 7, u"missing"_s, {}, {}).isEmpty());
    }

    // parseHighlightTextReference ayrıntıları (Android davranışı).
    void referans_ayrisir()
    {
        QCOMPARE(CapaCozucu::referans({}, {}, u"x"_s), std::nullopt);
        QCOMPARE(CapaCozucu::referans(u"{"_s, {}, u"x"_s), std::nullopt);
        const auto v1 = CapaCozucu::referans(u"{\"prefix\":\"ön\",\"suffix\":\"son\",\"textPosition\":-4}"_s, {}, u"seçili"_s);
        QVERIFY(v1);
        QCOMPARE(v1->exact, u"seçili"_s);      // exact yok → seçili metin
        QCOMPARE(v1->prefix, u"ön"_s);
        QCOMPARE(v1->suffix, QString());       // version < 2: suffix okunmaz
        QCOMPARE(v1->textPosition, std::optional(0));   // negatif → 0
        QCOMPARE(v1->textLength, std::nullopt);
        QCOMPARE(v1->progression, std::nullopt);
        const auto v2 = CapaCozucu::referans(u"{\"version\":2,\"exact\":\"a\",\"suffix\":\"s\",\"progression\":0.5}"_s,
                                             u"{\"textLength\":80}"_s, u"b"_s);
        QVERIFY(v2);
        QCOMPARE(v2->exact, u"a"_s);
        QCOMPARE(v2->suffix, u"s"_s);
        QCOMPARE(v2->textLength, std::optional(80));   // bitiş konumundan
        QCOMPARE(v2->progression, std::optional(0.5));
    }
};

QTEST_GUILESS_MAIN(TstCapaCozucu)
#include "tst_capa_cozucu.moc"
