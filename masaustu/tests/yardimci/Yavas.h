#pragma once

#include <QtTest>

// Yavaş sınama işlevleri ana CTest girdisinde (KELAM_YAVAS_ATLA=1) atlanır; her biri
// kelam_test(... YAVAS <işlev>) ile `yavas` etiketli kendi girdisinde koşar.
#define KELAM_YAVAS()                                                                   \
    do {                                                                                \
        if (qEnvironmentVariableIsSet("KELAM_YAVAS_ATLA"))                              \
            QSKIP("Yavaş sınama; kendi CTest girdisinde (etiket: yavas) koşar.");       \
    } while (false)
