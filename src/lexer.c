#include "lexer.h"
#include <ctype.h>
#include <errno.h>

typedef struct {
    const char *sumber;
    const char *nama_file;
    size_t pos;
    size_t panjang;
    int baris;
    int kolom;
    int stack_indent[MAKS_KEDALAMAN_INDENT];
    int top_indent;
    int level_kurung;
    bool awal_baris;
    bool ada_error;
} KonteksLexer;

typedef struct {
    const char *kata;
    TipeToken tipe;
} PetaKeyword;

static const PetaKeyword DAFTAR_KEYWORD[] = {
    {"Kosong",      TOKEN_KOSONG},
    {"Benar",       TOKEN_BENAR},
    {"Salah",       TOKEN_SALAH},
    {"dan",         TOKEN_DAN},
    {"atau",        TOKEN_ATAU},
    {"bukan",       TOKEN_BUKAN},
    {"adalah",      TOKEN_ADALAH},
    {"dalam",       TOKEN_DALAM},
    {"jika",        TOKEN_JIKA},
    {"selain_jika", TOKEN_SELAIN_JIKA},
    {"lainnya",     TOKEN_LAINNYA},
    {"untuk",       TOKEN_UNTUK},
    {"selama",      TOKEN_SELAMA},
    {"henti",       TOKEN_HENTI},
    {"lanjut",      TOKEN_LANJUT},
    {"lewati",      TOKEN_LEWATI},
    {"fungsi",      TOKEN_FUNGSI},
    {"kembalikan",  TOKEN_KEMBALIKAN},
    {"lambda",      TOKEN_LAMBDA},
    {"kelas",       TOKEN_KELAS},
    {"coba",        TOKEN_COBA},
    {"tangkap",     TOKEN_TANGKAP},
    {"akhirnya",    TOKEN_AKHIRNYA},
    {"bangkitkan",  TOKEN_BANGKITKAN},
    {"impor",       TOKEN_IMPOR},
    {"dari",        TOKEN_DARI},
    {"sebagai",     TOKEN_SEBAGAI},
    {"global",      TOKEN_GLOBAL},
    {"nonlokal",    TOKEN_NONLOKAL},
    {NULL,          TOKEN_EOF}
};

static char *duplikat_teks(const char *s, size_t n) {
    char *hasil = (char *)malloc(n + 1);
    if (!hasil) {
        fprintf(stderr, "[FATAL] Kehabisan memori di lexer.\n");
        exit(1);
    }
    if (s && n > 0) {
        memcpy(hasil, s, n);
    }
    hasil[n] = '\0';
    return hasil;
}

static void tambah_token(DaftarToken *daftar, TipeToken tipe, char *lexeme,
                         long long v_bulat, double v_desimal, int baris, int kolom) {
    if (daftar->jumlah >= daftar->kapasitas) {
        daftar->kapasitas = (daftar->kapasitas == 0) ? 64 : daftar->kapasitas * 2;
        daftar->data = (Token *)realloc(daftar->data, daftar->kapasitas * sizeof(Token));
        if (!daftar->data) {
            fprintf(stderr, "[FATAL] Gagal memperbesar daftar token.\n");
            exit(1);
        }
    }
    Token *t = &daftar->data[daftar->jumlah++];
    t->tipe = tipe;
    t->lexeme = lexeme;
    t->nilai_bulat = v_bulat;
    t->nilai_desimal = v_desimal;
    t->baris = baris;
    t->kolom = kolom;
}

static void lapor_error_lexer(KonteksLexer *lex, DaftarToken *daftar,
                              int baris, int kolom, const char *pesan) {
    lex->ada_error = true;
    fprintf(stderr, "[LEXICAL ERROR] %s (Baris %d, Kolom %d): %s\n",
            lex->nama_file ? lex->nama_file : "<input>", baris, kolom, pesan);
    tambah_token(daftar, TOKEN_ERROR, duplikat_teks(pesan, strlen(pesan)), 0, 0.0, baris, kolom);
}

static char lihat_kar(const KonteksLexer *lex, size_t offset) {
    if (lex->pos + offset >= lex->panjang) return '\0';
    return lex->sumber[lex->pos + offset];
}

static char maju_kar(KonteksLexer *lex) {
    if (lex->pos >= lex->panjang) return '\0';
    char c = lex->sumber[lex->pos++];
    if (c == '\n') {
        lex->baris++;
        lex->kolom = 1;
    } else {
        lex->kolom++;
    }
    return c;
}

static bool huruf_awal_ident(unsigned char c) {
    return isalpha(c) || c == '_' || c >= 0x80;
}

static bool huruf_isi_ident(unsigned char c) {
    return isalnum(c) || c == '_' || c >= 0x80;
}

static TipeToken cek_keyword(const char *kata) {
    for (int i = 0; DAFTAR_KEYWORD[i].kata != NULL; i++) {
        if (strcmp(kata, DAFTAR_KEYWORD[i].kata) == 0) {
            return DAFTAR_KEYWORD[i].tipe;
        }
    }
    return TOKEN_IDENT;
}

/* Memproses indentasi pada awal setiap baris logis */
static void proses_indentasi(KonteksLexer *lex, DaftarToken *daftar) {
    while (lex->pos < lex->panjang) {
        size_t pos_simpan = lex->pos;
        int baris_simpan = lex->baris;
        int kolom_simpan = lex->kolom;
        int spasi = 0;

        while (lex->pos < lex->panjang) {
            char c = lihat_kar(lex, 0);
            if (c == ' ') {
                spasi++;
                maju_kar(lex);
            } else if (c == '\t') {
                spasi += 4;
                maju_kar(lex);
            } else {
                break;
            }
        }

        char berikutnya = lihat_kar(lex, 0);

        /* Lewati baris kosong atau baris yang hanya berisi komentar */
        if (berikutnya == '\r' || berikutnya == '\n' || berikutnya == '#' || berikutnya == '\0') {
            if (berikutnya == '#') {
                while (lex->pos < lex->panjang && lihat_kar(lex, 0) != '\n') {
                    maju_kar(lex);
                }
            }
            if (lihat_kar(lex, 0) == '\r') maju_kar(lex);
            if (lihat_kar(lex, 0) == '\n') {
                maju_kar(lex);
                continue;
            }
            /* Jika sudah mencapai akhir file */
            lex->awal_baris = false;
            return;
        }

        /* Jika berada di dalam tanda kurung (), [], {}, abaikan indentasi */
        if (lex->level_kurung > 0) {
            lex->awal_baris = false;
            return;
        }

        int indent_sekarang = lex->stack_indent[lex->top_indent];
        if (spasi > indent_sekarang) {
            if (lex->top_indent + 1 >= MAKS_KEDALAMAN_INDENT) {
                lapor_error_lexer(lex, daftar, baris_simpan, kolom_simpan,
                                  "Kedalaman indentasi melebihi batas maksimum.");
                return;
            }
            lex->stack_indent[++lex->top_indent] = spasi;
            tambah_token(daftar, TOKEN_INDENT, duplikat_teks("<INDENT>", 8),
                         0, 0.0, baris_simpan, kolom_simpan);
        } else if (spasi < indent_sekarang) {
            while (lex->top_indent > 0 && lex->stack_indent[lex->top_indent] > spasi) {
                lex->top_indent--;
                tambah_token(daftar, TOKEN_DEDENT, duplikat_teks("<DEDENT>", 8),
                             0, 0.0, baris_simpan, kolom_simpan);
            }
            if (lex->stack_indent[lex->top_indent] != spasi) {
                lapor_error_lexer(lex, daftar, baris_simpan, kolom_simpan,
                                  "Tingkat indentasi (dedent) tidak sejajar dengan blok sebelumnya.");
                return;
            }
        }

        (void)pos_simpan;
        lex->awal_baris = false;
        return;
    }
}

/* Memindai literal teks ('...', "...", '''...''', """...""") */
static void scan_string(KonteksLexer *lex, DaftarToken *daftar) {
    int baris_awal = lex->baris;
    int kolom_awal = lex->kolom;
    char kutip = maju_kar(lex);
    bool tiga_kutip = false;

    if (lihat_kar(lex, 0) == kutip && lihat_kar(lex, 1) == kutip) {
        tiga_kutip = true;
        maju_kar(lex);
        maju_kar(lex);
    }

    size_t kap = 64;
    size_t len = 0;
    char *buf = (char *)malloc(kap);
    if (!buf) {
        fprintf(stderr, "[FATAL] Kehabisan memori saat memindai string.\n");
        exit(1);
    }

    while (lex->pos < lex->panjang) {
        char c = lihat_kar(lex, 0);

        if (tiga_kutip) {
            if (c == kutip && lihat_kar(lex, 1) == kutip && lihat_kar(lex, 2) == kutip) {
                maju_kar(lex);
                maju_kar(lex);
                maju_kar(lex);
                buf[len] = '\0';
                tambah_token(daftar, TOKEN_TEKS, buf, 0, 0.0, baris_awal, kolom_awal);
                return;
            }
        } else {
            if (c == kutip) {
                maju_kar(lex);
                buf[len] = '\0';
                tambah_token(daftar, TOKEN_TEKS, buf, 0, 0.0, baris_awal, kolom_awal);
                return;
            }
            if (c == '\n' || c == '\r') {
                free(buf);
                lapor_error_lexer(lex, daftar, baris_awal, kolom_awal,
                                  "Literal teks tidak ditutup sebelum akhir baris.");
                return;
            }
        }

        maju_kar(lex);
        if (c == '\\' && lex->pos < lex->panjang) {
            char esc = maju_kar(lex);
            switch (esc) {
                case 'n':  c = '\n'; break;
                case 't':  c = '\t'; break;
                case 'r':  c = '\r'; break;
                case '\\': c = '\\'; break;
                case '\'': c = '\''; break;
                case '"':  c = '"';  break;
                case '0':  c = '\0'; break;
                case '\n': continue; /* Penyambungan baris di dalam string */
                default:   c = esc;  break;
            }
        }

        if (len + 2 >= kap) {
            kap *= 2;
            buf = (char *)realloc(buf, kap);
        }
        buf[len++] = c;
    }

    free(buf);
    lapor_error_lexer(lex, daftar, baris_awal, kolom_awal,
                      "Literal teks mencapai akhir berkas tanpa tanda kutip penutup.");
}

/* Memindai angka bulat (desimal, 0x, 0b, 0o) dan angka desimal (float) */
static void scan_angka(KonteksLexer *lex, DaftarToken *daftar) {
    int baris_awal = lex->baris;
    int kolom_awal = lex->kolom;
    size_t mulai = lex->pos;
    bool adalah_desimal = false;
    int basis = 10;

    if (lihat_kar(lex, 0) == '0') {
        char prefix = (char)tolower((unsigned char)lihat_kar(lex, 1));
        if (prefix == 'x') {
            basis = 16;
            maju_kar(lex);
            maju_kar(lex);
        } else if (prefix == 'b') {
            basis = 2;
            maju_kar(lex);
            maju_kar(lex);
        } else if (prefix == 'o') {
            basis = 8;
            maju_kar(lex);
            maju_kar(lex);
        }
    }

    char bersih[128];
    size_t idx_bersih = 0;

    while (lex->pos < lex->panjang) {
        char c = lihat_kar(lex, 0);
        if (c == '_') {
            maju_kar(lex);
            continue;
        }
        if (basis == 16 && isxdigit((unsigned char)c)) {
            if (idx_bersih + 1 < sizeof(bersih)) bersih[idx_bersih++] = c;
            maju_kar(lex);
        } else if (basis == 2 && (c == '0' || c == '1')) {
            if (idx_bersih + 1 < sizeof(bersih)) bersih[idx_bersih++] = c;
            maju_kar(lex);
        } else if (basis == 8 && (c >= '0' && c <= '7')) {
            if (idx_bersih + 1 < sizeof(bersih)) bersih[idx_bersih++] = c;
            maju_kar(lex);
        } else if (basis == 10 && isdigit((unsigned char)c)) {
            if (idx_bersih + 1 < sizeof(bersih)) bersih[idx_bersih++] = c;
            maju_kar(lex);
        } else {
            break;
        }
    }

    if (basis == 10 && lihat_kar(lex, 0) == '.' && isdigit((unsigned char)lihat_kar(lex, 1))) {
        adalah_desimal = true;
        if (idx_bersih + 1 < sizeof(bersih)) bersih[idx_bersih++] = maju_kar(lex);
        while (lex->pos < lex->panjang) {
            char c = lihat_kar(lex, 0);
            if (c == '_') {
                maju_kar(lex);
                continue;
            }
            if (isdigit((unsigned char)c)) {
                if (idx_bersih + 1 < sizeof(bersih)) bersih[idx_bersih++] = maju_kar(lex);
            } else {
                break;
            }
        }
    }

    if (basis == 10 && (lihat_kar(lex, 0) == 'e' || lihat_kar(lex, 0) == 'E')) {
        adalah_desimal = true;
        if (idx_bersih + 1 < sizeof(bersih)) bersih[idx_bersih++] = maju_kar(lex);
        if (lihat_kar(lex, 0) == '+' || lihat_kar(lex, 0) == '-') {
            if (idx_bersih + 1 < sizeof(bersih)) bersih[idx_bersih++] = maju_kar(lex);
        }
        while (lex->pos < lex->panjang && isdigit((unsigned char)lihat_kar(lex, 0))) {
            if (idx_bersih + 1 < sizeof(bersih)) bersih[idx_bersih++] = maju_kar(lex);
        }
    }

    bersih[idx_bersih] = '\0';
    char *raw = duplikat_teks(lex->sumber + mulai, lex->pos - mulai);

    if (adalah_desimal) {
        double val = strtod(bersih, NULL);
        tambah_token(daftar, TOKEN_DESIMAL, raw, 0, val, baris_awal, kolom_awal);
    } else {
        errno = 0;
        long long val = strtoll(bersih, NULL, basis);
        if (errno == ERANGE) {
            free(raw);
            lapor_error_lexer(lex, daftar, baris_awal, kolom_awal,
                              "Nilai bilangan bulat melampaui batas kapasitas.");
            return;
        }
        tambah_token(daftar, TOKEN_BULAT, raw, val, 0.0, baris_awal, kolom_awal);
    }
}

/* Memindai identifier atau kata kunci */
static void scan_ident(KonteksLexer *lex, DaftarToken *daftar) {
    int baris_awal = lex->baris;
    int kolom_awal = lex->kolom;
    size_t mulai = lex->pos;

    while (lex->pos < lex->panjang && huruf_isi_ident((unsigned char)lihat_kar(lex, 0))) {
        maju_kar(lex);
    }

    size_t len = lex->pos - mulai;
    char *kata = duplikat_teks(lex->sumber + mulai, len);
    TipeToken tipe = cek_keyword(kata);
    tambah_token(daftar, tipe, kata, 0, 0.0, baris_awal, kolom_awal);
}

DaftarToken tokenisasi_sumber(const char *sumber, const char *nama_file, bool *sukses) {
    DaftarToken daftar;
    daftar.data = NULL;
    daftar.jumlah = 0;
    daftar.kapasitas = 0;

    KonteksLexer lex;
    memset(&lex, 0, sizeof(KonteksLexer));
    lex.sumber = sumber ? sumber : "";
    lex.nama_file = nama_file;
    lex.panjang = strlen(lex.sumber);
    lex.baris = 1;
    lex.kolom = 1;
    lex.awal_baris = true;

    /* Lewati UTF-8 BOM jika ada */
    if (lex.panjang >= 3 &&
        (unsigned char)lex.sumber[0] == 0xEF &&
        (unsigned char)lex.sumber[1] == 0xBB &&
        (unsigned char)lex.sumber[2] == 0xBF) {
        lex.pos = 3;
    }

    while (lex.pos < lex.panjang && !lex.ada_error) {
        if (lex.awal_baris) {
            proses_indentasi(&lex, &daftar);
            if (lex.ada_error || lex.pos >= lex.panjang) break;
        }

        char c = lihat_kar(&lex, 0);

        /* Spasi di tengah baris */
        if (c == ' ' || c == '\t') {
            maju_kar(&lex);
            continue;
        }

        /* Komentar hingga akhir baris */
        if (c == '#') {
            while (lex.pos < lex.panjang && lihat_kar(&lex, 0) != '\n') {
                maju_kar(&lex);
            }
            continue;
        }

        /* Penyambungan baris eksplisit dengan backslash '\' */
        if (c == '\\') {
            maju_kar(&lex);
            if (lihat_kar(&lex, 0) == '\r') maju_kar(&lex);
            if (lihat_kar(&lex, 0) == '\n') {
                maju_kar(&lex);
                continue;
            }
            lapor_error_lexer(&lex, &daftar, lex.baris, lex.kolom,
                              "Karakter '\\' harus diikuti baris baru.");
            break;
        }

        /* Baris baru */
        if (c == '\r' || c == '\n') {
            int b = lex.baris;
            int k = lex.kolom;
            if (c == '\r') maju_kar(&lex);
            if (lihat_kar(&lex, 0) == '\n') maju_kar(&lex);

            if (lex.level_kurung == 0) {
                tambah_token(&daftar, TOKEN_BARIS_BARU, duplikat_teks("\\n", 2), 0, 0.0, b, k);
                lex.awal_baris = true;
            }
            continue;
        }

        /* Literal string */
        if (c == '"' || c == '\'') {
            scan_string(&lex, &daftar);
            continue;
        }

        /* Angka */
        if (isdigit((unsigned char)c)) {
            scan_angka(&lex, &daftar);
            continue;
        }

        /* Identifier atau Keyword */
        if (huruf_awal_ident((unsigned char)c)) {
            scan_ident(&lex, &daftar);
            continue;
        }

        /* Operator & Tanda Baca */
        int b = lex.baris;
        int k = lex.kolom;
        maju_kar(&lex);
        char c2 = lihat_kar(&lex, 0);

        switch (c) {
            case '(':
                lex.level_kurung++;
                tambah_token(&daftar, TOKEN_KURUNG_BUKA, duplikat_teks("(", 1), 0, 0.0, b, k);
                break;
            case ')':
                if (lex.level_kurung > 0) lex.level_kurung--;
                tambah_token(&daftar, TOKEN_KURUNG_TUTUP, duplikat_teks(")", 1), 0, 0.0, b, k);
                break;
            case '[':
                lex.level_kurung++;
                tambah_token(&daftar, TOKEN_SIKU_BUKA, duplikat_teks("[", 1), 0, 0.0, b, k);
                break;
            case ']':
                if (lex.level_kurung > 0) lex.level_kurung--;
                tambah_token(&daftar, TOKEN_SIKU_TUTUP, duplikat_teks("]", 1), 0, 0.0, b, k);
                break;
            case '{':
                lex.level_kurung++;
                tambah_token(&daftar, TOKEN_KURAWAL_BUKA, duplikat_teks("{", 1), 0, 0.0, b, k);
                break;
            case '}':
                if (lex.level_kurung > 0) lex.level_kurung--;
                tambah_token(&daftar, TOKEN_KURAWAL_TUTUP, duplikat_teks("}", 1), 0, 0.0, b, k);
                break;
            case ',':
                tambah_token(&daftar, TOKEN_KOMA, duplikat_teks(",", 1), 0, 0.0, b, k);
                break;
            case ':':
                tambah_token(&daftar, TOKEN_TITIK_DUA, duplikat_teks(":", 1), 0, 0.0, b, k);
                break;
            case '.':
                tambah_token(&daftar, TOKEN_TITIK, duplikat_teks(".", 1), 0, 0.0, b, k);
                break;
            case ';':
                tambah_token(&daftar, TOKEN_TITIK_KOMA, duplikat_teks(";", 1), 0, 0.0, b, k);
                break;
            case '+':
                if (c2 == '=') {
                    maju_kar(&lex);
                    tambah_token(&daftar, TOKEN_TAMBAH_SAMA, duplikat_teks("+=", 2), 0, 0.0, b, k);
                } else {
                    tambah_token(&daftar, TOKEN_TAMBAH, duplikat_teks("+", 1), 0, 0.0, b, k);
                }
                break;
            case '-':
                if (c2 == '=') {
                    maju_kar(&lex);
                    tambah_token(&daftar, TOKEN_KURANG_SAMA, duplikat_teks("-=", 2), 0, 0.0, b, k);
                } else if (c2 == '>') {
                    maju_kar(&lex);
                    tambah_token(&daftar, TOKEN_PANAH, duplikat_teks("->", 2), 0, 0.0, b, k);
                } else {
                    tambah_token(&daftar, TOKEN_KURANG, duplikat_teks("-", 1), 0, 0.0, b, k);
                }
                break;
            case '*':
                if (c2 == '*') {
                    maju_kar(&lex);
                    if (lihat_kar(&lex, 0) == '=') {
                        maju_kar(&lex);
                        tambah_token(&daftar, TOKEN_PANGKAT_SAMA, duplikat_teks("**=", 3), 0, 0.0, b, k);
                    } else {
                        tambah_token(&daftar, TOKEN_PANGKAT, duplikat_teks("**", 2), 0, 0.0, b, k);
                    }
                } else if (c2 == '=') {
                    maju_kar(&lex);
                    tambah_token(&daftar, TOKEN_KALI_SAMA, duplikat_teks("*=", 2), 0, 0.0, b, k);
                } else {
                    tambah_token(&daftar, TOKEN_KALI, duplikat_teks("*", 1), 0, 0.0, b, k);
                }
                break;
            case '/':
                if (c2 == '/') {
                    maju_kar(&lex);
                    if (lihat_kar(&lex, 0) == '=') {
                        maju_kar(&lex);
                        tambah_token(&daftar, TOKEN_BAGI_BULAT_SAMA, duplikat_teks("//=", 3), 0, 0.0, b, k);
                    } else {
                        tambah_token(&daftar, TOKEN_BAGI_BULAT, duplikat_teks("//", 2), 0, 0.0, b, k);
                    }
                } else if (c2 == '=') {
                    maju_kar(&lex);
                    tambah_token(&daftar, TOKEN_BAGI_SAMA, duplikat_teks("/=", 2), 0, 0.0, b, k);
                } else {
                    tambah_token(&daftar, TOKEN_BAGI, duplikat_teks("/", 1), 0, 0.0, b, k);
                }
                break;
            case '%':
                if (c2 == '=') {
                    maju_kar(&lex);
                    tambah_token(&daftar, TOKEN_MODULO_SAMA, duplikat_teks("%=", 2), 0, 0.0, b, k);
                } else {
                    tambah_token(&daftar, TOKEN_MODULO, duplikat_teks("%", 1), 0, 0.0, b, k);
                }
                break;
            case '=':
                if (c2 == '=') {
                    maju_kar(&lex);
                    tambah_token(&daftar, TOKEN_SAMA_SAMA, duplikat_teks("==", 2), 0, 0.0, b, k);
                } else {
                    tambah_token(&daftar, TOKEN_SAMA_DENGAN, duplikat_teks("=", 1), 0, 0.0, b, k);
                }
                break;
            case '!':
                if (c2 == '=') {
                    maju_kar(&lex);
                    tambah_token(&daftar, TOKEN_TIDAK_SAMA, duplikat_teks("!=", 2), 0, 0.0, b, k);
                } else {
                    lapor_error_lexer(&lex, &daftar, b, k,
                                      "Karakter '!' tidak valid; gunakan kata kunci 'bukan' atau '!='.");
                }
                break;
            case '<':
                if (c2 == '=') {
                    maju_kar(&lex);
                    tambah_token(&daftar, TOKEN_KURANG_SAMA_DGN, duplikat_teks("<=", 2), 0, 0.0, b, k);
                } else {
                    tambah_token(&daftar, TOKEN_KURANG_DARI, duplikat_teks("<", 1), 0, 0.0, b, k);
                }
                break;
            case '>':
                if (c2 == '=') {
                    maju_kar(&lex);
                    tambah_token(&daftar, TOKEN_LEBIH_SAMA_DGN, duplikat_teks(">=", 2), 0, 0.0, b, k);
                } else {
                    tambah_token(&daftar, TOKEN_LEBIH_DARI, duplikat_teks(">", 1), 0, 0.0, b, k);
                }
                break;
            default: {
                char msg[96];
                snprintf(msg, sizeof(msg), "Karakter tidak dikenali: '%c' (0x%02X)", c, (unsigned char)c);
                lapor_error_lexer(&lex, &daftar, b, k, msg);
                break;
            }
        }
    }

    /* Pastikan baris terakhir ditutup dan seluruh blok indentasi diturunkan di EOF */
    if (!lex.ada_error) {
        if (!lex.awal_baris && daftar.jumlah > 0 &&
            daftar.data[daftar.jumlah - 1].tipe != TOKEN_BARIS_BARU) {
            tambah_token(&daftar, TOKEN_BARIS_BARU, duplikat_teks("\\n", 2),
                         0, 0.0, lex.baris, lex.kolom);
        }
        while (lex.top_indent > 0) {
            lex.top_indent--;
            tambah_token(&daftar, TOKEN_DEDENT, duplikat_teks("<DEDENT>", 8),
                         0, 0.0, lex.baris, lex.kolom);
        }
        tambah_token(&daftar, TOKEN_EOF, duplikat_teks("<EOF>", 5),
                     0, 0.0, lex.baris, lex.kolom);
    }

    if (sukses) {
        *sukses = !lex.ada_error;
    }
    return daftar;
}

void bebas_daftar_token(DaftarToken *daftar) {
    if (!daftar || !daftar->data) return;
    for (size_t i = 0; i < daftar->jumlah; i++) {
        free(daftar->data[i].lexeme);
    }
    free(daftar->data);
    daftar->data = NULL;
    daftar->jumlah = 0;
    daftar->kapasitas = 0;
}

const char *nama_tipe_token(TipeToken tipe) {
    switch (tipe) {
        case TOKEN_EOF:             return "EOF";
        case TOKEN_BARIS_BARU:      return "BARIS_BARU";
        case TOKEN_INDENT:          return "INDENT";
        case TOKEN_DEDENT:          return "DEDENT";
        case TOKEN_ERROR:           return "ERROR";
        case TOKEN_IDENT:           return "IDENT";
        case TOKEN_BULAT:           return "BULAT";
        case TOKEN_DESIMAL:         return "DESIMAL";
        case TOKEN_TEKS:            return "TEKS";
        case TOKEN_KOSONG:          return "KOSONG";
        case TOKEN_BENAR:           return "BENAR";
        case TOKEN_SALAH:           return "SALAH";
        case TOKEN_DAN:             return "DAN";
        case TOKEN_ATAU:            return "ATAU";
        case TOKEN_BUKAN:           return "BUKAN";
        case TOKEN_ADALAH:          return "ADALAH";
        case TOKEN_DALAM:           return "DALAM";
        case TOKEN_JIKA:            return "JIKA";
        case TOKEN_SELAIN_JIKA:     return "SELAIN_JIKA";
        case TOKEN_LAINNYA:         return "LAINNYA";
        case TOKEN_UNTUK:           return "UNTUK";
        case TOKEN_SELAMA:          return "SELAMA";
        case TOKEN_HENTI:           return "HENTI";
        case TOKEN_LANJUT:          return "LANJUT";
        case TOKEN_LEWATI:          return "LEWATI";
        case TOKEN_FUNGSI:          return "FUNGSI";
        case TOKEN_KEMBALIKAN:      return "KEMBALIKAN";
        case TOKEN_LAMBDA:          return "LAMBDA";
        case TOKEN_KELAS:           return "KELAS";
        case TOKEN_COBA:            return "COBA";
        case TOKEN_TANGKAP:         return "TANGKAP";
        case TOKEN_AKHIRNYA:        return "AKHIRNYA";
        case TOKEN_BANGKITKAN:      return "BANGKITKAN";
        case TOKEN_IMPOR:           return "IMPOR";
        case TOKEN_DARI:            return "DARI";
        case TOKEN_SEBAGAI:         return "SEBAGAI";
        case TOKEN_GLOBAL:          return "GLOBAL";
        case TOKEN_NONLOKAL:        return "NONLOKAL";
        case TOKEN_TAMBAH:          return "TAMBAH";
        case TOKEN_KURANG:          return "KURANG";
        case TOKEN_KALI:            return "KALI";
        case TOKEN_BAGI:            return "BAGI";
        case TOKEN_BAGI_BULAT:      return "BAGI_BULAT";
        case TOKEN_MODULO:          return "MODULO";
        case TOKEN_PANGKAT:         return "PANGKAT";
        case TOKEN_SAMA_DENGAN:     return "SAMA_DENGAN";
        case TOKEN_TAMBAH_SAMA:     return "TAMBAH_SAMA";
        case TOKEN_KURANG_SAMA:     return "KURANG_SAMA";
        case TOKEN_KALI_SAMA:       return "KALI_SAMA";
        case TOKEN_BAGI_SAMA:       return "BAGI_SAMA";
        case TOKEN_BAGI_BULAT_SAMA: return "BAGI_BULAT_SAMA";
        case TOKEN_MODULO_SAMA:     return "MODULO_SAMA";
        case TOKEN_PANGKAT_SAMA:    return "PANGKAT_SAMA";
        case TOKEN_SAMA_SAMA:       return "SAMA_SAMA";
        case TOKEN_TIDAK_SAMA:      return "TIDAK_SAMA";
        case TOKEN_KURANG_DARI:     return "KURANG_DARI";
        case TOKEN_LEBIH_DARI:      return "LEBIH_DARI";
        case TOKEN_KURANG_SAMA_DGN: return "KURANG_SAMA_DGN";
        case TOKEN_LEBIH_SAMA_DGN:  return "LEBIH_SAMA_DGN";
        case TOKEN_KURUNG_BUKA:     return "KURUNG_BUKA";
        case TOKEN_KURUNG_TUTUP:    return "KURUNG_TUTUP";
        case TOKEN_SIKU_BUKA:       return "SIKU_BUKA";
        case TOKEN_SIKU_TUTUP:      return "SIKU_TUTUP";
        case TOKEN_KURAWAL_BUKA:    return "KURAWAL_BUKA";
        case TOKEN_KURAWAL_TUTUP:   return "KURAWAL_TUTUP";
        case TOKEN_KOMA:            return "KOMA";
        case TOKEN_TITIK_DUA:       return "TITIK_DUA";
        case TOKEN_TITIK:           return "TITIK";
        case TOKEN_TITIK_KOMA:      return "TITIK_KOMA";
        case TOKEN_PANAH:           return "PANAH";
    }
    return "TIDAK_DIKENAL";
}
