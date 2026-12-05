#include "indthon.h"
#include "nilai.h"
#include "lexer.h"
#include "ast.h"
#include "parser.h"
#include "env.h"
#include "builtins.h"
#include "evaluator.h"
#include <ctype.h>

#ifdef _WIN32
#include <windows.h>
#endif

typedef struct {
    const char *file_skrip;
    bool tampil_token;
    bool tampil_ast;
    bool tampil_versi;
    bool tampil_bantuan;
} OpsiCLI;

static void cetak_bantuan(void) {
    printf("Indthon Native Runtime %s (100%% Bahasa C)\n", INDTHON_VERSI);
    printf("Penggunaan:\n");
    printf("  indthon                      Jalankan mode interaktif (REPL)\n");
    printf("  indthon <berkas.indo>        Jalankan program sumber Indthon\n\n");
    printf("Opsi:\n");
    printf("  --token                      Tampilkan daftar token hasil Lexer\n");
    printf("  --ast                        Tampilkan struktur pohon AST hasil Parser\n");
    printf("  -v, --versi                  Tampilkan versi runtime Indthon\n");
    printf("  -h, --bantuan                Tampilkan pesan bantuan ini\n");
}

static bool urai_argumen_cli(int argc, char *argv[], OpsiCLI *opsi) {
    memset(opsi, 0, sizeof(OpsiCLI));
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--token") == 0) {
            opsi->tampil_token = true;
        } else if (strcmp(argv[i], "--ast") == 0) {
            opsi->tampil_ast = true;
        } else if (strcmp(argv[i], "-v") == 0 || strcmp(argv[i], "--versi") == 0) {
            opsi->tampil_versi = true;
        } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--bantuan") == 0) {
            opsi->tampil_bantuan = true;
        } else if (argv[i][0] == '-') {
            fprintf(stderr, "[ERROR] Opsi tidak dikenali: '%s'\n", argv[i]);
            fprintf(stderr, "Gunakan 'indthon --bantuan' untuk melihat daftar opsi.\n");
            return false;
        } else if (opsi->file_skrip == NULL) {
            opsi->file_skrip = argv[i];
        } else {
            fprintf(stderr, "[ERROR] Terlalu banyak argumen berkas: '%s'\n", argv[i]);
            return false;
        }
    }
    return true;
}

static char *baca_seluruh_berkas(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) {
        return NULL;
    }
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return NULL;
    }
    long ukuran = ftell(f);
    if (ukuran < 0) {
        fclose(f);
        return NULL;
    }
    rewind(f);

    char *isi = (char *)malloc((size_t)ukuran + 1);
    if (!isi) {
        fprintf(stderr, "[FATAL] Kehabisan memori saat membaca berkas '%s'.\n", path);
        fclose(f);
        exit(1);
    }

    size_t terbaca = fread(isi, 1, (size_t)ukuran, f);
    isi[terbaca] = '\0';
    fclose(f);
    return isi;
}

static void cetak_daftar_token_cli(const DaftarToken *daftar) {
    printf("=== [1] DAFTAR TOKEN (LEXER) ===\n");
    for (size_t i = 0; i < daftar->jumlah; i++) {
        const Token *t = &daftar->data[i];
        printf("  [%03zu] Baris %-3d Kol %-3d | %-16s | %s\n",
               i, t->baris, t->kolom, nama_tipe_token(t->tipe),
               t->lexeme ? t->lexeme : "");
    }
    printf("\n");
}

static int jalankan_berkas(const OpsiCLI *opsi) {
    char *sumber = baca_seluruh_berkas(opsi->file_skrip);
    if (!sumber) {
        fprintf(stderr, "[ERROR] Berkas '%s' tidak dapat dibuka atau tidak ditemukan.\n",
                opsi->file_skrip);
        return 1;
    }

    /* Fase 1: Lexical Analysis (Scanner) */
    bool ok_lex = false;
    DaftarToken tokens = tokenisasi_sumber(sumber, opsi->file_skrip, &ok_lex);
    free(sumber);

    if (opsi->tampil_token) {
        cetak_daftar_token_cli(&tokens);
    }

    if (!ok_lex) {
        bebas_daftar_token(&tokens);
        return 1;
    }

    /* Fase 2: Syntax Analysis (Recursive Descent Parser) */
    bool ok_parse = false;
    NodeAST *ast = urai_program(&tokens, opsi->file_skrip, &ok_parse);
    bebas_daftar_token(&tokens);

    if (!ok_parse || !ast) {
        bebas_ast(ast);
        return 1;
    }

    if (opsi->tampil_ast) {
        printf("=== [2] POHON SINTAKS ABSTRAK (AST) ===\n");
        cetak_ast(ast, stdout, 0);
        printf("\n");
    }

    /* Fase 3: Siapkan Lingkungan Global & Fungsi Bawaan */
    Lingkungan *env_global = buat_lingkungan(NULL);
    daftarkan_fungsi_bawaan(env_global);

    KonteksEvaluator eval;
    inisialisasi_evaluator(&eval, opsi->file_skrip);

    /* Fase 4: Eksekusi AST */
    HasilEvaluasi hasil = eksekusi_program(&eval, ast, env_global);
    int kode_keluar = (hasil.status == STATUS_ERROR || eval.ada_error) ? 1 : 0;
    lepas_ref(hasil.nilai);

    /* Pembersihan Memori Secara Berurutan */
    bersihkan_evaluator(&eval);
    lepas_ref_lingkungan(env_global);
    bebas_ast(ast);

    return kode_keluar;
}

/* ==========================================================
 * MODE INTERAKTIF (REPL)
 * ========================================================== */
static bool baris_kosong_saja(const char *s) {
    for (const char *p = s; *p != '\0'; p++) {
        if (!isspace((unsigned char)*p)) return false;
    }
    return true;
}

static bool butuh_lanjutan_blok(const char *s, int *delta_kurung) {
    bool dalam_kutip = false;
    char jenis_kutip = '\0';
    char kar_terakhir_berarti = '\0';

    for (size_t i = 0; s[i] != '\0'; i++) {
        char c = s[i];
        if (dalam_kutip) {
            if (c == '\\' && s[i + 1] != '\0') {
                i++;
                continue;
            }
            if (c == jenis_kutip) {
                dalam_kutip = false;
            }
            continue;
        }
        if (c == '#') {
            break;
        }
        if (c == '"' || c == '\'') {
            dalam_kutip = true;
            jenis_kutip = c;
            kar_terakhir_berarti = c;
            continue;
        }
        if (c == '(' || c == '[' || c == '{') (*delta_kurung)++;
        else if (c == ')' || c == ']' || c == '}') (*delta_kurung)--;

        if (!isspace((unsigned char)c)) {
            kar_terakhir_berarti = c;
        }
    }

    return (kar_terakhir_berarti == ':') || (*delta_kurung > 0);
}

static int jalankan_repl(const OpsiCLI *opsi) {
    printf("Indthon %s — Mode Interaktif (100%% Native C)\n", INDTHON_VERSI);
    printf("Ketik pernyataan Indthon, atau 'keluar()' untuk berhenti.\n\n");

    Lingkungan *env_global = buat_lingkungan(NULL);
    daftarkan_fungsi_bawaan(env_global);

    KonteksEvaluator eval;
    inisialisasi_evaluator(&eval, "<repl>");

    /* Simpan AST selama sesi REPL agar fungsi/kelas yang dibuat tetap hidup */
    NodeAST **riwayat_ast = NULL;
    size_t jumlah_ast = 0;
    size_t kap_ast = 0;

    char baris[2048];
    size_t kap_buf = 4096;
    char *buffer_input = (char *)malloc(kap_buf);

    for (;;) {
        printf(">>> ");
        fflush(stdout);

        if (!fgets(baris, sizeof(baris), stdin)) {
            printf("\n");
            break;
        }

        if (baris_kosong_saja(baris)) {
            continue;
        }

        size_t len_total = strlen(baris);
        if (len_total + 1 >= kap_buf) {
            kap_buf = len_total + 1024;
            buffer_input = (char *)realloc(buffer_input, kap_buf);
        }
        memcpy(buffer_input, baris, len_total + 1);

        int delta_kurung = 0;
        bool multi_baris = butuh_lanjutan_blok(baris, &delta_kurung);

        while (multi_baris) {
            printf("... ");
            fflush(stdout);

            if (!fgets(baris, sizeof(baris), stdin)) {
                break;
            }
            if (baris_kosong_saja(baris) && delta_kurung <= 0) {
                break;
            }

            butuh_lanjutan_blok(baris, &delta_kurung);
            size_t tambah = strlen(baris);
            while (len_total + tambah + 2 >= kap_buf) {
                kap_buf *= 2;
                buffer_input = (char *)realloc(buffer_input, kap_buf);
            }
            memcpy(buffer_input + len_total, baris, tambah + 1);
            len_total += tambah;
        }

        bool ok_lex = false;
        DaftarToken tokens = tokenisasi_sumber(buffer_input, "<repl>", &ok_lex);
        if (opsi->tampil_token) {
            cetak_daftar_token_cli(&tokens);
        }
        if (!ok_lex) {
            bebas_daftar_token(&tokens);
            continue;
        }

        bool ok_parse = false;
        NodeAST *ast = urai_program(&tokens, "<repl>", &ok_parse);
        bebas_daftar_token(&tokens);
        if (!ok_parse || !ast) {
            bebas_ast(ast);
            continue;
        }

        if (opsi->tampil_ast) {
            cetak_ast(ast, stdout, 0);
        }

        /* Jika baris tunggal berupa ekspresi, cetak nilainya otomatis seperti Python REPL */
        if (ast->tipe == AST_BLOK && ast->as.blok.jumlah == 1 &&
            ast->as.blok.pernyataan[0]->tipe == AST_EKSPRESI_STMT) {
            const NodeAST *eks = ast->as.blok.pernyataan[0]->as.ekspresi_stmt.ekspresi;
            HasilEvaluasi h = evaluasi_ekspresi_publik(&eval, eks, env_global);
            if (h.status == STATUS_OK && h.nilai) {
                if (h.nilai->tipe != NILAI_KOSONG) {
                    cetak_nilai(h.nilai, stdout, true);
                    printf("\n");
                }
                lepas_ref(h.nilai);
            }
        } else {
            HasilEvaluasi h = eksekusi_program(&eval, ast, env_global);
            lepas_ref(h.nilai);
        }

        if (jumlah_ast >= kap_ast) {
            kap_ast = (kap_ast == 0) ? 16 : kap_ast * 2;
            riwayat_ast = (NodeAST **)realloc(riwayat_ast, kap_ast * sizeof(NodeAST *));
        }
        riwayat_ast[jumlah_ast++] = ast;
    }

    free(buffer_input);
    bersihkan_evaluator(&eval);
    lepas_ref_lingkungan(env_global);
    for (size_t i = 0; i < jumlah_ast; i++) {
        bebas_ast(riwayat_ast[i]);
    }
    free(riwayat_ast);
    return 0;
}

int main(int argc, char *argv[]) {
#ifdef _WIN32
    SetConsoleOutputCP(65001);
    SetConsoleCP(65001);
#endif

    OpsiCLI opsi;
    if (!urai_argumen_cli(argc, argv, &opsi)) {
        return 1;
    }

    if (opsi.tampil_bantuan) {
        cetak_bantuan();
        return 0;
    }

    if (opsi.tampil_versi) {
        printf("Indthon %s\n", INDTHON_VERSI);
        return 0;
    }

    if (opsi.file_skrip == NULL) {
        return jalankan_repl(&opsi);
    }

    return jalankan_berkas(&opsi);
}
