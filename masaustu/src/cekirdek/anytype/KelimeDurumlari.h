#pragma once

// Kelime eşitlemesinin ortak durum anahtarları (Okur × Anytype Aşama 2, Görev 8; Ruling A2-24: sabitler tek yerde).
// AnytypeEsitleyici (uzlaştırma, ilk aktarım), AnytypeServisi (kelime işleri, yayılım) ve SayfaYazici (dizin tam mı) aynı
// adları kullanır. Hepsi alana bağlıdır (`anytype.aktarim.`, `anytype.esitlenen-kelime.` ALANA_BAGLI_ONEKLER'de).
//
//   GORUNTU_ONEKI + <anahtar>   kelimenin Anytype'a en son iş olarak verilmiş girdilerinin görüntüsü (16 hex): KelimeDizini::ozet
//                               (Kubbealtı önbelleği doluysa onunla birlikte özetlenir, A2-11). İş kalıcı kuyruğa yazıldığı
//                               işlemde ilerler; dizinde olmayan anahtarın görüntüsü düşer (sayfaya dokunulmaz).
//   AKTARIM_DURUM               kelime ilk aktarımı: yok (başlamadı) | "suruyor" | "bitti" (bundan sonra kelime dizini tam, A2-3).
//   AKTARIM_SON                 aktarımda son biten anahtar (KelimeDizini::anahtarlar() sırasıyla); sıradaki bunun ardındaki.
//   AKTARIM_KITAPLAR            aktarım sürerken yayılımın biriktirdiği kitaplar (sıralı, tekil JSON dizisi); aktarımın sonunda
//                               her biri için bir `kitap_sayfasi`, sonra silinir.
//   AKTARIM_ISARETI             aktarımın `kelime_sayfasi` işinin verisi: {"aktarim": true}.

#include <QJsonArray>
#include <QJsonDocument>
#include <QString>
#include <QStringList>

#include <algorithm>

namespace kelam::anytype::kelime_durum {

inline const QString GORUNTU_ONEKI = QStringLiteral("anytype.esitlenen-kelime.");
inline const QString AKTARIM_DURUM = QStringLiteral("anytype.aktarim.kelime.durum");
inline const QString AKTARIM_SON = QStringLiteral("anytype.aktarim.kelime.son");
inline const QString AKTARIM_KITAPLAR = QStringLiteral("anytype.aktarim.kelime.kitaplar");
inline const QString AKTARIM_ISARETI = QStringLiteral("aktarim");
// Servisin kalıcı iş kuyruğu (AnytypeServisi: ONEK_KUYRUK, KELIME_SAYFASI_ISI ile aynı): kitap sayfası yazımı işi bekleyen
// kelimeyi "bilinmiyor" sayar (A2-41).
inline const QString KUYRUK_ONEKI = QStringLiteral("anytype.kuyruk.");
inline const QString KELIME_ISI = QStringLiteral("kelime_sayfasi");
inline const QString SURUYOR = QStringLiteral("suruyor");
inline const QString BITTI = QStringLiteral("bitti");

// AKTARIM_KITAPLAR değeri: bozuk ya da boşsa boş liste.
inline QStringList kitaplariOku(const QString& json)
{
    QStringList l;
    for (const auto& v : QJsonDocument::fromJson(json.toUtf8()).array())
        if (v.isString() && !v.toString().isEmpty()) l << v.toString();
    return l;
}

// Sıralı, tekil JSON dizisi (sıkı biçim).
inline QString kitaplariYaz(QStringList l)
{
    l.removeAll(QString());
    std::sort(l.begin(), l.end());
    l.erase(std::unique(l.begin(), l.end()), l.end());
    return QString::fromUtf8(QJsonDocument(QJsonArray::fromStringList(l)).toJson(QJsonDocument::Compact));
}

}  // namespace kelam::anytype::kelime_durum
