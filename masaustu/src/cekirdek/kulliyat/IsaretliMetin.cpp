// HerkulCorpus.kt `marked`, `styledRuns`, `prayer` aktarımı: dua, Arapça kitap ve tesbihat girdileri.

#include "cekirdek/kulliyat/MetinKurucu.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QMetaType>
#include <QRegularExpression>
#include <QVariant>

#include <utility>

namespace kelam::ic {

namespace {

const QRegularExpression& isaretBolucu()
{
    static const QRegularExpression d(QStringLiteral(R"(\+[^+]+\+|>[^>]+>)"));
    return d;
}
const QRegularExpression& vurgu()
{
    static const QRegularExpression d(QStringLiteral(R"(\$([^$]+)\$)"));
    return d;
}
const QRegularExpression& kalin()
{
    static const QRegularExpression d(QStringLiteral(R"(\*([^*]+)\*)"));
    return d;
}

// Kotlin'deki PRAYER_FIELDS, sırası önemli.
const std::pair<const char16_t*, const char16_t*> duaAlanlari[] = {
    {u"description", u"tr"}, {u"arabic", u"ar"}, {u"ar", u"ar"}, {u"latin", u"tr"},
    {u"tr", u"tr"},          {u"meaning", u"tr"}, {u"mana", u"tr"},
};

// `$…$` (eğik) sonra `*…*` (kalın) uygulanır, işaretler düşer; işaretler hiçbir zaman metin sayılmaz.
QList<Parca> bicimliParcalar(const QString& govde, MetinKurucu& metin)
{
    QString ilk;
    QList<bool> ilkEgik;
    qsizetype son = 0;
    for (auto it = vurgu().globalMatch(govde); it.hasNext();) {
        const auto e = it.next();
        for (qsizetype i = son; i < e.capturedStart(); ++i) {
            ilk += govde[i];
            ilkEgik << false;
        }
        for (qsizetype i = e.capturedStart() + 1; i < e.capturedEnd() - 1; ++i) {
            ilk += govde[i];
            ilkEgik << true;
        }
        son = e.capturedEnd();
    }
    for (qsizetype i = son; i < govde.size(); ++i) {
        ilk += govde[i];
        ilkEgik << false;
    }

    QString harfler;
    QList<std::pair<bool, bool>> bicemler;   // (eğik, kalın)
    son = 0;
    for (auto it = kalin().globalMatch(ilk); it.hasNext();) {
        const auto e = it.next();
        for (qsizetype i = son; i < e.capturedStart(); ++i) {
            harfler += ilk[i];
            bicemler << std::pair{ilkEgik[i], false};
        }
        for (qsizetype i = e.capturedStart() + 1; i < e.capturedEnd() - 1; ++i) {
            harfler += ilk[i];
            bicemler << std::pair{ilkEgik[i], true};
        }
        son = e.capturedEnd();
    }
    for (qsizetype i = son; i < ilk.size(); ++i) {
        harfler += ilk[i];
        bicemler << std::pair{ilkEgik[i], false};
    }

    QList<Parca> parcalar;
    qsizetype bas = 0;
    const auto yay = [&](qsizetype bitis) {
        if (bitis > bas)
            parcalar << metin.parca(harfler.mid(bas, bitis - bas), ParcaTuru::Metin, {},
                                    bicemler[bas].second, bicemler[bas].first);
    };
    for (qsizetype i = 0; i < harfler.size(); ++i) {
        if (harfler[i] == u'\n') {
            yay(i);
            parcalar << metin.satirSonu();
            bas = i + 1;
        } else if (i > bas && bicemler[i] != bicemler[i - 1]) {
            yay(i);
            bas = i;
        }
    }
    yay(harfler.size());
    return parcalar;
}

bool atlanir(const QJsonValue& deger)
{
    // Kotlin: value == null || value == "" || value == false || value == 0L
    switch (deger.type()) {
    case QJsonValue::Null:
    case QJsonValue::Undefined:
        return true;
    case QJsonValue::String:
        return deger.toString().isEmpty();
    case QJsonValue::Bool:
        return !deger.toBool();
    case QJsonValue::Double: {
        const QVariant v = deger.toVariant();
        return v.typeId() == QMetaType::LongLong && v.toLongLong() == 0;
    }
    default:
        return false;
    }
}

} // namespace

void isaretli(const QJsonValue& deger, const QString& dil, MetinKurucu& metin, QList<Blok>& bloklar)
{
    if (deger.isArray()) {
        const QJsonArray dizi = deger.toArray();   // const: döngü diziyi ayırmaz
        for (const QJsonValue& v : dizi)
            isaretli(v, dil, metin, bloklar);
        return;
    }
    if (atlanir(deger))
        return;
    const QString kaynak = kotlinMetni(deger);
    QStringList parcalar;
    qsizetype son = 0;
    for (auto it = isaretBolucu().globalMatch(kaynak); it.hasNext();) {
        const auto e = it.next();
        parcalar << kaynak.mid(son, e.capturedStart() - son) << e.captured();
        son = e.capturedEnd();
    }
    parcalar << kaynak.mid(son);

    for (const QString& p : parcalar) {
        const bool baslik = p.size() > 1 && (p[0] == u'+' || p[0] == u'>') && p.back() == p[0];
        const QString govde = baslik ? p.mid(1, p.size() - 2) : p;
        const QList<Parca> parcaList = bicimliParcalar(govde, metin);
        bool dolu = false;
        for (const Parca& x : parcaList)
            dolu = dolu || (x.tur != ParcaTuru::SatirSonu && !x.metin.isEmpty());
        if (!dolu)
            continue;
        Blok b;
        b.tur = baslik ? BlokTuru::Baslik : (dil == u"ar" ? BlokTuru::Arapca : BlokTuru::Paragraf);
        b.derinlik = baslik && p[0] == u'>' ? 2 : 1;
        b.hiza = baslik ? Hiza::Orta : Hiza::IkiYana;
        b.parcalar = parcaList;
        bloklar << b;
    }
}

void tesbihat(const QJsonValue& deger, MetinKurucu& metin, QList<Blok>& bloklar)
{
    if (deger.isArray()) {
        const QJsonArray dizi = deger.toArray();
        for (const QJsonValue& v : dizi)
            tesbihat(v, metin, bloklar);
    } else if (deger.isString()) {
        isaretli(deger, QStringLiteral("tr"), metin, bloklar);
    } else if (deger.isObject()) {
        const QJsonObject nesne = deger.toObject();
        for (const auto& [anahtar, dil] : duaAlanlari)
            isaretli(nesne.value(QStringView(anahtar)), QString::fromUtf16(dil), metin, bloklar);
    }
}

} // namespace kelam::ic
