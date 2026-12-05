#ifndef ENV_H
#define ENV_H

#include "indthon.h"
#include "nilai.h"

typedef struct {
    char *nama;
    uint64_t hash;
    Nilai *nilai;
    bool terisi;
    bool dihapus;
    bool adalah_global;
    bool adalah_nonlokal;
} EntriSimbol;

typedef struct Lingkungan {
    struct Lingkungan *induk;
    int ref_count;
    EntriSimbol *entri;
    size_t jumlah;
    size_t kapasitas;
} Lingkungan;

/* Manajemen Siklus Hidup Lingkungan (Reference Counting) */
Lingkungan *buat_lingkungan(Lingkungan *induk);
Lingkungan *tambah_ref_lingkungan(Lingkungan *env);
void lepas_ref_lingkungan(Lingkungan *env);
Lingkungan *akar_lingkungan(Lingkungan *env);

/* Operasi Variabel (Lexical Scoping) */
Nilai *ambil_variabel(Lingkungan *env, const char *nama);
Nilai *ambil_variabel_lokal(Lingkungan *env, const char *nama);
bool tetapkan_variabel(Lingkungan *env, const char *nama, Nilai *nilai, char **pesan_error);
bool tetapkan_variabel_lokal(Lingkungan *env, const char *nama, Nilai *nilai);
bool hapus_variabel(Lingkungan *env, const char *nama);

/* Deklarasi Lingkup (global & nonlokal) & Utilitas Modul */
bool tandai_global(Lingkungan *env, const char *nama, char **pesan_error);
bool tandai_nonlokal(Lingkungan *env, const char *nama, char **pesan_error);
void salin_simbol_lingkungan(Lingkungan *tujuan, const Lingkungan *sumber);

#endif /* ENV_H */
