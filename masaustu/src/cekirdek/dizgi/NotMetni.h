#pragma once

// Dipnot penceresinin metni: işaretin notu (Kulliyat notBul), sayfa altındaki listenin biçim kurallarıyla (Dizgici):
// eğik vurgu kırmızı, kalın, Arapça Herkul Mushaf (gövdenin 1.3 katı, kırmızı). Yalnız Arapça paragraf sağdan soladır.

#include "cekirdek/dizgi/YaziTipleri.h"
#include "cekirdek/kulliyat/Modeller.h"

#include <QColor>
#include <QString>

#include <optional>

namespace kelam {

struct NotMetni {
    QString numara;   // haptaki yazı: "1" ("[1]" değil)
    QString duz;      // numarasız; paragraflar \n ile ayrılır
    QString html;     // numarasız gövde; biçimler sınıfla, stil notStili'nden (punto ve tema sonradan belli olur)
};

// isaret: işaretin bölüm metnindeki yazısı. Not bulunamazsa ya da boşsa nullopt.
std::optional<NotMetni> notMetni(const Bolum& bolum, int sayfaSirasi, const QString& hedef, const QString& isaret);

// NotMetni::html'in stil sayfası (<style> içeriği).
QString notStili(GovdeYazisi yazi, int punto, const QColor& kirmizi);

} // namespace kelam
