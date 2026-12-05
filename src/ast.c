#include "ast.h"

/* ==========================================================
 * FUNGSI BANTU ALOKASI
 * ========================================================== */
static char *salin_str_ast(const char *s) {
    if (!s) return NULL;
    size_t len = strlen(s);
    char *buf = (char *)malloc(len + 1);
    if (!buf) {
        fprintf(stderr, "[FATAL] Kehabisan memori saat menyalin string AST.\n");
        exit(1);
    }
    memcpy(buf, s, len + 1);
    return buf;
}

static NodeAST *alokasi_node(TipeNodeAST tipe, int baris, int kolom) {
    NodeAST *n = (NodeAST *)calloc(1, sizeof(NodeAST));
    if (!n) {
        fprintf(stderr, "[FATAL] Kehabisan memori saat alokasi node AST.\n");
        exit(1);
    }
    n->tipe = tipe;
    n->baris = baris;
    n->kolom = kolom;
    return n;
}

/* ==========================================================
 * KONSTRUKTOR NODE EKSPRESI
 * ========================================================== */
NodeAST *ast_kosong(int baris, int kolom) {
    return alokasi_node(AST_KOSONG, baris, kolom);
}

NodeAST *ast_bool(bool nilai, int baris, int kolom) {
    NodeAST *n = alokasi_node(AST_BOOL, baris, kolom);
    n->as.boolean = nilai;
    return n;
}

NodeAST *ast_bulat(long long nilai, int baris, int kolom) {
    NodeAST *n = alokasi_node(AST_BULAT, baris, kolom);
    n->as.bulat = nilai;
    return n;
}

NodeAST *ast_desimal(double nilai, int baris, int kolom) {
    NodeAST *n = alokasi_node(AST_DESIMAL, baris, kolom);
    n->as.desimal = nilai;
    return n;
}

NodeAST *ast_teks(const char *nilai, int baris, int kolom) {
    NodeAST *n = alokasi_node(AST_TEKS, baris, kolom);
    n->as.teks = salin_str_ast(nilai ? nilai : "");
    return n;
}

NodeAST *ast_ident(const char *nama, int baris, int kolom) {
    NodeAST *n = alokasi_node(AST_IDENT, baris, kolom);
    n->as.ident = salin_str_ast(nama);
    return n;
}

NodeAST *ast_uner(TipeToken op, NodeAST *operan, int baris, int kolom) {
    NodeAST *n = alokasi_node(AST_UNER, baris, kolom);
    n->as.uner.op = op;
    n->as.uner.operan = operan;
    return n;
}

NodeAST *ast_biner(TipeToken op, NodeAST *kiri, NodeAST *kanan, int baris, int kolom) {
    NodeAST *n = alokasi_node(AST_BINER, baris, kolom);
    n->as.biner.op = op;
    n->as.biner.kiri = kiri;
    n->as.biner.kanan = kanan;
    return n;
}

NodeAST *ast_banding(NodeAST **operan, TipeToken *op, size_t jumlah_op, int baris, int kolom) {
    NodeAST *n = alokasi_node(AST_BANDING, baris, kolom);
    n->as.banding.operan = operan;
    n->as.banding.op = op;
    n->as.banding.jumlah_op = jumlah_op;
    return n;
}

NodeAST *ast_kondisional(NodeAST *kondisi, NodeAST *benar, NodeAST *salah, int baris, int kolom) {
    NodeAST *n = alokasi_node(AST_KONDISIONAL, baris, kolom);
    n->as.kondisional.kondisi = kondisi;
    n->as.kondisional.benar = benar;
    n->as.kondisional.salah = salah;
    return n;
}

NodeAST *ast_koleksi(TipeNodeAST tipe, NodeAST **elemen, size_t jumlah, int baris, int kolom) {
    NodeAST *n = alokasi_node(tipe, baris, kolom);
    n->as.koleksi.elemen = elemen;
    n->as.koleksi.jumlah = jumlah;
    return n;
}

NodeAST *ast_kamus(NodeAST **kunci, NodeAST **nilai, size_t jumlah, int baris, int kolom) {
    NodeAST *n = alokasi_node(AST_KAMUS, baris, kolom);
    n->as.kamus.kunci = kunci;
    n->as.kamus.nilai = nilai;
    n->as.kamus.jumlah = jumlah;
    return n;
}

NodeAST *ast_indeks(NodeAST *objek, NodeAST *indeks, int baris, int kolom) {
    NodeAST *n = alokasi_node(AST_INDEKS, baris, kolom);
    n->as.indeks.objek = objek;
    n->as.indeks.indeks = indeks;
    return n;
}

NodeAST *ast_irisan(NodeAST *objek, NodeAST *awal, NodeAST *akhir, NodeAST *langkah, int baris, int kolom) {
    NodeAST *n = alokasi_node(AST_IRISAN, baris, kolom);
    n->as.irisan.objek = objek;
    n->as.irisan.awal = awal;
    n->as.irisan.akhir = akhir;
    n->as.irisan.langkah = langkah;
    return n;
}

NodeAST *ast_atribut(NodeAST *objek, const char *nama, int baris, int kolom) {
    NodeAST *n = alokasi_node(AST_ATRIBUT, baris, kolom);
    n->as.atribut.objek = objek;
    n->as.atribut.nama = salin_str_ast(nama);
    return n;
}

NodeAST *ast_panggil(NodeAST *fungsi, NodeAST **argumen, size_t jumlah_arg, int baris, int kolom) {
    NodeAST *n = alokasi_node(AST_PANGGIL, baris, kolom);
    n->as.panggil.fungsi = fungsi;
    n->as.panggil.argumen = argumen;
    n->as.panggil.jumlah_arg = jumlah_arg;
    return n;
}

NodeAST *ast_lambda(char **param, NodeAST **defaults, size_t jumlah_param, NodeAST *ekspresi, int baris, int kolom) {
    NodeAST *n = alokasi_node(AST_LAMBDA, baris, kolom);
    n->as.fungsi.nama = NULL;
    n->as.fungsi.parameter = param;
    n->as.fungsi.nilai_default = defaults;
    n->as.fungsi.jumlah_param = jumlah_param;
    n->as.fungsi.badan = ekspresi;
    return n;
}

/* ==========================================================
 * KONSTRUKTOR NODE PERNYATAAN
 * ========================================================== */
NodeAST *ast_blok(NodeAST **pernyataan, size_t jumlah, int baris, int kolom) {
    NodeAST *n = alokasi_node(AST_BLOK, baris, kolom);
    n->as.blok.pernyataan = pernyataan;
    n->as.blok.jumlah = jumlah;
    return n;
}

NodeAST *ast_ekspresi_stmt(NodeAST *ekspresi, int baris, int kolom) {
    NodeAST *n = alokasi_node(AST_EKSPRESI_STMT, baris, kolom);
    n->as.ekspresi_stmt.ekspresi = ekspresi;
    return n;
}

NodeAST *ast_tetapkan(NodeAST **target, size_t jumlah_target, NodeAST *nilai, int baris, int kolom) {
    NodeAST *n = alokasi_node(AST_TETAPKAN, baris, kolom);
    n->as.tetapkan.target = target;
    n->as.tetapkan.jumlah_target = jumlah_target;
    n->as.tetapkan.nilai = nilai;
    return n;
}

NodeAST *ast_tetapkan_gabung(NodeAST *target, TipeToken op, NodeAST *nilai, int baris, int kolom) {
    NodeAST *n = alokasi_node(AST_TETAPKAN_GABUNG, baris, kolom);
    n->as.tetapkan_gabung.target = target;
    n->as.tetapkan_gabung.op = op;
    n->as.tetapkan_gabung.nilai = nilai;
    return n;
}

NodeAST *ast_jika(NodeAST **kondisi, NodeAST **blok, size_t jumlah_cabang, NodeAST *blok_lainnya, int baris, int kolom) {
    NodeAST *n = alokasi_node(AST_JIKA, baris, kolom);
    n->as.jika.kondisi = kondisi;
    n->as.jika.blok = blok;
    n->as.jika.jumlah_cabang = jumlah_cabang;
    n->as.jika.blok_lainnya = blok_lainnya;
    return n;
}

NodeAST *ast_selama(NodeAST *kondisi, NodeAST *blok, NodeAST *blok_lainnya, int baris, int kolom) {
    NodeAST *n = alokasi_node(AST_SELAMA, baris, kolom);
    n->as.selama.kondisi = kondisi;
    n->as.selama.blok = blok;
    n->as.selama.blok_lainnya = blok_lainnya;
    return n;
}

NodeAST *ast_untuk(const char *variabel, NodeAST *iterabel, NodeAST *blok, NodeAST *blok_lainnya, int baris, int kolom) {
    NodeAST *n = alokasi_node(AST_UNTUK, baris, kolom);
    n->as.untuk.variabel = salin_str_ast(variabel);
    n->as.untuk.iterabel = iterabel;
    n->as.untuk.blok = blok;
    n->as.untuk.blok_lainnya = blok_lainnya;
    return n;
}

NodeAST *ast_fungsi(const char *nama, char **param, NodeAST **defaults, size_t jumlah_param, NodeAST *blok, int baris, int kolom) {
    NodeAST *n = alokasi_node(AST_FUNGSI, baris, kolom);
    n->as.fungsi.nama = salin_str_ast(nama);
    n->as.fungsi.parameter = param;
    n->as.fungsi.nilai_default = defaults;
    n->as.fungsi.jumlah_param = jumlah_param;
    n->as.fungsi.badan = blok;
    return n;
}

NodeAST *ast_kembalikan(NodeAST *nilai, int baris, int kolom) {
    NodeAST *n = alokasi_node(AST_KEMBALIKAN, baris, kolom);
    n->as.kembalikan.nilai = nilai;
    return n;
}

NodeAST *ast_sederhana(TipeNodeAST tipe, int baris, int kolom) {
    return alokasi_node(tipe, baris, kolom);
}

NodeAST *ast_kelas(const char *nama, NodeAST *induk, NodeAST *blok, int baris, int kolom) {
    NodeAST *n = alokasi_node(AST_KELAS, baris, kolom);
    n->as.kelas.nama = salin_str_ast(nama);
    n->as.kelas.induk = induk;
    n->as.kelas.blok = blok;
    return n;
}

NodeAST *ast_coba(NodeAST *blok_coba, const char *tipe_error, const char *nama_var,
                  NodeAST *blok_tangkap, NodeAST *blok_akhirnya, int baris, int kolom) {
    NodeAST *n = alokasi_node(AST_COBA, baris, kolom);
    n->as.coba.blok_coba = blok_coba;
    n->as.coba.tipe_error = salin_str_ast(tipe_error);
    n->as.coba.nama_var = salin_str_ast(nama_var);
    n->as.coba.blok_tangkap = blok_tangkap;
    n->as.coba.blok_akhirnya = blok_akhirnya;
    return n;
}

NodeAST *ast_bangkitkan(NodeAST *ekspresi, int baris, int kolom) {
    NodeAST *n = alokasi_node(AST_BANGKITKAN, baris, kolom);
    n->as.bangkitkan.ekspresi = ekspresi;
    return n;
}

NodeAST *ast_impor(const char *nama_modul, const char *alias, int baris, int kolom) {
    NodeAST *n = alokasi_node(AST_IMPOR, baris, kolom);
    n->as.impor.nama_modul = salin_str_ast(nama_modul);
    n->as.impor.alias = salin_str_ast(alias);
    return n;
}

NodeAST *ast_dari_impor(const char *nama_modul, char **simbol, char **alias, size_t jumlah, int baris, int kolom) {
    NodeAST *n = alokasi_node(AST_DARI_IMPOR, baris, kolom);
    n->as.dari_impor.nama_modul = salin_str_ast(nama_modul);
    n->as.dari_impor.simbol = simbol;
    n->as.dari_impor.alias = alias;
    n->as.dari_impor.jumlah = jumlah;
    return n;
}

NodeAST *ast_lingkup(TipeNodeAST tipe, char **nama, size_t jumlah, int baris, int kolom) {
    NodeAST *n = alokasi_node(tipe, baris, kolom);
    n->as.lingkup.nama = nama;
    n->as.lingkup.jumlah = jumlah;
    return n;
}

/* ==========================================================
 * PEMBEBAS MEMORI POHON AST (REKURSIF)
 * ========================================================== */
void bebas_ast(NodeAST *node) {
    if (!node) return;

    switch (node->tipe) {
        case AST_KOSONG:
        case AST_BOOL:
        case AST_BULAT:
        case AST_DESIMAL:
        case AST_HENTI:
        case AST_LANJUT:
        case AST_LEWATI:
            break;

        case AST_TEKS:
            free(node->as.teks);
            break;

        case AST_IDENT:
            free(node->as.ident);
            break;

        case AST_UNER:
            bebas_ast(node->as.uner.operan);
            break;

        case AST_BINER:
            bebas_ast(node->as.biner.kiri);
            bebas_ast(node->as.biner.kanan);
            break;

        case AST_BANDING:
            if (node->as.banding.operan) {
                for (size_t i = 0; i <= node->as.banding.jumlah_op; i++) {
                    bebas_ast(node->as.banding.operan[i]);
                }
                free(node->as.banding.operan);
            }
            free(node->as.banding.op);
            break;

        case AST_KONDISIONAL:
            bebas_ast(node->as.kondisional.kondisi);
            bebas_ast(node->as.kondisional.benar);
            bebas_ast(node->as.kondisional.salah);
            break;

        case AST_DAFTAR:
        case AST_TUPEL:
            if (node->as.koleksi.elemen) {
                for (size_t i = 0; i < node->as.koleksi.jumlah; i++) {
                    bebas_ast(node->as.koleksi.elemen[i]);
                }
                free(node->as.koleksi.elemen);
            }
            break;

        case AST_KAMUS:
            for (size_t i = 0; i < node->as.kamus.jumlah; i++) {
                if (node->as.kamus.kunci) bebas_ast(node->as.kamus.kunci[i]);
                if (node->as.kamus.nilai) bebas_ast(node->as.kamus.nilai[i]);
            }
            free(node->as.kamus.kunci);
            free(node->as.kamus.nilai);
            break;

        case AST_INDEKS:
            bebas_ast(node->as.indeks.objek);
            bebas_ast(node->as.indeks.indeks);
            break;

        case AST_IRISAN:
            bebas_ast(node->as.irisan.objek);
            bebas_ast(node->as.irisan.awal);
            bebas_ast(node->as.irisan.akhir);
            bebas_ast(node->as.irisan.langkah);
            break;

        case AST_ATRIBUT:
            bebas_ast(node->as.atribut.objek);
            free(node->as.atribut.nama);
            break;

        case AST_PANGGIL:
            bebas_ast(node->as.panggil.fungsi);
            if (node->as.panggil.argumen) {
                for (size_t i = 0; i < node->as.panggil.jumlah_arg; i++) {
                    bebas_ast(node->as.panggil.argumen[i]);
                }
                free(node->as.panggil.argumen);
            }
            break;

        case AST_FUNGSI:
        case AST_LAMBDA:
            free(node->as.fungsi.nama);
            for (size_t i = 0; i < node->as.fungsi.jumlah_param; i++) {
                if (node->as.fungsi.parameter) free(node->as.fungsi.parameter[i]);
                if (node->as.fungsi.nilai_default) bebas_ast(node->as.fungsi.nilai_default[i]);
            }
            free(node->as.fungsi.parameter);
            free(node->as.fungsi.nilai_default);
            bebas_ast(node->as.fungsi.badan);
            break;

        case AST_BLOK:
            if (node->as.blok.pernyataan) {
                for (size_t i = 0; i < node->as.blok.jumlah; i++) {
                    bebas_ast(node->as.blok.pernyataan[i]);
                }
                free(node->as.blok.pernyataan);
            }
            break;

        case AST_EKSPRESI_STMT:
            bebas_ast(node->as.ekspresi_stmt.ekspresi);
            break;

        case AST_TETAPKAN:
            if (node->as.tetapkan.target) {
                for (size_t i = 0; i < node->as.tetapkan.jumlah_target; i++) {
                    bebas_ast(node->as.tetapkan.target[i]);
                }
                free(node->as.tetapkan.target);
            }
            bebas_ast(node->as.tetapkan.nilai);
            break;

        case AST_TETAPKAN_GABUNG:
            bebas_ast(node->as.tetapkan_gabung.target);
            bebas_ast(node->as.tetapkan_gabung.nilai);
            break;

        case AST_JIKA:
            for (size_t i = 0; i < node->as.jika.jumlah_cabang; i++) {
                if (node->as.jika.kondisi) bebas_ast(node->as.jika.kondisi[i]);
                if (node->as.jika.blok) bebas_ast(node->as.jika.blok[i]);
            }
            free(node->as.jika.kondisi);
            free(node->as.jika.blok);
            bebas_ast(node->as.jika.blok_lainnya);
            break;

        case AST_SELAMA:
            bebas_ast(node->as.selama.kondisi);
            bebas_ast(node->as.selama.blok);
            bebas_ast(node->as.selama.blok_lainnya);
            break;

        case AST_UNTUK:
            free(node->as.untuk.variabel);
            bebas_ast(node->as.untuk.iterabel);
            bebas_ast(node->as.untuk.blok);
            bebas_ast(node->as.untuk.blok_lainnya);
            break;

        case AST_KEMBALIKAN:
            bebas_ast(node->as.kembalikan.nilai);
            break;

        case AST_KELAS:
            free(node->as.kelas.nama);
            bebas_ast(node->as.kelas.induk);
            bebas_ast(node->as.kelas.blok);
            break;

        case AST_COBA:
            bebas_ast(node->as.coba.blok_coba);
            free(node->as.coba.tipe_error);
            free(node->as.coba.nama_var);
            bebas_ast(node->as.coba.blok_tangkap);
            bebas_ast(node->as.coba.blok_akhirnya);
            break;

        case AST_BANGKITKAN:
            bebas_ast(node->as.bangkitkan.ekspresi);
            break;

        case AST_IMPOR:
            free(node->as.impor.nama_modul);
            free(node->as.impor.alias);
            break;

        case AST_DARI_IMPOR:
            free(node->as.dari_impor.nama_modul);
            for (size_t i = 0; i < node->as.dari_impor.jumlah; i++) {
                if (node->as.dari_impor.simbol) free(node->as.dari_impor.simbol[i]);
                if (node->as.dari_impor.alias) free(node->as.dari_impor.alias[i]);
            }
            free(node->as.dari_impor.simbol);
            free(node->as.dari_impor.alias);
            break;

        case AST_GLOBAL:
        case AST_NONLOKAL:
            if (node->as.lingkup.nama) {
                for (size_t i = 0; i < node->as.lingkup.jumlah; i++) {
                    free(node->as.lingkup.nama[i]);
                }
                free(node->as.lingkup.nama);
            }
            break;
    }

    free(node);
}

/* ==========================================================
 * PENCETAK STRUKTUR AST (UNTUK FLAG --ast)
 * ========================================================== */
static void cetak_indent_ast(FILE *out, int kedalaman) {
    for (int i = 0; i < kedalaman; i++) {
        fprintf(out, "  ");
    }
}

void cetak_ast(const NodeAST *node, FILE *out, int kedalaman) {
    if (!node) {
        cetak_indent_ast(out, kedalaman);
        fprintf(out, "(Kosong)\n");
        return;
    }

    cetak_indent_ast(out, kedalaman);
    switch (node->tipe) {
        case AST_KOSONG:   fprintf(out, "Kosong\n"); break;
        case AST_BOOL:     fprintf(out, "Bool(%s)\n", node->as.boolean ? "Benar" : "Salah"); break;
        case AST_BULAT:    fprintf(out, "Bulat(%lld)\n", node->as.bulat); break;
        case AST_DESIMAL:  fprintf(out, "Desimal(%g)\n", node->as.desimal); break;
        case AST_TEKS:     fprintf(out, "Teks(\"%s\")\n", node->as.teks); break;
        case AST_IDENT:    fprintf(out, "Ident(%s)\n", node->as.ident); break;
        case AST_HENTI:    fprintf(out, "Henti\n"); break;
        case AST_LANJUT:   fprintf(out, "Lanjut\n"); break;
        case AST_LEWATI:   fprintf(out, "Lewati\n"); break;

        case AST_UNER:
            fprintf(out, "Uner(%s)\n", nama_tipe_token(node->as.uner.op));
            cetak_ast(node->as.uner.operan, out, kedalaman + 1);
            break;

        case AST_BINER:
            fprintf(out, "Biner(%s)\n", nama_tipe_token(node->as.biner.op));
            cetak_ast(node->as.biner.kiri, out, kedalaman + 1);
            cetak_ast(node->as.biner.kanan, out, kedalaman + 1);
            break;

        case AST_BANDING:
            fprintf(out, "Banding(%zu op)\n", node->as.banding.jumlah_op);
            for (size_t i = 0; i <= node->as.banding.jumlah_op; i++) {
                cetak_ast(node->as.banding.operan[i], out, kedalaman + 1);
            }
            break;

        case AST_KONDISIONAL:
            fprintf(out, "Kondisional\n");
            cetak_ast(node->as.kondisional.kondisi, out, kedalaman + 1);
            cetak_ast(node->as.kondisional.benar, out, kedalaman + 1);
            cetak_ast(node->as.kondisional.salah, out, kedalaman + 1);
            break;

        case AST_DAFTAR:
        case AST_TUPEL:
            fprintf(out, "%s(%zu item)\n", node->tipe == AST_DAFTAR ? "Daftar" : "Tupel",
                    node->as.koleksi.jumlah);
            for (size_t i = 0; i < node->as.koleksi.jumlah; i++) {
                cetak_ast(node->as.koleksi.elemen[i], out, kedalaman + 1);
            }
            break;

        case AST_KAMUS:
            fprintf(out, "Kamus(%zu entri)\n", node->as.kamus.jumlah);
            for (size_t i = 0; i < node->as.kamus.jumlah; i++) {
                cetak_ast(node->as.kamus.kunci[i], out, kedalaman + 1);
                cetak_ast(node->as.kamus.nilai[i], out, kedalaman + 2);
            }
            break;

        case AST_INDEKS:
            fprintf(out, "Indeks\n");
            cetak_ast(node->as.indeks.objek, out, kedalaman + 1);
            cetak_ast(node->as.indeks.indeks, out, kedalaman + 1);
            break;

        case AST_IRISAN:
            fprintf(out, "Irisan\n");
            cetak_ast(node->as.irisan.objek, out, kedalaman + 1);
            cetak_ast(node->as.irisan.awal, out, kedalaman + 1);
            cetak_ast(node->as.irisan.akhir, out, kedalaman + 1);
            break;

        case AST_ATRIBUT:
            fprintf(out, "Atribut(.%s)\n", node->as.atribut.nama);
            cetak_ast(node->as.atribut.objek, out, kedalaman + 1);
            break;

        case AST_PANGGIL:
            fprintf(out, "Panggil(%zu arg)\n", node->as.panggil.jumlah_arg);
            cetak_ast(node->as.panggil.fungsi, out, kedalaman + 1);
            for (size_t i = 0; i < node->as.panggil.jumlah_arg; i++) {
                cetak_ast(node->as.panggil.argumen[i], out, kedalaman + 1);
            }
            break;

        case AST_FUNGSI:
        case AST_LAMBDA:
            fprintf(out, "%s(%s, %zu param)\n",
                    node->tipe == AST_FUNGSI ? "Fungsi" : "Lambda",
                    node->as.fungsi.nama ? node->as.fungsi.nama : "<anonim>",
                    node->as.fungsi.jumlah_param);
            cetak_ast(node->as.fungsi.badan, out, kedalaman + 1);
            break;

        case AST_BLOK:
            fprintf(out, "Blok(%zu pernyataan)\n", node->as.blok.jumlah);
            for (size_t i = 0; i < node->as.blok.jumlah; i++) {
                cetak_ast(node->as.blok.pernyataan[i], out, kedalaman + 1);
            }
            break;

        case AST_EKSPRESI_STMT:
            fprintf(out, "EkspresiStmt\n");
            cetak_ast(node->as.ekspresi_stmt.ekspresi, out, kedalaman + 1);
            break;

        case AST_TETAPKAN:
            fprintf(out, "Tetapkan(%zu target)\n", node->as.tetapkan.jumlah_target);
            for (size_t i = 0; i < node->as.tetapkan.jumlah_target; i++) {
                cetak_ast(node->as.tetapkan.target[i], out, kedalaman + 1);
            }
            cetak_ast(node->as.tetapkan.nilai, out, kedalaman + 1);
            break;

        case AST_TETAPKAN_GABUNG:
            fprintf(out, "TetapkanGabung(%s)\n", nama_tipe_token(node->as.tetapkan_gabung.op));
            cetak_ast(node->as.tetapkan_gabung.target, out, kedalaman + 1);
            cetak_ast(node->as.tetapkan_gabung.nilai, out, kedalaman + 1);
            break;

        case AST_JIKA:
            fprintf(out, "Jika(%zu cabang)\n", node->as.jika.jumlah_cabang);
            for (size_t i = 0; i < node->as.jika.jumlah_cabang; i++) {
                cetak_ast(node->as.jika.kondisi[i], out, kedalaman + 1);
                cetak_ast(node->as.jika.blok[i], out, kedalaman + 1);
            }
            if (node->as.jika.blok_lainnya) {
                cetak_ast(node->as.jika.blok_lainnya, out, kedalaman + 1);
            }
            break;

        case AST_SELAMA:
            fprintf(out, "Selama\n");
            cetak_ast(node->as.selama.kondisi, out, kedalaman + 1);
            cetak_ast(node->as.selama.blok, out, kedalaman + 1);
            break;

        case AST_UNTUK:
            fprintf(out, "Untuk(%s)\n", node->as.untuk.variabel);
            cetak_ast(node->as.untuk.iterabel, out, kedalaman + 1);
            cetak_ast(node->as.untuk.blok, out, kedalaman + 1);
            break;

        case AST_KEMBALIKAN:
            fprintf(out, "Kembalikan\n");
            if (node->as.kembalikan.nilai) {
                cetak_ast(node->as.kembalikan.nilai, out, kedalaman + 1);
            }
            break;

        case AST_KELAS:
            fprintf(out, "Kelas(%s)\n", node->as.kelas.nama);
            if (node->as.kelas.induk) cetak_ast(node->as.kelas.induk, out, kedalaman + 1);
            cetak_ast(node->as.kelas.blok, out, kedalaman + 1);
            break;

        case AST_COBA:
            fprintf(out, "Coba\n");
            cetak_ast(node->as.coba.blok_coba, out, kedalaman + 1);
            cetak_ast(node->as.coba.blok_tangkap, out, kedalaman + 1);
            if (node->as.coba.blok_akhirnya) {
                cetak_ast(node->as.coba.blok_akhirnya, out, kedalaman + 1);
            }
            break;

        case AST_BANGKITKAN:
            fprintf(out, "Bangkitkan\n");
            if (node->as.bangkitkan.ekspresi) {
                cetak_ast(node->as.bangkitkan.ekspresi, out, kedalaman + 1);
            }
            break;

        case AST_IMPOR:
            fprintf(out, "Impor(%s)\n", node->as.impor.nama_modul);
            break;

        case AST_DARI_IMPOR:
            fprintf(out, "DariImpor(%s, %zu item)\n", node->as.dari_impor.nama_modul,
                    node->as.dari_impor.jumlah);
            break;

        case AST_GLOBAL:
        case AST_NONLOKAL:
            fprintf(out, "%s(%zu nama)\n", node->tipe == AST_GLOBAL ? "Global" : "Nonlokal",
                    node->as.lingkup.jumlah);
            break;
    }
}
