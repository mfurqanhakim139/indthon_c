#ifndef EVALUATOR_H
#define EVALUATOR_H

#include "indthon.h"
#include "nilai.h"
#include "ast.h"
#include "env.h"
#include "builtins.h"

typedef struct {
    StatusEksekusi status;
    Nilai *nilai;
} HasilEvaluasi;

typedef struct {
    char *nama;
    Lingkungan *env_modul;
    NodeAST *ast_modul;
} CacheModul;

typedef struct {
    const char *nama_file;
    bool ada_error;
    char tipe_error[64];
    char pesan_error[512];
    int baris_error;
    int kedalaman_panggilan;
    int kedalaman_coba;

    /* Cache modul yang sudah diimpor agar tidak dieksekusi berulang */
    CacheModul *modul_cache;
    size_t jumlah_modul;
    size_t kapasitas_modul;
} KonteksEvaluator;

/* Inisialisasi & Pembersihan Evaluator */
void inisialisasi_evaluator(KonteksEvaluator *eval, const char *nama_file);
void bersihkan_evaluator(KonteksEvaluator *eval);

/* Entry Point Eksekusi Program & Ekspresi */
HasilEvaluasi eksekusi_program(KonteksEvaluator *eval, const NodeAST *program, Lingkungan *env);
HasilEvaluasi evaluasi_ekspresi_publik(KonteksEvaluator *eval, const NodeAST *ekspresi, Lingkungan *env);

#endif /* EVALUATOR_H */
