#ifndef NILAI_H
#define NILAI_H

#include "indthon.h"

/* Forward declarations untuk integrasi dengan AST dan Lingkungan */
struct NodeAST;
struct Lingkungan;
struct Nilai;

typedef enum {
    NILAI_KOSONG = 0,
    NILAI_BOOL,
    NILAI_BULAT,
    NILAI_DESIMAL,
    NILAI_TEKS,
    NILAI_DAFTAR,
    NILAI_KAMUS,
    NILAI_FUNGSI,
    NILAI_FUNGSI_BAWAAN,
    NILAI_KELAS,
    NILAI_INSTANS
} TipeNilai;

typedef struct Nilai *(*FungsiBawaanPtr)(int argc, struct Nilai **argv, struct Lingkungan *env);

typedef struct {
    struct Nilai *kunci;
    struct Nilai *nilai;
    bool terisi;
    bool dihapus;
} EntriKamus;

typedef struct Nilai {
    TipeNilai tipe;
    int ref_count;
    union {
        bool boolean;
        long long bulat;
        double desimal;
        struct {
            char *data;
            size_t panjang;
            uint64_t hash;
        } teks;
        struct {
            struct Nilai **item;
            size_t jumlah;
            size_t kapasitas;
        } daftar;
        struct {
            EntriKamus *entri;
            size_t jumlah;
            size_t kapasitas;
        } kamus;
        struct {
            char *nama;
            char **parameter;
            struct NodeAST **nilai_default;
            size_t jumlah_param;
            struct NodeAST *badan;
            struct Lingkungan *closure;
        } fungsi;
        struct {
            char *nama;
            FungsiBawaanPtr ptr;
        } bawaan;
        struct {
            char *nama;
            struct Nilai *induk;
            struct Nilai *metode; /* NILAI_KAMUS */
        } kelas;
        struct {
            struct Nilai *kelas;
            struct Nilai *atribut; /* NILAI_KAMUS */
        } instans;
    } as;
} Nilai;

/* Manajemen Memori (Reference Counting) */
Nilai *tambah_ref(Nilai *n);
void lepas_ref(Nilai *n);

/* Konstruktor Tipe Data Dinamis */
Nilai *buat_kosong(void);
Nilai *buat_bool(bool b);
Nilai *buat_bulat(long long v);
Nilai *buat_desimal(double v);
Nilai *buat_teks(const char *s);
Nilai *buat_teks_panjang(const char *s, size_t panjang);
Nilai *buat_daftar(void);
Nilai *buat_kamus(void);
Nilai *buat_fungsi(const char *nama, char **param, struct NodeAST **defaults,
                   size_t jumlah_param, struct NodeAST *badan, struct Lingkungan *closure);
Nilai *buat_fungsi_bawaan(const char *nama, FungsiBawaanPtr fn);
Nilai *buat_kelas(const char *nama, Nilai *induk);
Nilai *buat_instans(Nilai *kelas);

/* Utilitas Nilai, Perbandingan, & Representasi Teks */
bool nilai_kebenaran(const Nilai *n);
bool nilai_sama(const Nilai *a, const Nilai *b);
uint64_t nilai_hash(const Nilai *n);
const char *nama_tipe_nilai(const Nilai *n);
char *nilai_ke_string(const Nilai *n);
void cetak_nilai(const Nilai *n, FILE *out, bool mode_repr);

/* Operasi Struktur Data Daftar (List) */
void daftar_tambah(Nilai *daftar, Nilai *item);
Nilai *daftar_ambil(const Nilai *daftar, long long indeks);
bool daftar_setel(Nilai *daftar, long long indeks, Nilai *item);
Nilai *daftar_hapus_akhir(Nilai *daftar);

/* Operasi Struktur Data Kamus (Dictionary) */
void kamus_setel(Nilai *kamus, Nilai *kunci, Nilai *nilai);
Nilai *kamus_ambil(const Nilai *kamus, const Nilai *kunci);
bool kamus_ada(const Nilai *kamus, const Nilai *kunci);
bool kamus_hapus(Nilai *kamus, const Nilai *kunci);

#endif /* NILAI_H */
