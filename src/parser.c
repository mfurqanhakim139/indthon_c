#include "parser.h"

/* ==========================================================
 * DEKLARASI FUNGSI INTERNAL
 * ========================================================== */
static NodeAST *urai_ekspresi(KonteksParser *p);
static NodeAST *urai_ekspresi_atau_tupel(KonteksParser *p);
static NodeAST *urai_lambda(KonteksParser *p);
static NodeAST *urai_kondisional(KonteksParser *p);
static NodeAST *urai_atau(KonteksParser *p);
static NodeAST *urai_dan(KonteksParser *p);
static NodeAST *urai_bukan(KonteksParser *p);
static NodeAST *urai_perbandingan(KonteksParser *p);
static NodeAST *urai_tambah_kurang(KonteksParser *p);
static NodeAST *urai_kali_bagi(KonteksParser *p);
static NodeAST *urai_uner(KonteksParser *p);
static NodeAST *urai_pangkat(KonteksParser *p);
static NodeAST *urai_akhiran(KonteksParser *p);
static NodeAST *urai_primer(KonteksParser *p);

static NodeAST *urai_pernyataan(KonteksParser *p);
static NodeAST *urai_blok(KonteksParser *p);

/* ==========================================================
 * UTILITAS NAVIGASI TOKEN & PELAPORAN ERROR
 * ========================================================== */
static const Token *token_kini(const KonteksParser *p) {
    if (p->pos >= p->jumlah) {
        return &p->tokens[p->jumlah - 1];
    }
    return &p->tokens[p->pos];
}

static const Token *token_intip(const KonteksParser *p, size_t offset) {
    if (p->pos + offset >= p->jumlah) {
        return &p->tokens[p->jumlah - 1];
    }
    return &p->tokens[p->pos + offset];
}

static bool cek_token(const KonteksParser *p, TipeToken tipe) {
    return token_kini(p)->tipe == tipe;
}

static const Token *maju_token(KonteksParser *p) {
    const Token *t = token_kini(p);
    if (p->pos < p->jumlah - 1) {
        p->pos++;
    }
    return t;
}

static bool cocok_token(KonteksParser *p, TipeToken tipe) {
    if (cek_token(p, tipe)) {
        maju_token(p);
        return true;
    }
    return false;
}

static void lapor_syntax_error(KonteksParser *p, const Token *t, const char *pesan) {
    if (p->ada_error) return;
    p->ada_error = true;
    fprintf(stderr, "[SYNTAX ERROR] %s (Baris %d, Kolom %d): %s (ditemukan '%s')\n",
            p->nama_file ? p->nama_file : "<input>",
            t->baris, t->kolom, pesan,
            t->lexeme ? t->lexeme : nama_tipe_token(t->tipe));
}

static bool wajib_token(KonteksParser *p, TipeToken tipe, const char *pesan) {
    if (cek_token(p, tipe)) {
        maju_token(p);
        return true;
    }
    lapor_syntax_error(p, token_kini(p), pesan);
    return false;
}

static char *salin_teks_parser(const char *s) {
    if (!s) return NULL;
    size_t len = strlen(s);
    char *buf = (char *)malloc(len + 1);
    if (!buf) {
        fprintf(stderr, "[FATAL] Kehabisan memori di parser.\n");
        exit(1);
    }
    memcpy(buf, s, len + 1);
    return buf;
}

static bool akhir_pernyataan_sederhana(const KonteksParser *p) {
    return cek_token(p, TOKEN_BARIS_BARU) ||
           cek_token(p, TOKEN_TITIK_KOMA) ||
           cek_token(p, TOKEN_DEDENT) ||
           cek_token(p, TOKEN_EOF);
}

static void konsumsi_akhir_pernyataan(KonteksParser *p, const char *pesan) {
    if (cocok_token(p, TOKEN_BARIS_BARU) || cocok_token(p, TOKEN_TITIK_KOMA)) {
        return;
    }
    if (cek_token(p, TOKEN_EOF) || cek_token(p, TOKEN_DEDENT)) {
        return;
    }
    lapor_syntax_error(p, token_kini(p), pesan);
}

/* ==========================================================
 * PENGURAIAN EKSPRESI (URUTAN PRIORITAS PYTHON)
 * ========================================================== */
static NodeAST *urai_ekspresi(KonteksParser *p) {
    return urai_lambda(p);
}

/* Mendukung ekspresi tunggal maupun tupel tanpa kurung: a, b, c */
static NodeAST *urai_ekspresi_atau_tupel(KonteksParser *p) {
    NodeAST *pertama = urai_ekspresi(p);
    if (!pertama || p->ada_error) return pertama;

    if (!cocok_token(p, TOKEN_KOMA)) {
        return pertama;
    }

    size_t kap = 4;
    size_t jumlah = 1;
    NodeAST **elemen = (NodeAST **)malloc(kap * sizeof(NodeAST *));
    elemen[0] = pertama;

    while (!akhir_pernyataan_sederhana(p) &&
           !cek_token(p, TOKEN_SAMA_DENGAN) &&
           !cek_token(p, TOKEN_TITIK_DUA) &&
           !p->ada_error) {
        NodeAST *el = urai_ekspresi(p);
        if (!el || p->ada_error) {
            bebas_ast(el);
            for (size_t i = 0; i < jumlah; i++) bebas_ast(elemen[i]);
            free(elemen);
            return NULL;
        }
        if (jumlah >= kap) {
            kap *= 2;
            elemen = (NodeAST **)realloc(elemen, kap * sizeof(NodeAST *));
        }
        elemen[jumlah++] = el;
        if (!cocok_token(p, TOKEN_KOMA)) break;
    }

    return ast_koleksi(AST_TUPEL, elemen, jumlah, pertama->baris, pertama->kolom);
}

/* 1. Ekspresi Lambda: lambda a, b=10: a + b */
static NodeAST *urai_lambda(KonteksParser *p) {
    if (!cocok_token(p, TOKEN_LAMBDA)) {
        return urai_kondisional(p);
    }

    const Token *tok_awal = &p->tokens[p->pos - 1];
    char **params = NULL;
    NodeAST **defaults = NULL;
    size_t jumlah = 0;
    size_t kap = 0;
    bool ada_default = false;

    if (!cek_token(p, TOKEN_TITIK_DUA)) {
        do {
            if (!cek_token(p, TOKEN_IDENT)) {
                lapor_syntax_error(p, token_kini(p), "Diharapkan nama parameter pada ekspresi lambda.");
                goto gagal_lambda;
            }
            const Token *t_param = maju_token(p);

            if (jumlah >= kap) {
                kap = (kap == 0) ? 4 : kap * 2;
                params = (char **)realloc(params, kap * sizeof(char *));
                defaults = (NodeAST **)realloc(defaults, kap * sizeof(NodeAST *));
            }
            params[jumlah] = salin_teks_parser(t_param->lexeme);
            defaults[jumlah] = NULL;

            if (cocok_token(p, TOKEN_SAMA_DENGAN)) {
                ada_default = true;
                defaults[jumlah] = urai_kondisional(p);
                if (!defaults[jumlah] || p->ada_error) {
                    jumlah++;
                    goto gagal_lambda;
                }
            } else if (ada_default) {
                lapor_syntax_error(p, t_param, "Parameter tanpa nilai bawaan tidak boleh mengikuti parameter bernilai bawaan.");
                jumlah++;
                goto gagal_lambda;
            }
            jumlah++;
        } while (cocok_token(p, TOKEN_KOMA));
    }

    if (!wajib_token(p, TOKEN_TITIK_DUA, "Diharapkan tanda ':' setelah daftar parameter lambda.")) {
        goto gagal_lambda;
    }

    NodeAST *badan = urai_ekspresi(p);
    if (!badan || p->ada_error) {
        bebas_ast(badan);
        goto gagal_lambda;
    }

    return ast_lambda(params, defaults, jumlah, badan, tok_awal->baris, tok_awal->kolom);

gagal_lambda:
    for (size_t i = 0; i < jumlah; i++) {
        free(params[i]);
        bebas_ast(defaults[i]);
    }
    free(params);
    free(defaults);
    return NULL;
}

/* 2. Ekspresi Kondisional (Ternary): nilai_benar jika kondisi lainnya nilai_salah */
static NodeAST *urai_kondisional(KonteksParser *p) {
    NodeAST *benar = urai_atau(p);
    if (!benar || p->ada_error) return benar;

    if (cocok_token(p, TOKEN_JIKA)) {
        const Token *tok_jika = &p->tokens[p->pos - 1];
        NodeAST *kondisi = urai_atau(p);
        if (!kondisi || p->ada_error) {
            bebas_ast(benar);
            bebas_ast(kondisi);
            return NULL;
        }
        if (!wajib_token(p, TOKEN_LAINNYA, "Diharapkan kata kunci 'lainnya' pada ekspresi kondisional.")) {
            bebas_ast(benar);
            bebas_ast(kondisi);
            return NULL;
        }
        NodeAST *salah = urai_kondisional(p);
        if (!salah || p->ada_error) {
            bebas_ast(benar);
            bebas_ast(kondisi);
            bebas_ast(salah);
            return NULL;
        }
        return ast_kondisional(kondisi, benar, salah, tok_jika->baris, tok_jika->kolom);
    }

    return benar;
}

/* 3. Logika OR: a atau b */
static NodeAST *urai_atau(KonteksParser *p) {
    NodeAST *kiri = urai_dan(p);
    if (!kiri || p->ada_error) return kiri;

    while (cocok_token(p, TOKEN_ATAU)) {
        const Token *op = &p->tokens[p->pos - 1];
        NodeAST *kanan = urai_dan(p);
        if (!kanan || p->ada_error) {
            bebas_ast(kiri);
            bebas_ast(kanan);
            return NULL;
        }
        kiri = ast_biner(TOKEN_ATAU, kiri, kanan, op->baris, op->kolom);
    }
    return kiri;
}

/* 4. Logika AND: a dan b */
static NodeAST *urai_dan(KonteksParser *p) {
    NodeAST *kiri = urai_bukan(p);
    if (!kiri || p->ada_error) return kiri;

    while (cocok_token(p, TOKEN_DAN)) {
        const Token *op = &p->tokens[p->pos - 1];
        NodeAST *kanan = urai_bukan(p);
        if (!kanan || p->ada_error) {
            bebas_ast(kiri);
            bebas_ast(kanan);
            return NULL;
        }
        kiri = ast_biner(TOKEN_DAN, kiri, kanan, op->baris, op->kolom);
    }
    return kiri;
}

/* 5. Logika NOT: bukan x */
static NodeAST *urai_bukan(KonteksParser *p) {
    if (cocok_token(p, TOKEN_BUKAN)) {
        const Token *op = &p->tokens[p->pos - 1];
        NodeAST *operan = urai_bukan(p);
        if (!operan || p->ada_error) {
            bebas_ast(operan);
            return NULL;
        }
        return ast_uner(TOKEN_BUKAN, operan, op->baris, op->kolom);
    }
    return urai_perbandingan(p);
}

static bool adalah_op_banding(const KonteksParser *p) {
    TipeToken t = token_kini(p)->tipe;
    if (t == TOKEN_SAMA_SAMA || t == TOKEN_TIDAK_SAMA ||
        t == TOKEN_KURANG_DARI || t == TOKEN_LEBIH_DARI ||
        t == TOKEN_KURANG_SAMA_DGN || t == TOKEN_LEBIH_SAMA_DGN ||
        t == TOKEN_DALAM || t == TOKEN_ADALAH) {
        return true;
    }
    if (t == TOKEN_BUKAN && token_intip(p, 1)->tipe == TOKEN_DALAM) {
        return true;
    }
    return false;
}

/* 6. Perbandingan: ==, !=, <, >, <=, >=, dalam, bukan dalam, adalah, adalah bukan */
static NodeAST *urai_perbandingan(KonteksParser *p) {
    NodeAST *pertama = urai_tambah_kurang(p);
    if (!pertama || p->ada_error) return pertama;

    if (!adalah_op_banding(p)) {
        return pertama;
    }

    size_t kap = 4;
    size_t jumlah_op = 0;
    NodeAST **operan = (NodeAST **)malloc((kap + 1) * sizeof(NodeAST *));
    TipeToken *ops = (TipeToken *)malloc(kap * sizeof(TipeToken));
    bool *negasi = (bool *)calloc(kap, sizeof(bool));
    operan[0] = pertama;
    int baris_awal = pertama->baris;
    int kolom_awal = pertama->kolom;

    while (adalah_op_banding(p)) {
        if (jumlah_op >= kap) {
            kap *= 2;
            operan = (NodeAST **)realloc(operan, (kap + 1) * sizeof(NodeAST *));
            ops = (TipeToken *)realloc(ops, kap * sizeof(TipeToken));
            negasi = (bool *)realloc(negasi, kap * sizeof(bool));
            negasi[jumlah_op] = false;
        }

        const Token *t = maju_token(p);
        if (t->tipe == TOKEN_BUKAN && cek_token(p, TOKEN_DALAM)) {
            maju_token(p);
            ops[jumlah_op] = TOKEN_DALAM;
            negasi[jumlah_op] = true;
        } else if (t->tipe == TOKEN_ADALAH && cek_token(p, TOKEN_BUKAN)) {
            maju_token(p);
            ops[jumlah_op] = TOKEN_ADALAH;
            negasi[jumlah_op] = true;
        } else {
            ops[jumlah_op] = t->tipe;
            negasi[jumlah_op] = false;
        }

        NodeAST *berikutnya = urai_tambah_kurang(p);
        if (!berikutnya || p->ada_error) {
            bebas_ast(berikutnya);
            for (size_t i = 0; i <= jumlah_op; i++) bebas_ast(operan[i]);
            free(operan);
            free(ops);
            free(negasi);
            return NULL;
        }
        operan[jumlah_op + 1] = berikutnya;
        jumlah_op++;
    }

    if (jumlah_op == 1 && negasi[0]) {
        free(negasi);
        NodeAST *inner = ast_banding(operan, ops, 1, baris_awal, kolom_awal);
        return ast_uner(TOKEN_BUKAN, inner, baris_awal, kolom_awal);
    }

    free(negasi);
    return ast_banding(operan, ops, jumlah_op, baris_awal, kolom_awal);
}

/* 7. Penjumlahan & Pengurangan: + - */
static NodeAST *urai_tambah_kurang(KonteksParser *p) {
    NodeAST *kiri = urai_kali_bagi(p);
    if (!kiri || p->ada_error) return kiri;

    while (cek_token(p, TOKEN_TAMBAH) || cek_token(p, TOKEN_KURANG)) {
        const Token *op = maju_token(p);
        NodeAST *kanan = urai_kali_bagi(p);
        if (!kanan || p->ada_error) {
            bebas_ast(kiri);
            bebas_ast(kanan);
            return NULL;
        }
        kiri = ast_biner(op->tipe, kiri, kanan, op->baris, op->kolom);
    }
    return kiri;
}

/* 8. Perkalian, Pembagian, Pembagian Bulat, Modulo: * / // % */
static NodeAST *urai_kali_bagi(KonteksParser *p) {
    NodeAST *kiri = urai_uner(p);
    if (!kiri || p->ada_error) return kiri;

    while (cek_token(p, TOKEN_KALI) || cek_token(p, TOKEN_BAGI) ||
           cek_token(p, TOKEN_BAGI_BULAT) || cek_token(p, TOKEN_MODULO)) {
        const Token *op = maju_token(p);
        NodeAST *kanan = urai_uner(p);
        if (!kanan || p->ada_error) {
            bebas_ast(kiri);
            bebas_ast(kanan);
            return NULL;
        }
        kiri = ast_biner(op->tipe, kiri, kanan, op->baris, op->kolom);
    }
    return kiri;
}

/* 9. Operator Uner: +x, -x */
static NodeAST *urai_uner(KonteksParser *p) {
    if (cek_token(p, TOKEN_TAMBAH) || cek_token(p, TOKEN_KURANG)) {
        const Token *op = maju_token(p);
        NodeAST *operan = urai_uner(p);
        if (!operan || p->ada_error) {
            bebas_ast(operan);
            return NULL;
        }
        return ast_uner(op->tipe, operan, op->baris, op->kolom);
    }
    return urai_pangkat(p);
}

/* 10. Perpangkatan (Asosiatif Kanan): a ** b */
static NodeAST *urai_pangkat(KonteksParser *p) {
    NodeAST *basis = urai_akhiran(p);
    if (!basis || p->ada_error) return basis;

    if (cocok_token(p, TOKEN_PANGKAT)) {
        const Token *op = &p->tokens[p->pos - 1];
        NodeAST *eksponen = urai_uner(p);
        if (!eksponen || p->ada_error) {
            bebas_ast(basis);
            bebas_ast(eksponen);
            return NULL;
        }
        return ast_biner(TOKEN_PANGKAT, basis, eksponen, op->baris, op->kolom);
    }
    return basis;
}

static NodeAST **urai_daftar_argumen(KonteksParser *p, TipeToken penutup, size_t *out_jumlah) {
    NodeAST **items = NULL;
    size_t jumlah = 0;
    size_t kap = 0;

    if (!cek_token(p, penutup)) {
        while (!p->ada_error) {
            NodeAST *item = urai_ekspresi(p);
            if (!item || p->ada_error) {
                bebas_ast(item);
                for (size_t i = 0; i < jumlah; i++) bebas_ast(items[i]);
                free(items);
                return NULL;
            }
            if (jumlah >= kap) {
                kap = (kap == 0) ? 4 : kap * 2;
                items = (NodeAST **)realloc(items, kap * sizeof(NodeAST *));
            }
            items[jumlah++] = item;

            if (!cocok_token(p, TOKEN_KOMA)) break;
            if (cek_token(p, penutup)) break;
        }
    }

    *out_jumlah = jumlah;
    return items;
}

/* 11. Ekspresi Akhiran: panggil(), indeks[], irisan[a:b:c], atribut.nama */
static NodeAST *urai_akhiran(KonteksParser *p) {
    NodeAST *objek = urai_primer(p);
    if (!objek || p->ada_error) return objek;

    for (;;) {
        if (cocok_token(p, TOKEN_KURUNG_BUKA)) {
            const Token *tok_buka = &p->tokens[p->pos - 1];
            size_t jumlah_arg = 0;
            NodeAST **args = urai_daftar_argumen(p, TOKEN_KURUNG_TUTUP, &jumlah_arg);
            if (p->ada_error) {
                bebas_ast(objek);
                return NULL;
            }
            if (!wajib_token(p, TOKEN_KURUNG_TUTUP, "Diharapkan ')' untuk menutup pemanggilan fungsi.")) {
                for (size_t i = 0; i < jumlah_arg; i++) bebas_ast(args[i]);
                free(args);
                bebas_ast(objek);
                return NULL;
            }
            objek = ast_panggil(objek, args, jumlah_arg, tok_buka->baris, tok_buka->kolom);

        } else if (cocok_token(p, TOKEN_SIKU_BUKA)) {
            const Token *tok_siku = &p->tokens[p->pos - 1];
            NodeAST *awal = NULL;
            NodeAST *akhir = NULL;
            NodeAST *langkah = NULL;
            bool adalah_irisan = false;

            if (!cek_token(p, TOKEN_TITIK_DUA)) {
                awal = urai_ekspresi(p);
                if (!awal || p->ada_error) {
                    bebas_ast(awal);
                    bebas_ast(objek);
                    return NULL;
                }
            }

            if (cocok_token(p, TOKEN_TITIK_DUA)) {
                adalah_irisan = true;
                if (!cek_token(p, TOKEN_TITIK_DUA) && !cek_token(p, TOKEN_SIKU_TUTUP)) {
                    akhir = urai_ekspresi(p);
                    if (!akhir || p->ada_error) {
                        bebas_ast(awal);
                        bebas_ast(akhir);
                        bebas_ast(objek);
                        return NULL;
                    }
                }
                if (cocok_token(p, TOKEN_TITIK_DUA)) {
                    if (!cek_token(p, TOKEN_SIKU_TUTUP)) {
                        langkah = urai_ekspresi(p);
                        if (!langkah || p->ada_error) {
                            bebas_ast(awal);
                            bebas_ast(akhir);
                            bebas_ast(langkah);
                            bebas_ast(objek);
                            return NULL;
                        }
                    }
                }
            }

            if (!wajib_token(p, TOKEN_SIKU_TUTUP, "Diharapkan ']' untuk menutup operasi indeks/irisan.")) {
                bebas_ast(awal);
                bebas_ast(akhir);
                bebas_ast(langkah);
                bebas_ast(objek);
                return NULL;
            }

            if (adalah_irisan) {
                objek = ast_irisan(objek, awal, akhir, langkah, tok_siku->baris, tok_siku->kolom);
            } else {
                objek = ast_indeks(objek, awal, tok_siku->baris, tok_siku->kolom);
            }

        } else if (cocok_token(p, TOKEN_TITIK)) {
            const Token *tok_titik = &p->tokens[p->pos - 1];
            if (!cek_token(p, TOKEN_IDENT)) {
                lapor_syntax_error(p, token_kini(p), "Diharapkan nama atribut setelah tanda '.'.");
                bebas_ast(objek);
                return NULL;
            }
            const Token *t_attr = maju_token(p);
            objek = ast_atribut(objek, t_attr->lexeme, tok_titik->baris, tok_titik->kolom);

        } else {
            break;
        }
    }

    return objek;
}

/* 12. Ekspresi Primer: Literal, Identifier, (), [], {} */
static NodeAST *urai_primer(KonteksParser *p) {
    const Token *t = token_kini(p);

    if (cocok_token(p, TOKEN_KOSONG)) {
        return ast_kosong(t->baris, t->kolom);
    }
    if (cocok_token(p, TOKEN_BENAR)) {
        return ast_bool(true, t->baris, t->kolom);
    }
    if (cocok_token(p, TOKEN_SALAH)) {
        return ast_bool(false, t->baris, t->kolom);
    }
    if (cocok_token(p, TOKEN_BULAT)) {
        return ast_bulat(t->nilai_bulat, t->baris, t->kolom);
    }
    if (cocok_token(p, TOKEN_DESIMAL)) {
        return ast_desimal(t->nilai_desimal, t->baris, t->kolom);
    }
    if (cocok_token(p, TOKEN_TEKS)) {
        size_t total_len = strlen(t->lexeme);
        char *gabung = salin_teks_parser(t->lexeme);
        while (cek_token(p, TOKEN_TEKS)) {
            const Token *next_s = maju_token(p);
            size_t add_len = strlen(next_s->lexeme);
            gabung = (char *)realloc(gabung, total_len + add_len + 1);
            memcpy(gabung + total_len, next_s->lexeme, add_len + 1);
            total_len += add_len;
        }
        NodeAST *node = ast_teks(gabung, t->baris, t->kolom);
        free(gabung);
        return node;
    }
    if (cocok_token(p, TOKEN_IDENT)) {
        return ast_ident(t->lexeme, t->baris, t->kolom);
    }

    if (cocok_token(p, TOKEN_KURUNG_BUKA)) {
        if (cocok_token(p, TOKEN_KURUNG_TUTUP)) {
            return ast_koleksi(AST_TUPEL, NULL, 0, t->baris, t->kolom);
        }

        NodeAST *pertama = urai_ekspresi(p);
        if (!pertama || p->ada_error) {
            bebas_ast(pertama);
            return NULL;
        }

        if (cocok_token(p, TOKEN_KOMA)) {
            size_t kap = 4;
            size_t jumlah = 1;
            NodeAST **elemen = (NodeAST **)malloc(kap * sizeof(NodeAST *));
            elemen[0] = pertama;

            while (!cek_token(p, TOKEN_KURUNG_TUTUP) && !p->ada_error) {
                NodeAST *el = urai_ekspresi(p);
                if (!el || p->ada_error) {
                    bebas_ast(el);
                    for (size_t i = 0; i < jumlah; i++) bebas_ast(elemen[i]);
                    free(elemen);
                    return NULL;
                }
                if (jumlah >= kap) {
                    kap *= 2;
                    elemen = (NodeAST **)realloc(elemen, kap * sizeof(NodeAST *));
                }
                elemen[jumlah++] = el;
                if (!cocok_token(p, TOKEN_KOMA)) break;
            }

            if (!wajib_token(p, TOKEN_KURUNG_TUTUP, "Diharapkan ')' untuk menutup tupel.")) {
                for (size_t i = 0; i < jumlah; i++) bebas_ast(elemen[i]);
                free(elemen);
                return NULL;
            }
            return ast_koleksi(AST_TUPEL, elemen, jumlah, t->baris, t->kolom);
        }

        if (!wajib_token(p, TOKEN_KURUNG_TUTUP, "Diharapkan ')' setelah ekspresi.")) {
            bebas_ast(pertama);
            return NULL;
        }
        return pertama;
    }

    if (cocok_token(p, TOKEN_SIKU_BUKA)) {
        size_t jumlah = 0;
        NodeAST **elemen = urai_daftar_argumen(p, TOKEN_SIKU_TUTUP, &jumlah);
        if (p->ada_error) return NULL;

        if (!wajib_token(p, TOKEN_SIKU_TUTUP, "Diharapkan ']' untuk menutup literal daftar.")) {
            for (size_t i = 0; i < jumlah; i++) bebas_ast(elemen[i]);
            free(elemen);
            return NULL;
        }
        return ast_koleksi(AST_DAFTAR, elemen, jumlah, t->baris, t->kolom);
    }

    if (cocok_token(p, TOKEN_KURAWAL_BUKA)) {
        NodeAST **kunci = NULL;
        NodeAST **nilai = NULL;
        size_t jumlah = 0;
        size_t kap = 0;

        if (!cek_token(p, TOKEN_KURAWAL_TUTUP)) {
            while (!p->ada_error) {
                NodeAST *k = urai_ekspresi(p);
                if (!k || p->ada_error) {
                    bebas_ast(k);
                    goto gagal_kamus;
                }
                if (!wajib_token(p, TOKEN_TITIK_DUA, "Diharapkan ':' antara kunci dan nilai pada kamus.")) {
                    bebas_ast(k);
                    goto gagal_kamus;
                }
                NodeAST *v = urai_ekspresi(p);
                if (!v || p->ada_error) {
                    bebas_ast(k);
                    bebas_ast(v);
                    goto gagal_kamus;
                }

                if (jumlah >= kap) {
                    kap = (kap == 0) ? 4 : kap * 2;
                    kunci = (NodeAST **)realloc(kunci, kap * sizeof(NodeAST *));
                    nilai = (NodeAST **)realloc(nilai, kap * sizeof(NodeAST *));
                }
                kunci[jumlah] = k;
                nilai[jumlah] = v;
                jumlah++;

                if (!cocok_token(p, TOKEN_KOMA)) break;
                if (cek_token(p, TOKEN_KURAWAL_TUTUP)) break;
            }
        }

        if (!wajib_token(p, TOKEN_KURAWAL_TUTUP, "Diharapkan '}' untuk menutup literal kamus.")) {
            goto gagal_kamus;
        }
        return ast_kamus(kunci, nilai, jumlah, t->baris, t->kolom);

    gagal_kamus:
        for (size_t i = 0; i < jumlah; i++) {
            bebas_ast(kunci[i]);
            bebas_ast(nilai[i]);
        }
        free(kunci);
        free(nilai);
        return NULL;
    }

    lapor_syntax_error(p, t, "Ekspresi tidak valid atau tidak terduga.");
    return NULL;
}

/* ==========================================================
 * PENGURAIAN BLOK INDENTASI (INDENT ... DEDENT)
 * ========================================================== */
static NodeAST *urai_blok(KonteksParser *p) {
    const Token *tok_awal = token_kini(p);

    /* Mendukung pernyataan sebaris setelah ':', misal: jika x > 0: cetak(x) */
    if (!cek_token(p, TOKEN_BARIS_BARU)) {
        NodeAST *stmt = urai_pernyataan(p);
        if (!stmt || p->ada_error) {
            bebas_ast(stmt);
            return NULL;
        }
        NodeAST **daftar = (NodeAST **)malloc(sizeof(NodeAST *));
        daftar[0] = stmt;
        return ast_blok(daftar, 1, stmt->baris, stmt->kolom);
    }

    while (cocok_token(p, TOKEN_BARIS_BARU)) {}

    if (!wajib_token(p, TOKEN_INDENT, "Diharapkan blok berindentasi setelah tanda ':'.")) {
        return NULL;
    }

    NodeAST **daftar = NULL;
    size_t jumlah = 0;
    size_t kap = 0;

    while (!cek_token(p, TOKEN_DEDENT) && !cek_token(p, TOKEN_EOF) && !p->ada_error) {
        while (cocok_token(p, TOKEN_BARIS_BARU)) {}
        if (cek_token(p, TOKEN_DEDENT) || cek_token(p, TOKEN_EOF)) break;

        NodeAST *stmt = urai_pernyataan(p);
        if (!stmt || p->ada_error) {
            bebas_ast(stmt);
            break;
        }
        if (jumlah >= kap) {
            kap = (kap == 0) ? 8 : kap * 2;
            daftar = (NodeAST **)realloc(daftar, kap * sizeof(NodeAST *));
        }
        daftar[jumlah++] = stmt;
    }

    if (p->ada_error) {
        for (size_t i = 0; i < jumlah; i++) bebas_ast(daftar[i]);
        free(daftar);
        return NULL;
    }

    if (!wajib_token(p, TOKEN_DEDENT, "Diharapkan pengurangan indentasi (dedent) untuk menutup blok.")) {
        for (size_t i = 0; i < jumlah; i++) bebas_ast(daftar[i]);
        free(daftar);
        return NULL;
    }

    return ast_blok(daftar, jumlah, tok_awal->baris, tok_awal->kolom);
}

/* ==========================================================
 * VALIDASI TARGET PENETAPAN VARIABEL (ASSIGNMENT)
 * ========================================================== */
static bool adalah_target_tunggal(const NodeAST *node) {
    if (!node) return false;
    return node->tipe == AST_IDENT ||
           node->tipe == AST_INDEKS ||
           node->tipe == AST_ATRIBUT;
}

static bool adalah_target_penetapan(const NodeAST *node) {
    if (!node) return false;
    if (adalah_target_tunggal(node)) return true;
    if (node->tipe == AST_TUPEL || node->tipe == AST_DAFTAR) {
        if (node->as.koleksi.jumlah == 0) return false;
        for (size_t i = 0; i < node->as.koleksi.jumlah; i++) {
            if (!adalah_target_penetapan(node->as.koleksi.elemen[i])) return false;
        }
        return true;
    }
    return false;
}

static bool adalah_op_tetapkan_gabung(TipeToken t) {
    return t == TOKEN_TAMBAH_SAMA || t == TOKEN_KURANG_SAMA ||
           t == TOKEN_KALI_SAMA || t == TOKEN_BAGI_SAMA ||
           t == TOKEN_BAGI_BULAT_SAMA || t == TOKEN_MODULO_SAMA ||
           t == TOKEN_PANGKAT_SAMA;
}

/* ==========================================================
 * PENGURAIAN PERNYATAAN MAJEMUK
 * ========================================================== */
static NodeAST *urai_jika(KonteksParser *p) {
    const Token *tok_awal = maju_token(p); /* TOKEN_JIKA */
    size_t kap = 4;
    size_t jumlah = 0;
    NodeAST **kondisi = (NodeAST **)malloc(kap * sizeof(NodeAST *));
    NodeAST **blok = (NodeAST **)malloc(kap * sizeof(NodeAST *));
    NodeAST *blok_lainnya = NULL;

    NodeAST *k0 = urai_ekspresi(p);
    if (!k0 || p->ada_error) {
        bebas_ast(k0);
        goto gagal_jika;
    }
    if (!wajib_token(p, TOKEN_TITIK_DUA, "Diharapkan ':' setelah kondisi 'jika'.")) {
        bebas_ast(k0);
        goto gagal_jika;
    }
    NodeAST *b0 = urai_blok(p);
    if (!b0 || p->ada_error) {
        bebas_ast(k0);
        bebas_ast(b0);
        goto gagal_jika;
    }
    kondisi[jumlah] = k0;
    blok[jumlah] = b0;
    jumlah++;

    while (cocok_token(p, TOKEN_SELAIN_JIKA)) {
        if (jumlah >= kap) {
            kap *= 2;
            kondisi = (NodeAST **)realloc(kondisi, kap * sizeof(NodeAST *));
            blok = (NodeAST **)realloc(blok, kap * sizeof(NodeAST *));
        }
        NodeAST *ki = urai_ekspresi(p);
        if (!ki || p->ada_error) {
            bebas_ast(ki);
            goto gagal_jika;
        }
        if (!wajib_token(p, TOKEN_TITIK_DUA, "Diharapkan ':' setelah kondisi 'selain_jika'.")) {
            bebas_ast(ki);
            goto gagal_jika;
        }
        NodeAST *bi = urai_blok(p);
        if (!bi || p->ada_error) {
            bebas_ast(ki);
            bebas_ast(bi);
            goto gagal_jika;
        }
        kondisi[jumlah] = ki;
        blok[jumlah] = bi;
        jumlah++;
    }

    if (cocok_token(p, TOKEN_LAINNYA)) {
        if (!wajib_token(p, TOKEN_TITIK_DUA, "Diharapkan ':' setelah 'lainnya'.")) {
            goto gagal_jika;
        }
        blok_lainnya = urai_blok(p);
        if (!blok_lainnya || p->ada_error) {
            bebas_ast(blok_lainnya);
            goto gagal_jika;
        }
    }

    return ast_jika(kondisi, blok, jumlah, blok_lainnya, tok_awal->baris, tok_awal->kolom);

gagal_jika:
    for (size_t i = 0; i < jumlah; i++) {
        bebas_ast(kondisi[i]);
        bebas_ast(blok[i]);
    }
    free(kondisi);
    free(blok);
    return NULL;
}

static NodeAST *urai_selama(KonteksParser *p) {
    const Token *tok_awal = maju_token(p); /* TOKEN_SELAMA */
    NodeAST *kondisi = urai_ekspresi(p);
    if (!kondisi || p->ada_error) {
        bebas_ast(kondisi);
        return NULL;
    }
    if (!wajib_token(p, TOKEN_TITIK_DUA, "Diharapkan ':' setelah kondisi 'selama'.")) {
        bebas_ast(kondisi);
        return NULL;
    }

    p->kedalaman_loop++;
    NodeAST *blok = urai_blok(p);
    p->kedalaman_loop--;
    if (!blok || p->ada_error) {
        bebas_ast(kondisi);
        bebas_ast(blok);
        return NULL;
    }

    NodeAST *blok_lainnya = NULL;
    if (cocok_token(p, TOKEN_LAINNYA)) {
        if (!wajib_token(p, TOKEN_TITIK_DUA, "Diharapkan ':' setelah 'lainnya' pada perulangan.")) {
            bebas_ast(kondisi);
            bebas_ast(blok);
            return NULL;
        }
        blok_lainnya = urai_blok(p);
        if (!blok_lainnya || p->ada_error) {
            bebas_ast(kondisi);
            bebas_ast(blok);
            bebas_ast(blok_lainnya);
            return NULL;
        }
    }

    return ast_selama(kondisi, blok, blok_lainnya, tok_awal->baris, tok_awal->kolom);
}

static NodeAST *urai_untuk(KonteksParser *p) {
    const Token *tok_awal = maju_token(p); /* TOKEN_UNTUK */
    if (!cek_token(p, TOKEN_IDENT)) {
        lapor_syntax_error(p, token_kini(p), "Diharapkan nama variabel iterasi setelah 'untuk'.");
        return NULL;
    }
    const Token *t_var = maju_token(p);

    if (!wajib_token(p, TOKEN_DALAM, "Diharapkan kata kunci 'dalam' pada pernyataan 'untuk'.")) {
        return NULL;
    }

    NodeAST *iterabel = urai_ekspresi_atau_tupel(p);
    if (!iterabel || p->ada_error) {
        bebas_ast(iterabel);
        return NULL;
    }

    if (!wajib_token(p, TOKEN_TITIK_DUA, "Diharapkan ':' setelah ekspresi iterabel 'untuk'.")) {
        bebas_ast(iterabel);
        return NULL;
    }

    p->kedalaman_loop++;
    NodeAST *blok = urai_blok(p);
    p->kedalaman_loop--;
    if (!blok || p->ada_error) {
        bebas_ast(iterabel);
        bebas_ast(blok);
        return NULL;
    }

    NodeAST *blok_lainnya = NULL;
    if (cocok_token(p, TOKEN_LAINNYA)) {
        if (!wajib_token(p, TOKEN_TITIK_DUA, "Diharapkan ':' setelah 'lainnya' pada perulangan.")) {
            bebas_ast(iterabel);
            bebas_ast(blok);
            return NULL;
        }
        blok_lainnya = urai_blok(p);
        if (!blok_lainnya || p->ada_error) {
            bebas_ast(iterabel);
            bebas_ast(blok);
            bebas_ast(blok_lainnya);
            return NULL;
        }
    }

    return ast_untuk(t_var->lexeme, iterabel, blok, blok_lainnya, tok_awal->baris, tok_awal->kolom);
}

static NodeAST *urai_fungsi(KonteksParser *p) {
    const Token *tok_awal = maju_token(p); /* TOKEN_FUNGSI */
    if (!cek_token(p, TOKEN_IDENT)) {
        lapor_syntax_error(p, token_kini(p), "Diharapkan nama fungsi setelah 'fungsi'.");
        return NULL;
    }
    const Token *t_nama = maju_token(p);

    if (!wajib_token(p, TOKEN_KURUNG_BUKA, "Diharapkan '(' setelah nama fungsi.")) {
        return NULL;
    }

    char **params = NULL;
    NodeAST **defaults = NULL;
    size_t jumlah = 0;
    size_t kap = 0;
    bool ada_default = false;

    if (!cek_token(p, TOKEN_KURUNG_TUTUP)) {
        while (!p->ada_error) {
            if (!cek_token(p, TOKEN_IDENT)) {
                lapor_syntax_error(p, token_kini(p), "Diharapkan nama parameter fungsi.");
                goto gagal_fungsi;
            }
            const Token *t_param = maju_token(p);

            if (jumlah >= kap) {
                kap = (kap == 0) ? 4 : kap * 2;
                params = (char **)realloc(params, kap * sizeof(char *));
                defaults = (NodeAST **)realloc(defaults, kap * sizeof(NodeAST *));
            }
            params[jumlah] = salin_teks_parser(t_param->lexeme);
            defaults[jumlah] = NULL;

            if (cocok_token(p, TOKEN_SAMA_DENGAN)) {
                ada_default = true;
                defaults[jumlah] = urai_ekspresi(p);
                if (!defaults[jumlah] || p->ada_error) {
                    jumlah++;
                    goto gagal_fungsi;
                }
            } else if (ada_default) {
                lapor_syntax_error(p, t_param, "Parameter tanpa nilai bawaan tidak boleh mengikuti parameter bernilai bawaan.");
                jumlah++;
                goto gagal_fungsi;
            }
            jumlah++;

            if (!cocok_token(p, TOKEN_KOMA)) break;
            if (cek_token(p, TOKEN_KURUNG_TUTUP)) break;
        }
    }

    if (!wajib_token(p, TOKEN_KURUNG_TUTUP, "Diharapkan ')' untuk menutup daftar parameter fungsi.")) {
        goto gagal_fungsi;
    }

    /* Dukungan opsional anotasi tipe kembalian: -> tipe */
    if (cocok_token(p, TOKEN_PANAH)) {
        NodeAST *anotasi = urai_ekspresi(p);
        bebas_ast(anotasi);
        if (p->ada_error) goto gagal_fungsi;
    }

    if (!wajib_token(p, TOKEN_TITIK_DUA, "Diharapkan ':' sebelum badan fungsi.")) {
        goto gagal_fungsi;
    }

    int loop_lama = p->kedalaman_loop;
    p->kedalaman_loop = 0;
    p->kedalaman_fungsi++;
    NodeAST *blok = urai_blok(p);
    p->kedalaman_fungsi--;
    p->kedalaman_loop = loop_lama;

    if (!blok || p->ada_error) {
        bebas_ast(blok);
        goto gagal_fungsi;
    }

    return ast_fungsi(t_nama->lexeme, params, defaults, jumlah, blok, tok_awal->baris, tok_awal->kolom);

gagal_fungsi:
    for (size_t i = 0; i < jumlah; i++) {
        free(params[i]);
        bebas_ast(defaults[i]);
    }
    free(params);
    free(defaults);
    return NULL;
}

static NodeAST *urai_kelas(KonteksParser *p) {
    const Token *tok_awal = maju_token(p); /* TOKEN_KELAS */
    if (!cek_token(p, TOKEN_IDENT)) {
        lapor_syntax_error(p, token_kini(p), "Diharapkan nama kelas setelah 'kelas'.");
        return NULL;
    }
    const Token *t_nama = maju_token(p);
    NodeAST *induk = NULL;

    if (cocok_token(p, TOKEN_KURUNG_BUKA)) {
        if (!cek_token(p, TOKEN_KURUNG_TUTUP)) {
            induk = urai_ekspresi(p);
            if (!induk || p->ada_error) {
                bebas_ast(induk);
                return NULL;
            }
        }
        if (!wajib_token(p, TOKEN_KURUNG_TUTUP, "Diharapkan ')' setelah kelas induk.")) {
            bebas_ast(induk);
            return NULL;
        }
    }

    if (!wajib_token(p, TOKEN_TITIK_DUA, "Diharapkan ':' sebelum badan kelas.")) {
        bebas_ast(induk);
        return NULL;
    }

    int loop_lama = p->kedalaman_loop;
    int fungsi_lama = p->kedalaman_fungsi;
    p->kedalaman_loop = 0;
    p->kedalaman_fungsi = 0;
    NodeAST *blok = urai_blok(p);
    p->kedalaman_loop = loop_lama;
    p->kedalaman_fungsi = fungsi_lama;

    if (!blok || p->ada_error) {
        bebas_ast(induk);
        bebas_ast(blok);
        return NULL;
    }

    return ast_kelas(t_nama->lexeme, induk, blok, tok_awal->baris, tok_awal->kolom);
}

static NodeAST *urai_coba(KonteksParser *p) {
    const Token *tok_awal = maju_token(p); /* TOKEN_COBA */
    if (!wajib_token(p, TOKEN_TITIK_DUA, "Diharapkan ':' setelah 'coba'.")) {
        return NULL;
    }

    NodeAST *blok_coba = urai_blok(p);
    if (!blok_coba || p->ada_error) {
        bebas_ast(blok_coba);
        return NULL;
    }

    char *tipe_error = NULL;
    char *nama_var = NULL;
    NodeAST *blok_tangkap = NULL;
    NodeAST *blok_akhirnya = NULL;

    if (cocok_token(p, TOKEN_TANGKAP)) {
        if (cek_token(p, TOKEN_IDENT)) {
            tipe_error = salin_teks_parser(maju_token(p)->lexeme);
        }
        if (cocok_token(p, TOKEN_SEBAGAI)) {
            if (!cek_token(p, TOKEN_IDENT)) {
                lapor_syntax_error(p, token_kini(p), "Diharapkan nama variabel penampung error setelah 'sebagai'.");
                free(tipe_error);
                bebas_ast(blok_coba);
                return NULL;
            }
            nama_var = salin_teks_parser(maju_token(p)->lexeme);
        }
        if (!wajib_token(p, TOKEN_TITIK_DUA, "Diharapkan ':' setelah klausa 'tangkap'.")) {
            free(tipe_error);
            free(nama_var);
            bebas_ast(blok_coba);
            return NULL;
        }
        blok_tangkap = urai_blok(p);
        if (!blok_tangkap || p->ada_error) {
            free(tipe_error);
            free(nama_var);
            bebas_ast(blok_coba);
            bebas_ast(blok_tangkap);
            return NULL;
        }
    }

    if (cocok_token(p, TOKEN_AKHIRNYA)) {
        if (!wajib_token(p, TOKEN_TITIK_DUA, "Diharapkan ':' setelah 'akhirnya'.")) {
            free(tipe_error);
            free(nama_var);
            bebas_ast(blok_coba);
            bebas_ast(blok_tangkap);
            return NULL;
        }
        blok_akhirnya = urai_blok(p);
        if (!blok_akhirnya || p->ada_error) {
            free(tipe_error);
            free(nama_var);
            bebas_ast(blok_coba);
            bebas_ast(blok_tangkap);
            bebas_ast(blok_akhirnya);
            return NULL;
        }
    }

    if (!blok_tangkap && !blok_akhirnya) {
        lapor_syntax_error(p, tok_awal, "Blok 'coba' wajib memiliki minimal satu klausa 'tangkap' atau 'akhirnya'.");
        bebas_ast(blok_coba);
        return NULL;
    }

    NodeAST *node = ast_coba(blok_coba, tipe_error, nama_var, blok_tangkap, blok_akhirnya,
                             tok_awal->baris, tok_awal->kolom);
    free(tipe_error);
    free(nama_var);
    return node;
}

/* ==========================================================
 * PENGURAIAN PERNYATAAN SEDERHANA & PENETAPAN
 * ========================================================== */
static char *urai_nama_modul(KonteksParser *p) {
    if (!cek_token(p, TOKEN_IDENT)) {
        lapor_syntax_error(p, token_kini(p), "Diharapkan nama modul.");
        return NULL;
    }
    const Token *t = maju_token(p);
    size_t len = strlen(t->lexeme);
    char *nama = salin_teks_parser(t->lexeme);

    while (cocok_token(p, TOKEN_TITIK)) {
        if (!cek_token(p, TOKEN_IDENT)) {
            lapor_syntax_error(p, token_kini(p), "Diharapkan nama submodul setelah '.'.");
            free(nama);
            return NULL;
        }
        const Token *sub = maju_token(p);
        size_t sub_len = strlen(sub->lexeme);
        nama = (char *)realloc(nama, len + 1 + sub_len + 1);
        nama[len] = '.';
        memcpy(nama + len + 1, sub->lexeme, sub_len + 1);
        len += 1 + sub_len;
    }
    return nama;
}

static NodeAST *urai_impor(KonteksParser *p) {
    const Token *tok_awal = maju_token(p); /* TOKEN_IMPOR */
    char *nama_modul = urai_nama_modul(p);
    if (!nama_modul) return NULL;

    char *alias = NULL;
    if (cocok_token(p, TOKEN_SEBAGAI)) {
        if (!cek_token(p, TOKEN_IDENT)) {
            lapor_syntax_error(p, token_kini(p), "Diharapkan nama alias setelah 'sebagai'.");
            free(nama_modul);
            return NULL;
        }
        alias = salin_teks_parser(maju_token(p)->lexeme);
    }

    konsumsi_akhir_pernyataan(p, "Diharapkan baris baru setelah pernyataan 'impor'.");
    if (p->ada_error) {
        free(nama_modul);
        free(alias);
        return NULL;
    }

    NodeAST *node = ast_impor(nama_modul, alias, tok_awal->baris, tok_awal->kolom);
    free(nama_modul);
    free(alias);
    return node;
}

static NodeAST *urai_dari_impor(KonteksParser *p) {
    const Token *tok_awal = maju_token(p); /* TOKEN_DARI */
    char *nama_modul = urai_nama_modul(p);
    if (!nama_modul) return NULL;

    if (!wajib_token(p, TOKEN_IMPOR, "Diharapkan kata kunci 'impor' setelah nama modul.")) {
        free(nama_modul);
        return NULL;
    }

    char **simbol = NULL;
    char **alias = NULL;
    size_t jumlah = 0;
    size_t kap = 0;

    if (cocok_token(p, TOKEN_KALI)) {
        simbol = (char **)malloc(sizeof(char *));
        alias = (char **)malloc(sizeof(char *));
        simbol[0] = salin_teks_parser("*");
        alias[0] = NULL;
        jumlah = 1;
    } else {
        do {
            if (!cek_token(p, TOKEN_IDENT)) {
                lapor_syntax_error(p, token_kini(p), "Diharapkan nama simbol yang diimpor.");
                goto gagal_dari_impor;
            }
            const Token *t_sim = maju_token(p);

            if (jumlah >= kap) {
                kap = (kap == 0) ? 4 : kap * 2;
                simbol = (char **)realloc(simbol, kap * sizeof(char *));
                alias = (char **)realloc(alias, kap * sizeof(char *));
            }
            simbol[jumlah] = salin_teks_parser(t_sim->lexeme);
            alias[jumlah] = NULL;

            if (cocok_token(p, TOKEN_SEBAGAI)) {
                if (!cek_token(p, TOKEN_IDENT)) {
                    lapor_syntax_error(p, token_kini(p), "Diharapkan nama alias setelah 'sebagai'.");
                    jumlah++;
                    goto gagal_dari_impor;
                }
                alias[jumlah] = salin_teks_parser(maju_token(p)->lexeme);
            }
            jumlah++;
        } while (cocok_token(p, TOKEN_KOMA));
    }

    konsumsi_akhir_pernyataan(p, "Diharapkan baris baru setelah pernyataan 'dari ... impor'.");
    if (p->ada_error) goto gagal_dari_impor;

    NodeAST *node = ast_dari_impor(nama_modul, simbol, alias, jumlah, tok_awal->baris, tok_awal->kolom);
    free(nama_modul);
    return node;

gagal_dari_impor:
    free(nama_modul);
    for (size_t i = 0; i < jumlah; i++) {
        free(simbol[i]);
        free(alias[i]);
    }
    free(simbol);
    free(alias);
    return NULL;
}

static NodeAST *urai_deklarasi_lingkup(KonteksParser *p, TipeNodeAST tipe) {
    const Token *tok_awal = maju_token(p); /* TOKEN_GLOBAL atau TOKEN_NONLOKAL */
    char **nama = NULL;
    size_t jumlah = 0;
    size_t kap = 0;

    do {
        if (!cek_token(p, TOKEN_IDENT)) {
            lapor_syntax_error(p, token_kini(p), "Diharapkan nama variabel.");
            for (size_t i = 0; i < jumlah; i++) free(nama[i]);
            free(nama);
            return NULL;
        }
        if (jumlah >= kap) {
            kap = (kap == 0) ? 4 : kap * 2;
            nama = (char **)realloc(nama, kap * sizeof(char *));
        }
        nama[jumlah++] = salin_teks_parser(maju_token(p)->lexeme);
    } while (cocok_token(p, TOKEN_KOMA));

    konsumsi_akhir_pernyataan(p, "Diharapkan baris baru setelah deklarasi variabel lingkup.");
    if (p->ada_error) {
        for (size_t i = 0; i < jumlah; i++) free(nama[i]);
        free(nama);
        return NULL;
    }

    return ast_lingkup(tipe, nama, jumlah, tok_awal->baris, tok_awal->kolom);
}

static NodeAST *urai_pernyataan(KonteksParser *p) {
    while (cocok_token(p, TOKEN_BARIS_BARU)) {}
    if (cek_token(p, TOKEN_EOF)) return NULL;

    const Token *t = token_kini(p);

    /* 1. Pernyataan Majemuk */
    if (cek_token(p, TOKEN_JIKA))     return urai_jika(p);
    if (cek_token(p, TOKEN_SELAMA))   return urai_selama(p);
    if (cek_token(p, TOKEN_UNTUK))    return urai_untuk(p);
    if (cek_token(p, TOKEN_FUNGSI))   return urai_fungsi(p);
    if (cek_token(p, TOKEN_KELAS))    return urai_kelas(p);
    if (cek_token(p, TOKEN_COBA))     return urai_coba(p);

    /* 2. Pernyataan Kata Kunci Sederhana */
    if (cocok_token(p, TOKEN_KEMBALIKAN)) {
        if (p->kedalaman_fungsi == 0) {
            lapor_syntax_error(p, t, "'kembalikan' hanya dapat digunakan di dalam fungsi.");
            return NULL;
        }
        NodeAST *nilai = NULL;
        if (!akhir_pernyataan_sederhana(p)) {
            nilai = urai_ekspresi_atau_tupel(p);
            if (!nilai || p->ada_error) {
                bebas_ast(nilai);
                return NULL;
            }
        }
        konsumsi_akhir_pernyataan(p, "Diharapkan baris baru setelah 'kembalikan'.");
        if (p->ada_error) {
            bebas_ast(nilai);
            return NULL;
        }
        return ast_kembalikan(nilai, t->baris, t->kolom);
    }

    if (cocok_token(p, TOKEN_HENTI)) {
        if (p->kedalaman_loop == 0) {
            lapor_syntax_error(p, t, "'henti' hanya dapat digunakan di dalam perulangan.");
            return NULL;
        }
        konsumsi_akhir_pernyataan(p, "Diharapkan baris baru setelah 'henti'.");
        return p->ada_error ? NULL : ast_sederhana(AST_HENTI, t->baris, t->kolom);
    }

    if (cocok_token(p, TOKEN_LANJUT)) {
        if (p->kedalaman_loop == 0) {
            lapor_syntax_error(p, t, "'lanjut' hanya dapat digunakan di dalam perulangan.");
            return NULL;
        }
        konsumsi_akhir_pernyataan(p, "Diharapkan baris baru setelah 'lanjut'.");
        return p->ada_error ? NULL : ast_sederhana(AST_LANJUT, t->baris, t->kolom);
    }

    if (cocok_token(p, TOKEN_LEWATI)) {
        konsumsi_akhir_pernyataan(p, "Diharapkan baris baru setelah 'lewati'.");
        return p->ada_error ? NULL : ast_sederhana(AST_LEWATI, t->baris, t->kolom);
    }

    if (cocok_token(p, TOKEN_BANGKITKAN)) {
        NodeAST *eks = NULL;
        if (!akhir_pernyataan_sederhana(p)) {
            eks = urai_ekspresi(p);
            if (!eks || p->ada_error) {
                bebas_ast(eks);
                return NULL;
            }
        }
        konsumsi_akhir_pernyataan(p, "Diharapkan baris baru setelah 'bangkitkan'.");
        if (p->ada_error) {
            bebas_ast(eks);
            return NULL;
        }
        return ast_bangkitkan(eks, t->baris, t->kolom);
    }

    if (cek_token(p, TOKEN_IMPOR))    return urai_impor(p);
    if (cek_token(p, TOKEN_DARI))     return urai_dari_impor(p);
    if (cek_token(p, TOKEN_GLOBAL))   return urai_deklarasi_lingkup(p, AST_GLOBAL);
    if (cek_token(p, TOKEN_NONLOKAL)) return urai_deklarasi_lingkup(p, AST_NONLOKAL);

    /* 3. Penetapan Variabel (=, +=, -=, ...) atau Pernyataan Ekspresi */
    NodeAST *kiri = urai_ekspresi_atau_tupel(p);
    if (!kiri || p->ada_error) {
        bebas_ast(kiri);
        return NULL;
    }

    /* Penetapan Gabung: x += 1 */
    if (adalah_op_tetapkan_gabung(token_kini(p)->tipe)) {
        const Token *op = maju_token(p);
        if (!adalah_target_tunggal(kiri)) {
            lapor_syntax_error(p, op, "Target penetapan gabung tidak valid.");
            bebas_ast(kiri);
            return NULL;
        }
        NodeAST *nilai = urai_ekspresi_atau_tupel(p);
        if (!nilai || p->ada_error) {
            bebas_ast(kiri);
            bebas_ast(nilai);
            return NULL;
        }
        konsumsi_akhir_pernyataan(p, "Diharapkan baris baru setelah penetapan gabung.");
        if (p->ada_error) {
            bebas_ast(kiri);
            bebas_ast(nilai);
            return NULL;
        }
        return ast_tetapkan_gabung(kiri, op->tipe, nilai, op->baris, op->kolom);
    }

    /* Penetapan Standar / Berantai: x = 10 atau a = b = 10 atau a, b = 1, 2 */
    if (cek_token(p, TOKEN_SAMA_DENGAN)) {
        size_t kap = 4;
        size_t jumlah_target = 0;
        NodeAST **targets = (NodeAST **)malloc(kap * sizeof(NodeAST *));
        NodeAST *kandidat = kiri;
        int baris_eq = token_kini(p)->baris;
        int kolom_eq = token_kini(p)->kolom;

        while (cocok_token(p, TOKEN_SAMA_DENGAN)) {
            if (!adalah_target_penetapan(kandidat)) {
                lapor_syntax_error(p, &p->tokens[p->pos - 1], "Target penetapan variabel tidak valid.");
                bebas_ast(kandidat);
                for (size_t i = 0; i < jumlah_target; i++) bebas_ast(targets[i]);
                free(targets);
                return NULL;
            }
            if (jumlah_target >= kap) {
                kap *= 2;
                targets = (NodeAST **)realloc(targets, kap * sizeof(NodeAST *));
            }
            targets[jumlah_target++] = kandidat;

            kandidat = urai_ekspresi_atau_tupel(p);
            if (!kandidat || p->ada_error) {
                bebas_ast(kandidat);
                for (size_t i = 0; i < jumlah_target; i++) bebas_ast(targets[i]);
                free(targets);
                return NULL;
            }
        }

        konsumsi_akhir_pernyataan(p, "Diharapkan baris baru setelah pernyataan penetapan.");
        if (p->ada_error) {
            bebas_ast(kandidat);
            for (size_t i = 0; i < jumlah_target; i++) bebas_ast(targets[i]);
            free(targets);
            return NULL;
        }

        return ast_tetapkan(targets, jumlah_target, kandidat, baris_eq, kolom_eq);
    }

    /* Pernyataan Ekspresi Biasa (misal: cetak("Halo")) */
    konsumsi_akhir_pernyataan(p, "Diharapkan baris baru setelah pernyataan.");
    if (p->ada_error) {
        bebas_ast(kiri);
        return NULL;
    }
    return ast_ekspresi_stmt(kiri, kiri->baris, kiri->kolom);
}

/* ==========================================================
 * ENTRY POINT PUBLIK PARSER
 * ========================================================== */
NodeAST *urai_ekspresi_tunggal(const DaftarToken *daftar, const char *nama_file, bool *sukses) {
    KonteksParser p;
    memset(&p, 0, sizeof(KonteksParser));
    p.tokens = daftar->data;
    p.jumlah = daftar->jumlah;
    p.nama_file = nama_file;

    while (cocok_token(&p, TOKEN_BARIS_BARU)) {}
    NodeAST *hasil = urai_ekspresi(&p);
    while (cocok_token(&p, TOKEN_BARIS_BARU)) {}

    if (!p.ada_error && !cek_token(&p, TOKEN_EOF)) {
        lapor_syntax_error(&p, token_kini(&p), "Token berlebih setelah akhir ekspresi.");
        bebas_ast(hasil);
        hasil = NULL;
    }

    if (sukses) *sukses = !p.ada_error;
    return hasil;
}

NodeAST *urai_program(const DaftarToken *daftar, const char *nama_file, bool *sukses) {
    KonteksParser p;
    memset(&p, 0, sizeof(KonteksParser));
    p.tokens = daftar->data;
    p.jumlah = daftar->jumlah;
    p.nama_file = nama_file;

    NodeAST **daftar_stmt = NULL;
    size_t jumlah = 0;
    size_t kap = 0;

    while (!cek_token(&p, TOKEN_EOF) && !p.ada_error) {
        while (cocok_token(&p, TOKEN_BARIS_BARU)) {}
        if (cek_token(&p, TOKEN_EOF)) break;

        NodeAST *stmt = urai_pernyataan(&p);
        if (!stmt || p.ada_error) {
            bebas_ast(stmt);
            break;
        }
        if (jumlah >= kap) {
            kap = (kap == 0) ? 16 : kap * 2;
            daftar_stmt = (NodeAST **)realloc(daftar_stmt, kap * sizeof(NodeAST *));
        }
        daftar_stmt[jumlah++] = stmt;
    }

    if (p.ada_error) {
        for (size_t i = 0; i < jumlah; i++) bebas_ast(daftar_stmt[i]);
        free(daftar_stmt);
        if (sukses) *sukses = false;
        return NULL;
    }

    if (sukses) *sukses = true;
    return ast_blok(daftar_stmt, jumlah, 1, 1);
}
