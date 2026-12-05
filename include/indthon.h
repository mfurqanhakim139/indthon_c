#ifndef INDTHON_H
#define INDTHON_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define INDTHON_VERSI "1.0.0-native-c"
#define MAKS_KEDALAMAN_INDENT 128
#define MAKS_ARGUMEN_FUNGSI 64

typedef enum {
    STATUS_OK = 0,
    STATUS_KEMBALI,
    STATUS_HENTI,
    STATUS_LANJUT,
    STATUS_ERROR
} StatusEksekusi;

#endif /* INDTHON_H */
