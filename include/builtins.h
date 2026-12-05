#ifndef BUILTINS_H
#define BUILTINS_H

#include "indthon.h"
#include "nilai.h"
#include "env.h"

/* Mendaftarkan seluruh fungsi bawaan Indthon ke lingkungan global */
void daftarkan_fungsi_bawaan(Lingkungan *env_global);

/* Menjalankan metode bawaan pada objek (daftar, teks, kamus) */
Nilai *panggil_metode_bawaan(Nilai *objek, const char *nama_metode,
                             int argc, Nilai **argv, Lingkungan *env,
                             bool *metode_ditemukan);

/* Manajemen pesan kesalahan runtime dari fungsi/metode bawaan */
const char *ambil_error_bawaan(void);
void bersihkan_error_bawaan(void);

#endif /* BUILTINS_H */
