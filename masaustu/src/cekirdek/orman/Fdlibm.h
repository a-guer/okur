#pragma once

// Java StrictMath.sin/cos'un bit bit aynısı: fdlibm 5.3 (Sun). Orman üreticisinin Kotlin kaynağı kotlin.math.sin/cos
// kullanır; JVM'de ve Android'de bunlar StrictMath (fdlibm) sonucunu verir. std::sin/cos platforma göre son bitte
// değişir: orman kodunda yalnız bunlar kullanılır.

namespace kelam::orman::fdlibm {

double sin(double x);
double cos(double x);

} // namespace kelam::orman::fdlibm
