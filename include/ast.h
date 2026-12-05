#ifndef AST_H
#define AST_H

#include "indthon.h"
#include "lexer.h"

typedef enum {
    /* Ekspresi Literal & Primer */
    AST_KOSONG = 0,
    AST_BOOL,
    AST_BULAT,
    AST_DESIMAL,
    AST_TEKS,
    AST_IDENT,

    /* Ekspresi Operasi & Struktur Data */
    AST_UNER,
    AST_BINER,
    AST_BANDING,
    AST_KONDISIONAL,
    AST_DAFTAR,
    AST_TUPEL,
    AST_KAMUS,
    AST_INDEKS,
    AST_IRISAN,
    AST_ATRIBUT,
    AST_PANGGIL,
    AST_LAMBDA,

    /* Pernyataan (Statements) */
    AST_BLOK,
    AST_EKSPRESI_STMT,
    AST_TETAPKAN,
    AST_TETAPKAN_GABUNG,
    AST_JIKA,
    AST_SELAMA,
    AST_UNTUK,
    AST_FUNGSI,
    AST_KEMBALIKAN,
    AST_HENTI,
    AST_LANJUT,
    AST_LEWATI,
    AST_KELAS,
    AST_COBA,
    AST_BANGKITKAN,
    AST_IMPOR,
    AST_DARI_IMPOR,
    AST_GLOBAL,
    AST_NONLOKAL
} TipeNodeAST;

typedef struct NodeAST {
    TipeNodeAST tipe;
    int baris;
    int kolom;
    union {
        bool boolean;
        long long bulat;
        double desimal;
        char *teks;
        char *ident;

        struct {
            TipeToken op;
            struct NodeAST *operan;
        } uner;

        struct {
            TipeToken op;
            struct NodeAST *kiri;
            struct NodeAST *kanan;
        } biner;

        struct {
            struct NodeAST **operan; /* jumlah_op + 1 elemen */
            TipeToken *op;           /* jumlah_op operator */
            size_t jumlah_op;
        } banding;

        struct {
            struct NodeAST *kondisi;
            struct NodeAST *benar;
            struct NodeAST *salah;
        } kondisional;

        struct {
            struct NodeAST **elemen;
            size_t jumlah;
        } koleksi; /* Untuk AST_DAFTAR dan AST_TUPEL */

        struct {
            struct NodeAST **kunci;
            struct NodeAST **nilai;
            size_t jumlah;
        } kamus;

        struct {
            struct NodeAST *objek;
            struct NodeAST *indeks;
        } indeks;

        struct {
            struct NodeAST *objek;
            struct NodeAST *awal;    /* Boleh NULL */
            struct NodeAST *akhir;   /* Boleh NULL */
            struct NodeAST *langkah; /* Boleh NULL */
        } irisan;

        struct {
            struct NodeAST *objek;
            char *nama;
        } atribut;

        struct {
            struct NodeAST *fungsi;
            struct NodeAST **argumen;
            size_t jumlah_arg;
        } panggil;

        struct {
            char *nama; /* NULL untuk lambda */
            char **parameter;
            struct NodeAST **nilai_default;
            size_t jumlah_param;
            struct NodeAST *badan; /* Ekspresi pada lambda, atau AST_BLOK pada fungsi */
        } fungsi;

        struct {
            struct NodeAST **pernyataan;
            size_t jumlah;
        } blok;

        struct {
            struct NodeAST *ekspresi;
        } ekspresi_stmt;

        struct {
            struct NodeAST **target;
            size_t jumlah_target;
            struct NodeAST *nilai;
        } tetapkan;

        struct {
            struct NodeAST *target;
            TipeToken op;
            struct NodeAST *nilai;
        } tetapkan_gabung;

        struct {
            struct NodeAST **kondisi; /* Cabang jika & selain_jika */
            struct NodeAST **blok;
            size_t jumlah_cabang;
            struct NodeAST *blok_lainnya; /* Boleh NULL */
        } jika;

        struct {
            struct NodeAST *kondisi;
            struct NodeAST *blok;
            struct NodeAST *blok_lainnya; /* Boleh NULL */
        } selama;

        struct {
            char *variabel;
            struct NodeAST *iterabel;
            struct NodeAST *blok;
            struct NodeAST *blok_lainnya; /* Boleh NULL */
        } untuk;

        struct {
            struct NodeAST *nilai; /* Boleh NULL */
        } kembalikan;

        struct {
            char *nama;
            struct NodeAST *induk; /* Boleh NULL */
            struct NodeAST *blok;
        } kelas;

        struct {
            struct NodeAST *blok_coba;
            char *tipe_error;      /* Boleh NULL */
            char *nama_var;        /* Boleh NULL */
            struct NodeAST *blok_tangkap;
            struct NodeAST *blok_akhirnya; /* Boleh NULL */
        } coba;

        struct {
            struct NodeAST *ekspresi; /* Boleh NULL */
        } bangkitkan;

        struct {
            char *nama_modul;
            char *alias; /* Boleh NULL */
        } impor;

        struct {
            char *nama_modul;
            char **simbol;
            char **alias;
            size_t jumlah;
        } dari_impor;

        struct {
            char **nama;
            size_t jumlah;
        } lingkup; /* Untuk AST_GLOBAL dan AST_NONLOKAL */
    } as;
} NodeAST;

/* Konstruktor Node Ekspresi */
NodeAST *ast_kosong(int baris, int kolom);
NodeAST *ast_bool(bool nilai, int baris, int kolom);
NodeAST *ast_bulat(long long nilai, int baris, int kolom);
NodeAST *ast_desimal(double nilai, int baris, int kolom);
NodeAST *ast_teks(const char *nilai, int baris, int kolom);
NodeAST *ast_ident(const char *nama, int baris, int kolom);
NodeAST *ast_uner(TipeToken op, NodeAST *operan, int baris, int kolom);
NodeAST *ast_biner(TipeToken op, NodeAST *kiri, NodeAST *kanan, int baris, int kolom);
NodeAST *ast_banding(NodeAST **operan, TipeToken *op, size_t jumlah_op, int baris, int kolom);
NodeAST *ast_kondisional(NodeAST *kondisi, NodeAST *benar, NodeAST *salah, int baris, int kolom);
NodeAST *ast_koleksi(TipeNodeAST tipe, NodeAST **elemen, size_t jumlah, int baris, int kolom);
NodeAST *ast_kamus(NodeAST **kunci, NodeAST **nilai, size_t jumlah, int baris, int kolom);
NodeAST *ast_indeks(NodeAST *objek, NodeAST *indeks, int baris, int kolom);
NodeAST *ast_irisan(NodeAST *objek, NodeAST *awal, NodeAST *akhir, NodeAST *langkah, int baris, int kolom);
NodeAST *ast_atribut(NodeAST *objek, const char *nama, int baris, int kolom);
NodeAST *ast_panggil(NodeAST *fungsi, NodeAST **argumen, size_t jumlah_arg, int baris, int kolom);
NodeAST *ast_lambda(char **param, NodeAST **defaults, size_t jumlah_param, NodeAST *ekspresi, int baris, int kolom);

/* Konstruktor Node Pernyataan */
NodeAST *ast_blok(NodeAST **pernyataan, size_t jumlah, int baris, int kolom);
NodeAST *ast_ekspresi_stmt(NodeAST *ekspresi, int baris, int kolom);
NodeAST *ast_tetapkan(NodeAST **target, size_t jumlah_target, NodeAST *nilai, int baris, int kolom);
NodeAST *ast_tetapkan_gabung(NodeAST *target, TipeToken op, NodeAST *nilai, int baris, int kolom);
NodeAST *ast_jika(NodeAST **kondisi, NodeAST **blok, size_t jumlah_cabang, NodeAST *blok_lainnya, int baris, int kolom);
NodeAST *ast_selama(NodeAST *kondisi, NodeAST *blok, NodeAST *blok_lainnya, int baris, int kolom);
NodeAST *ast_untuk(const char *variabel, NodeAST *iterabel, NodeAST *blok, NodeAST *blok_lainnya, int baris, int kolom);
NodeAST *ast_fungsi(const char *nama, char **param, NodeAST **defaults, size_t jumlah_param, NodeAST *blok, int baris, int kolom);
NodeAST *ast_kembalikan(NodeAST *nilai, int baris, int kolom);
NodeAST *ast_sederhana(TipeNodeAST tipe, int baris, int kolom); /* AST_HENTI, AST_LANJUT, AST_LEWATI */
NodeAST *ast_kelas(const char *nama, NodeAST *induk, NodeAST *blok, int baris, int kolom);
NodeAST *ast_coba(NodeAST *blok_coba, const char *tipe_error, const char *nama_var,
                  NodeAST *blok_tangkap, NodeAST *blok_akhirnya, int baris, int kolom);
NodeAST *ast_bangkitkan(NodeAST *ekspresi, int baris, int kolom);
NodeAST *ast_impor(const char *nama_modul, const char *alias, int baris, int kolom);
NodeAST *ast_dari_impor(const char *nama_modul, char **simbol, char **alias, size_t jumlah, int baris, int kolom);
NodeAST *ast_lingkup(TipeNodeAST tipe, char **nama, size_t jumlah, int baris, int kolom);

/* Manajemen Memori & Inspeksi Pohon AST */
void bebas_ast(NodeAST *node);
void cetak_ast(const NodeAST *node, FILE *out, int kedalaman);

#endif /* AST_H */
