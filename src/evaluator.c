#include "evaluator.h"
#include "lexer.h"
#include "parser.h"
#include <math.h>
#include <stdarg.h>

#define MAKS_KEDALAMAN_REKURSI 512

/* ==========================================================
 * DEKLARASI FUNGSI INTERNAL
 * ========================================================== */
static HasilEvaluasi evaluasi_ekspresi(KonteksEvaluator *eval, const NodeAST *node, Lingkungan *env);
static HasilEvaluasi eksekusi_pernyataan(KonteksEvaluator *eval, const NodeAST *node, Lingkungan *env);
static HasilEvaluasi eksekusi_blok(KonteksEvaluator *eval, const NodeAST *blok, Lingkungan *env);

static HasilEvaluasi panggil_fungsi_pengguna(KonteksEvaluator *eval, Nilai *fn,
                                             int argc, Nilai **argv, int baris);
static HasilEvaluasi instansiasi_kelas(KonteksEvaluator *eval, Nilai *kelas,
                                       int argc, Nilai **argv, int baris);
static HasilEvaluasi eksekusi_kelas(KonteksEvaluator *eval, const NodeAST *node, Lingkungan *env);
static HasilEvaluasi eksekusi_coba(KonteksEvaluator *eval, const NodeAST *node, Lingkungan *env);
static HasilEvaluasi eksekusi_bangkitkan(KonteksEvaluator *eval, const NodeAST *node, Lingkungan *env);
static HasilEvaluasi eksekusi_impor(KonteksEvaluator *eval, const NodeAST *node, Lingkungan *env);
static HasilEvaluasi eksekusi_dari_impor(KonteksEvaluator *eval, const NodeAST *node, Lingkungan *env);

/* ==========================================================
 * MANAJEMEN HASIL & PELAPORAN ERROR RUNTIME
 * ========================================================== */
static HasilEvaluasi hasil_ok(Nilai *n) {
    HasilEvaluasi h;
    h.status = STATUS_OK;
    h.nilai = n ? n : buat_kosong();
    return h;
}

static HasilEvaluasi hasil_sinyal(StatusEksekusi status, Nilai *n) {
    HasilEvaluasi h;
    h.status = status;
    h.nilai = n;
    return h;
}

static HasilEvaluasi hasil_error(void) {
    HasilEvaluasi h;
    h.status = STATUS_ERROR;
    h.nilai = NULL;
    return h;
}

static void lapor_runtime_error(KonteksEvaluator *eval, int baris, const char *tipe, const char *fmt, ...) {
    if (eval->ada_error) return;
    eval->ada_error = true;
    eval->baris_error = baris;
    snprintf(eval->tipe_error, sizeof(eval->tipe_error), "%s", tipe ? tipe : "KesalahanRuntime");

    va_list args;
    va_start(args, fmt);
    vsnprintf(eval->pesan_error, sizeof(eval->pesan_error), fmt, args);
    va_end(args);

    if (eval->kedalaman_coba == 0) {
        fprintf(stderr, "[%s] %s (Baris %d): %s\n",
                eval->tipe_error,
                eval->nama_file ? eval->nama_file : "<input>",
                baris,
                eval->pesan_error);
    }
}

/* ==========================================================
 * HELPER ARITMETIKA, PERBANDINGAN, & PENGINDEKSAN
 * ========================================================== */
static bool adalah_angka(const Nilai *n) {
    return n && (n->tipe == NILAI_BULAT || n->tipe == NILAI_DESIMAL || n->tipe == NILAI_BOOL);
}

static double ke_double(const Nilai *n) {
    if (n->tipe == NILAI_DESIMAL) return n->as.desimal;
    if (n->tipe == NILAI_BULAT)   return (double)n->as.bulat;
    if (n->tipe == NILAI_BOOL)    return n->as.boolean ? 1.0 : 0.0;
    return 0.0;
}

static long long ke_bulat(const Nilai *n) {
    if (n->tipe == NILAI_BULAT)   return n->as.bulat;
    if (n->tipe == NILAI_BOOL)    return n->as.boolean ? 1 : 0;
    if (n->tipe == NILAI_DESIMAL) return (long long)n->as.desimal;
    return 0;
}

static Nilai *operasi_biner(KonteksEvaluator *eval, TipeToken op, Nilai *kiri, Nilai *kanan, int baris) {
    /* 1. Penggabungan Teks (+) */
    if (op == TOKEN_TAMBAH && kiri->tipe == NILAI_TEKS && kanan->tipe == NILAI_TEKS) {
        size_t total = kiri->as.teks.panjang + kanan->as.teks.panjang;
        char *buf = (char *)malloc(total + 1);
        memcpy(buf, kiri->as.teks.data, kiri->as.teks.panjang);
        memcpy(buf + kiri->as.teks.panjang, kanan->as.teks.data, kanan->as.teks.panjang);
        buf[total] = '\0';
        Nilai *res = buat_teks_panjang(buf, total);
        free(buf);
        return res;
    }

    /* 2. Pengulangan Teks (*) */
    if (op == TOKEN_KALI &&
        ((kiri->tipe == NILAI_TEKS && (kanan->tipe == NILAI_BULAT || kanan->tipe == NILAI_BOOL)) ||
         ((kiri->tipe == NILAI_BULAT || kiri->tipe == NILAI_BOOL) && kanan->tipe == NILAI_TEKS))) {
        Nilai *str = (kiri->tipe == NILAI_TEKS) ? kiri : kanan;
        long long ulang = ke_bulat((kiri->tipe == NILAI_TEKS) ? kanan : kiri);
        if (ulang <= 0 || str->as.teks.panjang == 0) {
            return buat_teks("");
        }
        size_t total = str->as.teks.panjang * (size_t)ulang;
        char *buf = (char *)malloc(total + 1);
        for (long long i = 0; i < ulang; i++) {
            memcpy(buf + (size_t)i * str->as.teks.panjang, str->as.teks.data, str->as.teks.panjang);
        }
        buf[total] = '\0';
        Nilai *res = buat_teks_panjang(buf, total);
        free(buf);
        return res;
    }

    /* 3. Penggabungan Daftar (+) */
    if (op == TOKEN_TAMBAH && kiri->tipe == NILAI_DAFTAR && kanan->tipe == NILAI_DAFTAR) {
        Nilai *res = buat_daftar();
        for (size_t i = 0; i < kiri->as.daftar.jumlah; i++) {
            daftar_tambah(res, kiri->as.daftar.item[i]);
        }
        for (size_t i = 0; i < kanan->as.daftar.jumlah; i++) {
            daftar_tambah(res, kanan->as.daftar.item[i]);
        }
        return res;
    }

    /* 4. Pengulangan Daftar (*) */
    if (op == TOKEN_KALI &&
        ((kiri->tipe == NILAI_DAFTAR && (kanan->tipe == NILAI_BULAT || kanan->tipe == NILAI_BOOL)) ||
         ((kiri->tipe == NILAI_BULAT || kiri->tipe == NILAI_BOOL) && kanan->tipe == NILAI_DAFTAR))) {
        Nilai *list = (kiri->tipe == NILAI_DAFTAR) ? kiri : kanan;
        long long ulang = ke_bulat((kiri->tipe == NILAI_DAFTAR) ? kanan : kiri);
        Nilai *res = buat_daftar();
        for (long long r = 0; r < ulang; r++) {
            for (size_t i = 0; i < list->as.daftar.jumlah; i++) {
                daftar_tambah(res, list->as.daftar.item[i]);
            }
        }
        return res;
    }

    /* 5. Operasi Aritmetika Angka */
    if (!adalah_angka(kiri) || !adalah_angka(kanan)) {
        lapor_runtime_error(eval, baris, "KesalahanTipe",
                            "Operasi '%s' tidak didukung antara tipe '%s' dan '%s'.",
                            nama_tipe_token(op), nama_tipe_nilai(kiri), nama_tipe_nilai(kanan));
        return NULL;
    }

    bool pakai_desimal = (kiri->tipe == NILAI_DESIMAL || kanan->tipe == NILAI_DESIMAL);

    if (op == TOKEN_BAGI) {
        double b = ke_double(kanan);
        if (b == 0.0) {
            lapor_runtime_error(eval, baris, "KesalahanPembagianNol", "Pembagian dengan nol tidak diperbolehkan.");
            return NULL;
        }
        return buat_desimal(ke_double(kiri) / b);
    }

    if (pakai_desimal) {
        double a = ke_double(kiri);
        double b = ke_double(kanan);
        switch (op) {
            case TOKEN_TAMBAH:     return buat_desimal(a + b);
            case TOKEN_KURANG:     return buat_desimal(a - b);
            case TOKEN_KALI:       return buat_desimal(a * b);
            case TOKEN_PANGKAT:    return buat_desimal(pow(a, b));
            case TOKEN_BAGI_BULAT:
                if (b == 0.0) {
                    lapor_runtime_error(eval, baris, "KesalahanPembagianNol", "Pembagian bulat dengan nol.");
                    return NULL;
                }
                return buat_desimal(floor(a / b));
            case TOKEN_MODULO:
                if (b == 0.0) {
                    lapor_runtime_error(eval, baris, "KesalahanPembagianNol", "Modulo dengan nol.");
                    return NULL;
                }
                return buat_desimal(a - floor(a / b) * b);
            default:
                break;
        }
    } else {
        long long a = ke_bulat(kiri);
        long long b = ke_bulat(kanan);
        switch (op) {
            case TOKEN_TAMBAH: return buat_bulat(a + b);
            case TOKEN_KURANG: return buat_bulat(a - b);
            case TOKEN_KALI:   return buat_bulat(a * b);
            case TOKEN_PANGKAT:
                if (b < 0) {
                    return buat_desimal(pow((double)a, (double)b));
                }
                {
                    long long hasil = 1;
                    long long basis = a;
                    long long eks = b;
                    while (eks > 0) {
                        if (eks & 1) hasil *= basis;
                        basis *= basis;
                        eks >>= 1;
                    }
                    return buat_bulat(hasil);
                }
            case TOKEN_BAGI_BULAT: {
                if (b == 0) {
                    lapor_runtime_error(eval, baris, "KesalahanPembagianNol", "Pembagian bulat dengan nol.");
                    return NULL;
                }
                long long q = a / b;
                long long r = a % b;
                if (r != 0 && ((r < 0) != (b < 0))) q--;
                return buat_bulat(q);
            }
            case TOKEN_MODULO: {
                if (b == 0) {
                    lapor_runtime_error(eval, baris, "KesalahanPembagianNol", "Modulo dengan nol.");
                    return NULL;
                }
                long long r = a % b;
                if (r != 0 && ((r < 0) != (b < 0))) r += b;
                return buat_bulat(r);
            }
            default:
                break;
        }
    }

    lapor_runtime_error(eval, baris, "KesalahanSintaks", "Operator biner tidak dikenali.");
    return NULL;
}

static bool evaluasi_satu_perbandingan(KonteksEvaluator *eval, TipeToken op,
                                       const Nilai *kiri, const Nilai *kanan,
                                       int baris, bool *out_hasil) {
    if (op == TOKEN_SAMA_SAMA) {
        *out_hasil = nilai_sama(kiri, kanan);
        return true;
    }
    if (op == TOKEN_TIDAK_SAMA) {
        *out_hasil = !nilai_sama(kiri, kanan);
        return true;
    }
    if (op == TOKEN_ADALAH) {
        if (kiri->tipe == NILAI_KOSONG && kanan->tipe == NILAI_KOSONG) {
            *out_hasil = true;
        } else if (kiri->tipe == NILAI_BOOL && kanan->tipe == NILAI_BOOL) {
            *out_hasil = (kiri->as.boolean == kanan->as.boolean);
        } else {
            *out_hasil = (kiri == kanan);
        }
        return true;
    }
    if (op == TOKEN_DALAM) {
        if (kanan->tipe == NILAI_TEKS) {
            if (kiri->tipe != NILAI_TEKS) {
                lapor_runtime_error(eval, baris, "KesalahanTipe",
                                    "Operasi 'dalam' pada teks membutuhkan operan kiri bertipe teks.");
                return false;
            }
            *out_hasil = (strstr(kanan->as.teks.data, kiri->as.teks.data) != NULL);
            return true;
        }
        if (kanan->tipe == NILAI_DAFTAR) {
            *out_hasil = false;
            for (size_t i = 0; i < kanan->as.daftar.jumlah; i++) {
                if (nilai_sama(kiri, kanan->as.daftar.item[i])) {
                    *out_hasil = true;
                    break;
                }
            }
            return true;
        }
        if (kanan->tipe == NILAI_KAMUS) {
            *out_hasil = kamus_ada(kanan, kiri);
            return true;
        }
        lapor_runtime_error(eval, baris, "KesalahanTipe",
                            "Objek bertipe '%s' tidak dapat diiterasi untuk operator 'dalam'.",
                            nama_tipe_nilai(kanan));
        return false;
    }

    if (adalah_angka(kiri) && adalah_angka(kanan)) {
        double a = ke_double(kiri);
        double b = ke_double(kanan);
        if (op == TOKEN_KURANG_DARI)         *out_hasil = (a < b);
        else if (op == TOKEN_LEBIH_DARI)     *out_hasil = (a > b);
        else if (op == TOKEN_KURANG_SAMA_DGN) *out_hasil = (a <= b);
        else if (op == TOKEN_LEBIH_SAMA_DGN)  *out_hasil = (a >= b);
        return true;
    }

    if (kiri->tipe == NILAI_TEKS && kanan->tipe == NILAI_TEKS) {
        int cmp = strcmp(kiri->as.teks.data, kanan->as.teks.data);
        if (op == TOKEN_KURANG_DARI)         *out_hasil = (cmp < 0);
        else if (op == TOKEN_LEBIH_DARI)     *out_hasil = (cmp > 0);
        else if (op == TOKEN_KURANG_SAMA_DGN) *out_hasil = (cmp <= 0);
        else if (op == TOKEN_LEBIH_SAMA_DGN)  *out_hasil = (cmp >= 0);
        return true;
    }

    lapor_runtime_error(eval, baris, "KesalahanTipe",
                        "Tidak dapat membandingkan tipe '%s' dengan '%s'.",
                        nama_tipe_nilai(kiri), nama_tipe_nilai(kanan));
    return false;
}

static Nilai *ambil_elemen_indeks(KonteksEvaluator *eval, Nilai *objek, Nilai *indeks, int baris) {
    if (objek->tipe == NILAI_KAMUS) {
        Nilai *v = kamus_ambil(objek, indeks);
        if (!v) {
            lapor_runtime_error(eval, baris, "KesalahanKunci", "Kunci tidak ditemukan di dalam kamus.");
            return NULL;
        }
        return tambah_ref(v);
    }

    if (indeks->tipe != NILAI_BULAT && indeks->tipe != NILAI_BOOL) {
        lapor_runtime_error(eval, baris, "KesalahanTipe", "Indeks harus berupa bilangan bulat.");
        return NULL;
    }
    long long idx = ke_bulat(indeks);

    if (objek->tipe == NILAI_DAFTAR) {
        Nilai *item = daftar_ambil(objek, idx);
        if (!item) {
            lapor_runtime_error(eval, baris, "KesalahanIndeks", "Indeks daftar di luar jangkauan.");
            return NULL;
        }
        return tambah_ref(item);
    }

    if (objek->tipe == NILAI_TEKS) {
        long long len = (long long)objek->as.teks.panjang;
        if (idx < 0) idx += len;
        if (idx < 0 || idx >= len) {
            lapor_runtime_error(eval, baris, "KesalahanIndeks", "Indeks teks di luar jangkauan.");
            return NULL;
        }
        return buat_teks_panjang(&objek->as.teks.data[idx], 1);
    }

    lapor_runtime_error(eval, baris, "KesalahanTipe",
                        "Objek bertipe '%s' tidak mendukung pengindeksan.", nama_tipe_nilai(objek));
    return NULL;
}

static Nilai *ambil_irisan(KonteksEvaluator *eval, Nilai *objek,
                           Nilai *n_awal, Nilai *n_akhir, Nilai *n_langkah, int baris) {
    if (objek->tipe != NILAI_DAFTAR && objek->tipe != NILAI_TEKS) {
        lapor_runtime_error(eval, baris, "KesalahanTipe",
                            "Objek bertipe '%s' tidak mendukung operasi irisan (slicing).",
                            nama_tipe_nilai(objek));
        return NULL;
    }

    long long panjang = (objek->tipe == NILAI_DAFTAR)
                        ? (long long)objek->as.daftar.jumlah
                        : (long long)objek->as.teks.panjang;

    long long langkah = 1;
    if (n_langkah && n_langkah->tipe != NILAI_KOSONG) {
        if (n_langkah->tipe != NILAI_BULAT) {
            lapor_runtime_error(eval, baris, "KesalahanTipe", "Langkah irisan harus bilangan bulat.");
            return NULL;
        }
        langkah = n_langkah->as.bulat;
        if (langkah == 0) {
            lapor_runtime_error(eval, baris, "KesalahanNilai", "Langkah irisan tidak boleh 0.");
            return NULL;
        }
    }

    long long awal = (langkah > 0) ? 0 : (panjang - 1);
    long long akhir = (langkah > 0) ? panjang : (-panjang - 1);

    if (n_awal && n_awal->tipe != NILAI_KOSONG) {
        if (n_awal->tipe != NILAI_BULAT) {
            lapor_runtime_error(eval, baris, "KesalahanTipe", "Batas awal irisan harus bilangan bulat.");
            return NULL;
        }
        awal = n_awal->as.bulat;
        if (awal < 0) awal += panjang;
        if (langkah > 0) {
            if (awal < 0) awal = 0;
            if (awal > panjang) awal = panjang;
        } else {
            if (awal < -1) awal = -1;
            if (awal >= panjang) awal = panjang - 1;
        }
    }

    if (n_akhir && n_akhir->tipe != NILAI_KOSONG) {
        if (n_akhir->tipe != NILAI_BULAT) {
            lapor_runtime_error(eval, baris, "KesalahanTipe", "Batas akhir irisan harus bilangan bulat.");
            return NULL;
        }
        akhir = n_akhir->as.bulat;
        if (akhir < 0) akhir += panjang;
        if (langkah > 0) {
            if (akhir < 0) akhir = 0;
            if (akhir > panjang) akhir = panjang;
        } else {
            if (akhir < -1) akhir = -1;
            if (akhir >= panjang) akhir = panjang - 1;
        }
    }

    if (objek->tipe == NILAI_DAFTAR) {
        Nilai *res = buat_daftar();
        if (langkah > 0) {
            for (long long i = awal; i < akhir; i += langkah) {
                daftar_tambah(res, objek->as.daftar.item[i]);
            }
        } else {
            for (long long i = awal; i > akhir; i += langkah) {
                daftar_tambah(res, objek->as.daftar.item[i]);
            }
        }
        return res;
    } else {
        size_t kap = (size_t)(panjang > 0 ? panjang : 4) + 1;
        char *buf = (char *)malloc(kap);
        size_t pos = 0;
        if (langkah > 0) {
            for (long long i = awal; i < akhir; i += langkah) {
                buf[pos++] = objek->as.teks.data[i];
            }
        } else {
            for (long long i = awal; i > akhir; i += langkah) {
                buf[pos++] = objek->as.teks.data[i];
            }
        }
        buf[pos] = '\0';
        Nilai *res = buat_teks_panjang(buf, pos);
        free(buf);
        return res;
    }
}

static Nilai *cari_atribut_kelas(Nilai *kelas, const char *nama) {
    Nilai *kunci = buat_teks(nama);
    Nilai *curr = kelas;
    Nilai *ditemukan = NULL;

    while (curr && curr->tipe == NILAI_KELAS) {
        ditemukan = kamus_ambil(curr->as.kelas.metode, kunci);
        if (ditemukan) break;
        curr = curr->as.kelas.induk;
    }
    lepas_ref(kunci);
    return ditemukan;
}

/* ==========================================================
 * EVALUASI EKSPRESI AST
 * ========================================================== */
static HasilEvaluasi evaluasi_ekspresi(KonteksEvaluator *eval, const NodeAST *node, Lingkungan *env) {
    if (!node) return hasil_ok(buat_kosong());
    if (eval->ada_error) return hasil_error();

    switch (node->tipe) {
        case AST_KOSONG:  return hasil_ok(buat_kosong());
        case AST_BOOL:    return hasil_ok(buat_bool(node->as.boolean));
        case AST_BULAT:   return hasil_ok(buat_bulat(node->as.bulat));
        case AST_DESIMAL: return hasil_ok(buat_desimal(node->as.desimal));
        case AST_TEKS:    return hasil_ok(buat_teks(node->as.teks));

        case AST_IDENT: {
            Nilai *v = ambil_variabel(env, node->as.ident);
            if (!v) {
                lapor_runtime_error(eval, node->baris, "KesalahanNama",
                                    "Variabel '%s' belum didefinisikan.", node->as.ident);
                return hasil_error();
            }
            return hasil_ok(tambah_ref(v));
        }

        case AST_UNER: {
            HasilEvaluasi op = evaluasi_ekspresi(eval, node->as.uner.operan, env);
            if (op.status != STATUS_OK) return op;

            if (node->as.uner.op == TOKEN_BUKAN) {
                bool res = !nilai_kebenaran(op.nilai);
                lepas_ref(op.nilai);
                return hasil_ok(buat_bool(res));
            }
            if (!adalah_angka(op.nilai)) {
                lapor_runtime_error(eval, node->baris, "KesalahanTipe",
                                    "Operator uner tidak didukung untuk tipe '%s'.",
                                    nama_tipe_nilai(op.nilai));
                lepas_ref(op.nilai);
                return hasil_error();
            }
            if (node->as.uner.op == TOKEN_TAMBAH) {
                if (op.nilai->tipe == NILAI_BOOL) {
                    long long v = op.nilai->as.boolean ? 1 : 0;
                    lepas_ref(op.nilai);
                    return hasil_ok(buat_bulat(v));
                }
                return op;
            }
            if (node->as.uner.op == TOKEN_KURANG) {
                Nilai *res = (op.nilai->tipe == NILAI_DESIMAL)
                             ? buat_desimal(-op.nilai->as.desimal)
                             : buat_bulat(-ke_bulat(op.nilai));
                lepas_ref(op.nilai);
                return hasil_ok(res);
            }
            lepas_ref(op.nilai);
            return hasil_error();
        }

        case AST_BINER: {
            if (node->as.biner.op == TOKEN_DAN) {
                HasilEvaluasi kiri = evaluasi_ekspresi(eval, node->as.biner.kiri, env);
                if (kiri.status != STATUS_OK) return kiri;
                if (!nilai_kebenaran(kiri.nilai)) {
                    return kiri;
                }
                lepas_ref(kiri.nilai);
                return evaluasi_ekspresi(eval, node->as.biner.kanan, env);
            }
            if (node->as.biner.op == TOKEN_ATAU) {
                HasilEvaluasi kiri = evaluasi_ekspresi(eval, node->as.biner.kiri, env);
                if (kiri.status != STATUS_OK) return kiri;
                if (nilai_kebenaran(kiri.nilai)) {
                    return kiri;
                }
                lepas_ref(kiri.nilai);
                return evaluasi_ekspresi(eval, node->as.biner.kanan, env);
            }

            HasilEvaluasi kiri = evaluasi_ekspresi(eval, node->as.biner.kiri, env);
            if (kiri.status != STATUS_OK) return kiri;

            HasilEvaluasi kanan = evaluasi_ekspresi(eval, node->as.biner.kanan, env);
            if (kanan.status != STATUS_OK) {
                lepas_ref(kiri.nilai);
                return kanan;
            }

            Nilai *res = operasi_biner(eval, node->as.biner.op, kiri.nilai, kanan.nilai, node->baris);
            lepas_ref(kiri.nilai);
            lepas_ref(kanan.nilai);
            return res ? hasil_ok(res) : hasil_error();
        }

        case AST_BANDING: {
            HasilEvaluasi kiri = evaluasi_ekspresi(eval, node->as.banding.operan[0], env);
            if (kiri.status != STATUS_OK) return kiri;

            bool semua_benar = true;
            for (size_t i = 0; i < node->as.banding.jumlah_op; i++) {
                HasilEvaluasi kanan = evaluasi_ekspresi(eval, node->as.banding.operan[i + 1], env);
                if (kanan.status != STATUS_OK) {
                    lepas_ref(kiri.nilai);
                    return kanan;
                }
                bool cocok = false;
                if (!evaluasi_satu_perbandingan(eval, node->as.banding.op[i],
                                                kiri.nilai, kanan.nilai, node->baris, &cocok)) {
                    lepas_ref(kiri.nilai);
                    lepas_ref(kanan.nilai);
                    return hasil_error();
                }
                lepas_ref(kiri.nilai);
                if (!cocok) {
                    lepas_ref(kanan.nilai);
                    semua_benar = false;
                    break;
                }
                kiri = kanan;
            }
            if (semua_benar) {
                lepas_ref(kiri.nilai);
            }
            return hasil_ok(buat_bool(semua_benar));
        }

        case AST_KONDISIONAL: {
            HasilEvaluasi kond = evaluasi_ekspresi(eval, node->as.kondisional.kondisi, env);
            if (kond.status != STATUS_OK) return kond;
            bool benar = nilai_kebenaran(kond.nilai);
            lepas_ref(kond.nilai);
            return evaluasi_ekspresi(eval,
                                     benar ? node->as.kondisional.benar : node->as.kondisional.salah,
                                     env);
        }

        case AST_DAFTAR:
        case AST_TUPEL: {
            Nilai *list = buat_daftar();
            for (size_t i = 0; i < node->as.koleksi.jumlah; i++) {
                HasilEvaluasi el = evaluasi_ekspresi(eval, node->as.koleksi.elemen[i], env);
                if (el.status != STATUS_OK) {
                    lepas_ref(list);
                    return el;
                }
                daftar_tambah(list, el.nilai);
                lepas_ref(el.nilai);
            }
            return hasil_ok(list);
        }

        case AST_KAMUS: {
            Nilai *dict = buat_kamus();
            for (size_t i = 0; i < node->as.kamus.jumlah; i++) {
                HasilEvaluasi k = evaluasi_ekspresi(eval, node->as.kamus.kunci[i], env);
                if (k.status != STATUS_OK) {
                    lepas_ref(dict);
                    return k;
                }
                HasilEvaluasi v = evaluasi_ekspresi(eval, node->as.kamus.nilai[i], env);
                if (v.status != STATUS_OK) {
                    lepas_ref(k.nilai);
                    lepas_ref(dict);
                    return v;
                }
                kamus_setel(dict, k.nilai, v.nilai);
                lepas_ref(k.nilai);
                lepas_ref(v.nilai);
            }
            return hasil_ok(dict);
        }

        case AST_INDEKS: {
            HasilEvaluasi obj = evaluasi_ekspresi(eval, node->as.indeks.objek, env);
            if (obj.status != STATUS_OK) return obj;
            HasilEvaluasi idx = evaluasi_ekspresi(eval, node->as.indeks.indeks, env);
            if (idx.status != STATUS_OK) {
                lepas_ref(obj.nilai);
                return idx;
            }
            Nilai *res = ambil_elemen_indeks(eval, obj.nilai, idx.nilai, node->baris);
            lepas_ref(obj.nilai);
            lepas_ref(idx.nilai);
            return res ? hasil_ok(res) : hasil_error();
        }

        case AST_IRISAN: {
            HasilEvaluasi obj = evaluasi_ekspresi(eval, node->as.irisan.objek, env);
            if (obj.status != STATUS_OK) return obj;

            HasilEvaluasi h_awal = node->as.irisan.awal
                                   ? evaluasi_ekspresi(eval, node->as.irisan.awal, env)
                                   : hasil_ok(buat_kosong());
            if (h_awal.status != STATUS_OK) { lepas_ref(obj.nilai); return h_awal; }

            HasilEvaluasi h_akhir = node->as.irisan.akhir
                                    ? evaluasi_ekspresi(eval, node->as.irisan.akhir, env)
                                    : hasil_ok(buat_kosong());
            if (h_akhir.status != STATUS_OK) {
                lepas_ref(obj.nilai); lepas_ref(h_awal.nilai); return h_akhir;
            }

            HasilEvaluasi h_langkah = node->as.irisan.langkah
                                      ? evaluasi_ekspresi(eval, node->as.irisan.langkah, env)
                                      : hasil_ok(buat_kosong());
            if (h_langkah.status != STATUS_OK) {
                lepas_ref(obj.nilai); lepas_ref(h_awal.nilai); lepas_ref(h_akhir.nilai);
                return h_langkah;
            }

            Nilai *res = ambil_irisan(eval, obj.nilai, h_awal.nilai, h_akhir.nilai, h_langkah.nilai, node->baris);
            lepas_ref(obj.nilai);
            lepas_ref(h_awal.nilai);
            lepas_ref(h_akhir.nilai);
            lepas_ref(h_langkah.nilai);
            return res ? hasil_ok(res) : hasil_error();
        }

        case AST_ATRIBUT: {
            HasilEvaluasi obj = evaluasi_ekspresi(eval, node->as.atribut.objek, env);
            if (obj.status != STATUS_OK) return obj;

            Nilai *res = NULL;
            if (obj.nilai->tipe == NILAI_INSTANS) {
                Nilai *kunci = buat_teks(node->as.atribut.nama);
                Nilai *atr = kamus_ambil(obj.nilai->as.instans.atribut, kunci);
                lepas_ref(kunci);
                if (atr) {
                    res = tambah_ref(atr);
                } else {
                    Nilai *met = cari_atribut_kelas(obj.nilai->as.instans.kelas, node->as.atribut.nama);
                    if (met) res = tambah_ref(met);
                }
            } else if (obj.nilai->tipe == NILAI_KELAS) {
                Nilai *met = cari_atribut_kelas(obj.nilai, node->as.atribut.nama);
                if (met) res = tambah_ref(met);
            } else if (obj.nilai->tipe == NILAI_KAMUS) {
                Nilai *kunci = buat_teks(node->as.atribut.nama);
                Nilai *atr = kamus_ambil(obj.nilai, kunci);
                lepas_ref(kunci);
                if (atr) res = tambah_ref(atr);
            }

            if (!res) {
                lapor_runtime_error(eval, node->baris, "KesalahanAtribut",
                                    "Objek '%s' tidak memiliki atribut '%s'.",
                                    nama_tipe_nilai(obj.nilai), node->as.atribut.nama);
                lepas_ref(obj.nilai);
                return hasil_error();
            }
            lepas_ref(obj.nilai);
            return hasil_ok(res);
        }

        case AST_LAMBDA: {
            Nilai *fn = buat_fungsi("<lambda>", node->as.fungsi.parameter,
                                    node->as.fungsi.nilai_default,
                                    node->as.fungsi.jumlah_param,
                                    node->as.fungsi.badan, env);
            return hasil_ok(fn);
        }

        case AST_PANGGIL: {
            int argc = (int)node->as.panggil.jumlah_arg;
            Nilai **argv = argc > 0 ? (Nilai **)calloc((size_t)argc, sizeof(Nilai *)) : NULL;
            for (int i = 0; i < argc; i++) {
                HasilEvaluasi arg = evaluasi_ekspresi(eval, node->as.panggil.argumen[i], env);
                if (arg.status != STATUS_OK) {
                    for (int j = 0; j < i; j++) lepas_ref(argv[j]);
                    free(argv);
                    return arg;
                }
                argv[i] = arg.nilai;
            }

            if (node->as.panggil.fungsi->tipe == AST_ATRIBUT) {
                const NodeAST *attr_node = node->as.panggil.fungsi;
                HasilEvaluasi obj = evaluasi_ekspresi(eval, attr_node->as.atribut.objek, env);
                if (obj.status != STATUS_OK) {
                    for (int i = 0; i < argc; i++) lepas_ref(argv[i]);
                    free(argv);
                    return obj;
                }

                /* 1. Metode bawaan (daftar, teks, kamus) */
                bool ditemukan = false;
                bersihkan_error_bawaan();
                Nilai *res_met = panggil_metode_bawaan(obj.nilai, attr_node->as.atribut.nama,
                                                       argc, argv, env, &ditemukan);
                if (ditemukan) {
                    lepas_ref(obj.nilai);
                    for (int i = 0; i < argc; i++) lepas_ref(argv[i]);
                    free(argv);
                    const char *err = ambil_error_bawaan();
                    if (err) {
                        lapor_runtime_error(eval, node->baris, "KesalahanMetode", "%s", err);
                        return hasil_error();
                    }
                    return hasil_ok(res_met);
                }

                /* 2. Metode pada instans kelas (ikat 'diri' sebagai argumen pertama) */
                if (obj.nilai->tipe == NILAI_INSTANS) {
                    Nilai *met = cari_atribut_kelas(obj.nilai->as.instans.kelas, attr_node->as.atribut.nama);
                    if (met && met->tipe == NILAI_FUNGSI) {
                        Nilai **argv_diri = (Nilai **)malloc((size_t)(argc + 1) * sizeof(Nilai *));
                        argv_diri[0] = tambah_ref(obj.nilai);
                        for (int i = 0; i < argc; i++) argv_diri[i + 1] = argv[i];
                        free(argv);
                        lepas_ref(obj.nilai);

                        HasilEvaluasi h = panggil_fungsi_pengguna(eval, met, argc + 1, argv_diri, node->baris);
                        for (int i = 0; i < argc + 1; i++) lepas_ref(argv_diri[i]);
                        free(argv_diri);
                        return h;
                    }
                }

                /* 3. Callable pada atribut instans, kelas, atau modul */
                Nilai *kunci = buat_teks(attr_node->as.atribut.nama);
                Nilai *callable = NULL;
                if (obj.nilai->tipe == NILAI_INSTANS) {
                    callable = kamus_ambil(obj.nilai->as.instans.atribut, kunci);
                } else if (obj.nilai->tipe == NILAI_KAMUS) {
                    callable = kamus_ambil(obj.nilai, kunci);
                } else if (obj.nilai->tipe == NILAI_KELAS) {
                    callable = cari_atribut_kelas(obj.nilai, attr_node->as.atribut.nama);
                }
                lepas_ref(kunci);

                if (callable) {
                    tambah_ref(callable);
                    lepas_ref(obj.nilai);
                    HasilEvaluasi h;
                    if (callable->tipe == NILAI_FUNGSI_BAWAAN) {
                        bersihkan_error_bawaan();
                        Nilai *r = callable->as.bawaan.ptr(argc, argv, env);
                        const char *err = ambil_error_bawaan();
                        if (err) {
                            lapor_runtime_error(eval, node->baris, "KesalahanPanggilan", "%s", err);
                            h = hasil_error();
                        } else {
                            h = hasil_ok(r);
                        }
                    } else if (callable->tipe == NILAI_FUNGSI) {
                        h = panggil_fungsi_pengguna(eval, callable, argc, argv, node->baris);
                    } else if (callable->tipe == NILAI_KELAS) {
                        h = instansiasi_kelas(eval, callable, argc, argv, node->baris);
                    } else {
                        lapor_runtime_error(eval, node->baris, "KesalahanTipe",
                                            "Atribut '%s' tidak dapat dipanggil.", attr_node->as.atribut.nama);
                        h = hasil_error();
                    }
                    lepas_ref(callable);
                    for (int i = 0; i < argc; i++) lepas_ref(argv[i]);
                    free(argv);
                    return h;
                }

                lapor_runtime_error(eval, node->baris, "KesalahanAtribut",
                                    "Objek '%s' tidak memiliki metode '%s'.",
                                    nama_tipe_nilai(obj.nilai), attr_node->as.atribut.nama);
                lepas_ref(obj.nilai);
                for (int i = 0; i < argc; i++) lepas_ref(argv[i]);
                free(argv);
                return hasil_error();
            }

            /* Pemanggilan fungsi / kelas biasa */
            HasilEvaluasi target = evaluasi_ekspresi(eval, node->as.panggil.fungsi, env);
            if (target.status != STATUS_OK) {
                for (int i = 0; i < argc; i++) lepas_ref(argv[i]);
                free(argv);
                return target;
            }

            HasilEvaluasi h;
            if (target.nilai->tipe == NILAI_FUNGSI_BAWAAN) {
                bersihkan_error_bawaan();
                Nilai *res = target.nilai->as.bawaan.ptr(argc, argv, env);
                const char *err = ambil_error_bawaan();
                if (err) {
                    lapor_runtime_error(eval, node->baris, "KesalahanPanggilan", "%s", err);
                    h = hasil_error();
                } else {
                    h = hasil_ok(res);
                }
            } else if (target.nilai->tipe == NILAI_FUNGSI) {
                h = panggil_fungsi_pengguna(eval, target.nilai, argc, argv, node->baris);
            } else if (target.nilai->tipe == NILAI_KELAS) {
                h = instansiasi_kelas(eval, target.nilai, argc, argv, node->baris);
            } else {
                lapor_runtime_error(eval, node->baris, "KesalahanTipe",
                                    "Objek bertipe '%s' tidak dapat dipanggil sebagai fungsi.",
                                    nama_tipe_nilai(target.nilai));
                h = hasil_error();
            }

            lepas_ref(target.nilai);
            for (int i = 0; i < argc; i++) lepas_ref(argv[i]);
            free(argv);
            return h;
        }

        default:
            lapor_runtime_error(eval, node->baris, "KesalahanInternal", "Node ekspresi AST tidak dikenal.");
            return hasil_error();
    }
}

/* ==========================================================
 * PENETAPAN VARIABEL & PEMBONGKARAN TUPEL / DAFTAR
 * ========================================================== */
static bool tetapkan_ke_target(KonteksEvaluator *eval, const NodeAST *target,
                               Nilai *nilai, Lingkungan *env) {
    if (target->tipe == AST_IDENT) {
        char *err = NULL;
        if (!tetapkan_variabel(env, target->as.ident, nilai, &err)) {
            lapor_runtime_error(eval, target->baris, "KesalahanLingkup", "%s",
                                err ? err : "Gagal menetapkan variabel.");
            free(err);
            return false;
        }
        return true;
    }

    if (target->tipe == AST_INDEKS) {
        HasilEvaluasi obj = evaluasi_ekspresi(eval, target->as.indeks.objek, env);
        if (obj.status != STATUS_OK) return false;
        HasilEvaluasi idx = evaluasi_ekspresi(eval, target->as.indeks.indeks, env);
        if (idx.status != STATUS_OK) {
            lepas_ref(obj.nilai);
            return false;
        }

        bool ok = false;
        if (obj.nilai->tipe == NILAI_DAFTAR) {
            if (idx.nilai->tipe != NILAI_BULAT) {
                lapor_runtime_error(eval, target->baris, "KesalahanTipe", "Indeks daftar harus bilangan bulat.");
            } else if (!daftar_setel(obj.nilai, idx.nilai->as.bulat, nilai)) {
                lapor_runtime_error(eval, target->baris, "KesalahanIndeks", "Indeks penetapan daftar di luar jangkauan.");
            } else {
                ok = true;
            }
        } else if (obj.nilai->tipe == NILAI_KAMUS) {
            kamus_setel(obj.nilai, idx.nilai, nilai);
            ok = true;
        } else {
            lapor_runtime_error(eval, target->baris, "KesalahanTipe",
                                "Objek bertipe '%s' tidak mendukung penetapan indeks.",
                                nama_tipe_nilai(obj.nilai));
        }

        lepas_ref(obj.nilai);
        lepas_ref(idx.nilai);
        return ok;
    }

    if (target->tipe == AST_ATRIBUT) {
        HasilEvaluasi obj = evaluasi_ekspresi(eval, target->as.atribut.objek, env);
        if (obj.status != STATUS_OK) return false;

        if (obj.nilai->tipe != NILAI_INSTANS && obj.nilai->tipe != NILAI_KELAS) {
            lapor_runtime_error(eval, target->baris, "KesalahanTipe",
                                "Tidak dapat menyetel atribut pada tipe '%s'.",
                                nama_tipe_nilai(obj.nilai));
            lepas_ref(obj.nilai);
            return false;
        }

        Nilai *kunci = buat_teks(target->as.atribut.nama);
        if (obj.nilai->tipe == NILAI_INSTANS) {
            kamus_setel(obj.nilai->as.instans.atribut, kunci, nilai);
        } else {
            kamus_setel(obj.nilai->as.kelas.metode, kunci, nilai);
        }
        lepas_ref(kunci);
        lepas_ref(obj.nilai);
        return true;
    }

    if (target->tipe == AST_TUPEL || target->tipe == AST_DAFTAR) {
        size_t butuh = target->as.koleksi.jumlah;
        if (nilai->tipe == NILAI_DAFTAR) {
            if (nilai->as.daftar.jumlah != butuh) {
                lapor_runtime_error(eval, target->baris, "KesalahanNilai",
                                    "Jumlah nilai pembongkaran tidak cocok (butuh %zu, tersedia %zu).",
                                    butuh, nilai->as.daftar.jumlah);
                return false;
            }
            for (size_t i = 0; i < butuh; i++) {
                if (!tetapkan_ke_target(eval, target->as.koleksi.elemen[i],
                                        nilai->as.daftar.item[i], env)) {
                    return false;
                }
            }
            return true;
        }
        if (nilai->tipe == NILAI_TEKS) {
            if (nilai->as.teks.panjang != butuh) {
                lapor_runtime_error(eval, target->baris, "KesalahanNilai",
                                    "Panjang teks pembongkaran tidak cocok (butuh %zu, tersedia %zu).",
                                    butuh, nilai->as.teks.panjang);
                return false;
            }
            for (size_t i = 0; i < butuh; i++) {
                Nilai *ch = buat_teks_panjang(&nilai->as.teks.data[i], 1);
                bool ok = tetapkan_ke_target(eval, target->as.koleksi.elemen[i], ch, env);
                lepas_ref(ch);
                if (!ok) return false;
            }
            return true;
        }
        lapor_runtime_error(eval, target->baris, "KesalahanTipe",
                            "Objek bertipe '%s' tidak dapat dibongkar.", nama_tipe_nilai(nilai));
        return false;
    }

    return false;
}

static TipeToken op_gabung_ke_biner(TipeToken op) {
    switch (op) {
        case TOKEN_TAMBAH_SAMA:     return TOKEN_TAMBAH;
        case TOKEN_KURANG_SAMA:     return TOKEN_KURANG;
        case TOKEN_KALI_SAMA:       return TOKEN_KALI;
        case TOKEN_BAGI_SAMA:       return TOKEN_BAGI;
        case TOKEN_BAGI_BULAT_SAMA: return TOKEN_BAGI_BULAT;
        case TOKEN_MODULO_SAMA:     return TOKEN_MODULO;
        case TOKEN_PANGKAT_SAMA:    return TOKEN_PANGKAT;
        default:                    return TOKEN_TAMBAH;
    }
}

/* ==========================================================
 * EKSEKUSI PERNYATAAN & KONTROL ALUR
 * ========================================================== */
static HasilEvaluasi eksekusi_blok(KonteksEvaluator *eval, const NodeAST *blok, Lingkungan *env) {
    if (!blok || blok->tipe != AST_BLOK) return hasil_ok(buat_kosong());

    for (size_t i = 0; i < blok->as.blok.jumlah; i++) {
        HasilEvaluasi h = eksekusi_pernyataan(eval, blok->as.blok.pernyataan[i], env);
        if (h.status != STATUS_OK) {
            return h;
        }
        lepas_ref(h.nilai);
    }
    return hasil_ok(buat_kosong());
}

static HasilEvaluasi eksekusi_pernyataan(KonteksEvaluator *eval, const NodeAST *node, Lingkungan *env) {
    if (!node) return hasil_ok(buat_kosong());
    if (eval->ada_error) return hasil_error();

    switch (node->tipe) {
        case AST_BLOK:
            return eksekusi_blok(eval, node, env);

        case AST_EKSPRESI_STMT:
            return evaluasi_ekspresi(eval, node->as.ekspresi_stmt.ekspresi, env);

        case AST_LEWATI:
            return hasil_ok(buat_kosong());

        case AST_HENTI:
            return hasil_sinyal(STATUS_HENTI, NULL);

        case AST_LANJUT:
            return hasil_sinyal(STATUS_LANJUT, NULL);

        case AST_KEMBALIKAN: {
            if (!node->as.kembalikan.nilai) {
                return hasil_sinyal(STATUS_KEMBALI, buat_kosong());
            }
            HasilEvaluasi val = evaluasi_ekspresi(eval, node->as.kembalikan.nilai, env);
            if (val.status != STATUS_OK) return val;
            return hasil_sinyal(STATUS_KEMBALI, val.nilai);
        }

        case AST_TETAPKAN: {
            HasilEvaluasi val = evaluasi_ekspresi(eval, node->as.tetapkan.nilai, env);
            if (val.status != STATUS_OK) return val;

            for (size_t i = 0; i < node->as.tetapkan.jumlah_target; i++) {
                if (!tetapkan_ke_target(eval, node->as.tetapkan.target[i], val.nilai, env)) {
                    lepas_ref(val.nilai);
                    return hasil_error();
                }
            }
            lepas_ref(val.nilai);
            return hasil_ok(buat_kosong());
        }

        case AST_TETAPKAN_GABUNG: {
            HasilEvaluasi lama = evaluasi_ekspresi(eval, node->as.tetapkan_gabung.target, env);
            if (lama.status != STATUS_OK) return lama;

            HasilEvaluasi kanan = evaluasi_ekspresi(eval, node->as.tetapkan_gabung.nilai, env);
            if (kanan.status != STATUS_OK) {
                lepas_ref(lama.nilai);
                return kanan;
            }

            TipeToken op_bin = op_gabung_ke_biner(node->as.tetapkan_gabung.op);
            Nilai *baru = operasi_biner(eval, op_bin, lama.nilai, kanan.nilai, node->baris);
            lepas_ref(lama.nilai);
            lepas_ref(kanan.nilai);
            if (!baru) return hasil_error();

            bool ok = tetapkan_ke_target(eval, node->as.tetapkan_gabung.target, baru, env);
            lepas_ref(baru);
            return ok ? hasil_ok(buat_kosong()) : hasil_error();
        }

        case AST_JIKA: {
            for (size_t i = 0; i < node->as.jika.jumlah_cabang; i++) {
                HasilEvaluasi kond = evaluasi_ekspresi(eval, node->as.jika.kondisi[i], env);
                if (kond.status != STATUS_OK) return kond;
                bool benar = nilai_kebenaran(kond.nilai);
                lepas_ref(kond.nilai);
                if (benar) {
                    return eksekusi_blok(eval, node->as.jika.blok[i], env);
                }
            }
            if (node->as.jika.blok_lainnya) {
                return eksekusi_blok(eval, node->as.jika.blok_lainnya, env);
            }
            return hasil_ok(buat_kosong());
        }

        case AST_SELAMA: {
            bool dihentikan = false;
            while (!eval->ada_error) {
                HasilEvaluasi kond = evaluasi_ekspresi(eval, node->as.selama.kondisi, env);
                if (kond.status != STATUS_OK) return kond;
                bool lanjut = nilai_kebenaran(kond.nilai);
                lepas_ref(kond.nilai);
                if (!lanjut) break;

                HasilEvaluasi badan = eksekusi_blok(eval, node->as.selama.blok, env);
                if (badan.status == STATUS_HENTI) {
                    dihentikan = true;
                    break;
                }
                if (badan.status == STATUS_LANJUT) {
                    continue;
                }
                if (badan.status != STATUS_OK) {
                    return badan;
                }
                lepas_ref(badan.nilai);
            }
            if (!dihentikan && node->as.selama.blok_lainnya) {
                return eksekusi_blok(eval, node->as.selama.blok_lainnya, env);
            }
            return hasil_ok(buat_kosong());
        }

        case AST_UNTUK: {
            HasilEvaluasi iter = evaluasi_ekspresi(eval, node->as.untuk.iterabel, env);
            if (iter.status != STATUS_OK) return iter;

            Nilai *daftar_item = NULL;
            if (iter.nilai->tipe == NILAI_DAFTAR) {
                daftar_item = iter.nilai;
            } else if (iter.nilai->tipe == NILAI_TEKS) {
                daftar_item = buat_daftar();
                for (size_t i = 0; i < iter.nilai->as.teks.panjang; i++) {
                    Nilai *ch = buat_teks_panjang(&iter.nilai->as.teks.data[i], 1);
                    daftar_tambah(daftar_item, ch);
                    lepas_ref(ch);
                }
                lepas_ref(iter.nilai);
            } else if (iter.nilai->tipe == NILAI_KAMUS) {
                daftar_item = buat_daftar();
                for (size_t i = 0; i < iter.nilai->as.kamus.kapasitas; i++) {
                    EntriKamus *e = &iter.nilai->as.kamus.entri[i];
                    if (e->terisi && !e->dihapus) {
                        daftar_tambah(daftar_item, e->kunci);
                    }
                }
                lepas_ref(iter.nilai);
            } else {
                lapor_runtime_error(eval, node->baris, "KesalahanTipe",
                                    "Objek bertipe '%s' tidak dapat diiterasi oleh 'untuk'.",
                                    nama_tipe_nilai(iter.nilai));
                lepas_ref(iter.nilai);
                return hasil_error();
            }

            bool dihentikan = false;
            for (size_t i = 0; i < daftar_item->as.daftar.jumlah; i++) {
                char *err = NULL;
                if (!tetapkan_variabel(env, node->as.untuk.variabel,
                                       daftar_item->as.daftar.item[i], &err)) {
                    lapor_runtime_error(eval, node->baris, "KesalahanLingkup", "%s",
                                        err ? err : "Gagal menetapkan variabel iterasi.");
                    free(err);
                    lepas_ref(daftar_item);
                    return hasil_error();
                }

                HasilEvaluasi badan = eksekusi_blok(eval, node->as.untuk.blok, env);
                if (badan.status == STATUS_HENTI) {
                    dihentikan = true;
                    break;
                }
                if (badan.status == STATUS_LANJUT) {
                    continue;
                }
                if (badan.status != STATUS_OK) {
                    lepas_ref(daftar_item);
                    return badan;
                }
                lepas_ref(badan.nilai);
            }

            lepas_ref(daftar_item);

            if (!dihentikan && node->as.untuk.blok_lainnya) {
                return eksekusi_blok(eval, node->as.untuk.blok_lainnya, env);
            }
            return hasil_ok(buat_kosong());
        }

        case AST_GLOBAL: {
            for (size_t i = 0; i < node->as.lingkup.jumlah; i++) {
                char *err = NULL;
                if (!tandai_global(env, node->as.lingkup.nama[i], &err)) {
                    lapor_runtime_error(eval, node->baris, "KesalahanLingkup", "%s", err);
                    free(err);
                    return hasil_error();
                }
            }
            return hasil_ok(buat_kosong());
        }

        case AST_NONLOKAL: {
            for (size_t i = 0; i < node->as.lingkup.jumlah; i++) {
                char *err = NULL;
                if (!tandai_nonlokal(env, node->as.lingkup.nama[i], &err)) {
                    lapor_runtime_error(eval, node->baris, "KesalahanLingkup", "%s", err);
                    free(err);
                    return hasil_error();
                }
            }
            return hasil_ok(buat_kosong());
        }

        case AST_FUNGSI: {
            Nilai *fn = buat_fungsi(node->as.fungsi.nama,
                                    node->as.fungsi.parameter,
                                    node->as.fungsi.nilai_default,
                                    node->as.fungsi.jumlah_param,
                                    node->as.fungsi.badan,
                                    env);
            char *err = NULL;
            bool ok = tetapkan_variabel(env, node->as.fungsi.nama, fn, &err);
            lepas_ref(fn);
            if (!ok) {
                lapor_runtime_error(eval, node->baris, "KesalahanLingkup", "%s",
                                    err ? err : "Gagal mendaftarkan fungsi.");
                free(err);
                return hasil_error();
            }
            return hasil_ok(buat_kosong());
        }

        case AST_KELAS:       return eksekusi_kelas(eval, node, env);
        case AST_COBA:        return eksekusi_coba(eval, node, env);
        case AST_BANGKITKAN:  return eksekusi_bangkitkan(eval, node, env);
        case AST_IMPOR:       return eksekusi_impor(eval, node, env);
        case AST_DARI_IMPOR:  return eksekusi_dari_impor(eval, node, env);

        default:
            lapor_runtime_error(eval, node->baris, "KesalahanInternal", "Node pernyataan AST tidak dikenal.");
            return hasil_error();
    }
}

/* ==========================================================
 * EKSEKUSI FUNGSI PENGGUNA & CLOSURE
 * ========================================================== */
static HasilEvaluasi panggil_fungsi_pengguna(KonteksEvaluator *eval, Nilai *fn,
                                             int argc, Nilai **argv, int baris) {
    if (eval->kedalaman_panggilan >= MAKS_KEDALAMAN_REKURSI) {
        lapor_runtime_error(eval, baris, "KesalahanRekursi",
                            "Kedalaman panggilan rekursif melebihi batas maksimum (%d).",
                            MAKS_KEDALAMAN_REKURSI);
        return hasil_error();
    }

    size_t max_arg = fn->as.fungsi.jumlah_param;
    size_t min_arg = 0;
    for (size_t i = 0; i < max_arg; i++) {
        if (fn->as.fungsi.nilai_default[i] == NULL) {
            min_arg++;
        }
    }

    if ((size_t)argc < min_arg || (size_t)argc > max_arg) {
        if (min_arg == max_arg) {
            lapor_runtime_error(eval, baris, "KesalahanArgumen",
                                "Fungsi '%s' membutuhkan tepat %zu argumen (diberikan %d).",
                                fn->as.fungsi.nama, max_arg, argc);
        } else {
            lapor_runtime_error(eval, baris, "KesalahanArgumen",
                                "Fungsi '%s' membutuhkan %zu sampai %zu argumen (diberikan %d).",
                                fn->as.fungsi.nama, min_arg, max_arg, argc);
        }
        return hasil_error();
    }

    Lingkungan *lokal = buat_lingkungan(fn->as.fungsi.closure);

    /* Ikat argumen posisional yang diberikan pemanggil */
    for (int i = 0; i < argc; i++) {
        tetapkan_variabel_lokal(lokal, fn->as.fungsi.parameter[i], argv[i]);
    }

    /* Evaluasi nilai bawaan (default parameter) untuk parameter yang tidak diisi */
    for (size_t i = (size_t)argc; i < max_arg; i++) {
        HasilEvaluasi def_val = evaluasi_ekspresi(eval, fn->as.fungsi.nilai_default[i],
                                                  fn->as.fungsi.closure);
        if (def_val.status != STATUS_OK) {
            lepas_ref_lingkungan(lokal);
            return def_val;
        }
        tetapkan_variabel_lokal(lokal, fn->as.fungsi.parameter[i], def_val.nilai);
        lepas_ref(def_val.nilai);
    }

    eval->kedalaman_panggilan++;
    HasilEvaluasi h;
    if (fn->as.fungsi.badan && fn->as.fungsi.badan->tipe == AST_BLOK) {
        h = eksekusi_blok(eval, fn->as.fungsi.badan, lokal);
    } else {
        /* Ekspresi lambda mengembalikan hasil evaluasinya secara langsung */
        h = evaluasi_ekspresi(eval, fn->as.fungsi.badan, lokal);
    }
    eval->kedalaman_panggilan--;

    lepas_ref_lingkungan(lokal);

    if (h.status == STATUS_KEMBALI) {
        return hasil_ok(h.nilai);
    }
    return h;
}

/* ==========================================================
 * PEMROGRAMAN BERORIENTASI OBJEK (KELAS & INSTANSIASI)
 * ========================================================== */
static HasilEvaluasi eksekusi_kelas(KonteksEvaluator *eval, const NodeAST *node, Lingkungan *env) {
    Nilai *induk = NULL;
    if (node->as.kelas.induk != NULL) {
        HasilEvaluasi h_induk = evaluasi_ekspresi(eval, node->as.kelas.induk, env);
        if (h_induk.status != STATUS_OK) return h_induk;

        if (h_induk.nilai->tipe != NILAI_KELAS) {
            lapor_runtime_error(eval, node->baris, "KesalahanTipe",
                                "Kelas induk harus berupa objek kelas (ditemukan '%s').",
                                nama_tipe_nilai(h_induk.nilai));
            lepas_ref(h_induk.nilai);
            return hasil_error();
        }
        induk = h_induk.nilai;
    }

    Nilai *kls = buat_kelas(node->as.kelas.nama, induk);
    lepas_ref(induk);

    /* Eksekusi badan kelas di ruang lingkup sementara untuk mengumpulkan metode & atribut */
    Lingkungan *env_kelas = buat_lingkungan(env);
    HasilEvaluasi h_blok = eksekusi_blok(eval, node->as.kelas.blok, env_kelas);
    if (h_blok.status != STATUS_OK) {
        lepas_ref_lingkungan(env_kelas);
        lepas_ref(kls);
        return h_blok;
    }
    lepas_ref(h_blok.nilai);

    for (size_t i = 0; i < env_kelas->kapasitas; i++) {
        EntriSimbol *e = &env_kelas->entri[i];
        if (e->terisi && !e->dihapus && !e->adalah_global && !e->adalah_nonlokal && e->nilai != NULL) {
            Nilai *kunci = buat_teks(e->nama);
            kamus_setel(kls->as.kelas.metode, kunci, e->nilai);
            lepas_ref(kunci);
        }
    }
    lepas_ref_lingkungan(env_kelas);

    char *err = NULL;
    bool ok = tetapkan_variabel(env, node->as.kelas.nama, kls, &err);
    lepas_ref(kls);
    if (!ok) {
        lapor_runtime_error(eval, node->baris, "KesalahanLingkup", "%s",
                            err ? err : "Gagal mendaftarkan kelas.");
        free(err);
        return hasil_error();
    }

    return hasil_ok(buat_kosong());
}

static HasilEvaluasi instansiasi_kelas(KonteksEvaluator *eval, Nilai *kelas,
                                       int argc, Nilai **argv, int baris) {
    Nilai *inst = buat_instans(kelas);
    Nilai *init_fn = cari_atribut_kelas(kelas, "__inisialisasi__");

    if (init_fn && init_fn->tipe == NILAI_FUNGSI) {
        Nilai **argv_init = (Nilai **)malloc((size_t)(argc + 1) * sizeof(Nilai *));
        argv_init[0] = tambah_ref(inst);
        for (int i = 0; i < argc; i++) {
            argv_init[i + 1] = argv[i];
        }

        HasilEvaluasi h = panggil_fungsi_pengguna(eval, init_fn, argc + 1, argv_init, baris);
        lepas_ref(argv_init[0]);
        free(argv_init);

        if (h.status != STATUS_OK) {
            lepas_ref(inst);
            return h;
        }
        lepas_ref(h.nilai);
    } else if (argc > 0) {
        lapor_runtime_error(eval, baris, "KesalahanArgumen",
                            "Kelas '%s' tidak menerima argumen konstruktor (belum mendefinisikan __inisialisasi__).",
                            kelas->as.kelas.nama);
        lepas_ref(inst);
        return hasil_error();
    }

    return hasil_ok(inst);
}

/* ==========================================================
 * PENANGANAN EKSEPSI (COBA / TANGKAP / AKHIRNYA / BANGKITKAN)
 * ========================================================== */
static bool tipe_error_cocok(const char *target_tangkap, const char *tipe_aktual) {
    if (!target_tangkap) return true;
    if (strcmp(target_tangkap, "Kesalahan") == 0 ||
        strcmp(target_tangkap, "Exception") == 0) {
        return true;
    }
    return strcmp(target_tangkap, tipe_aktual) == 0;
}

static HasilEvaluasi eksekusi_coba(KonteksEvaluator *eval, const NodeAST *node, Lingkungan *env) {
    eval->kedalaman_coba++;
    HasilEvaluasi h = eksekusi_blok(eval, node->as.coba.blok_coba, env);
    eval->kedalaman_coba--;

    if ((h.status == STATUS_ERROR || eval->ada_error) && node->as.coba.blok_tangkap != NULL) {
        if (tipe_error_cocok(node->as.coba.tipe_error, eval->tipe_error)) {
            char pesan_lengkap[600];
            snprintf(pesan_lengkap, sizeof(pesan_lengkap), "%s: %s",
                     eval->tipe_error, eval->pesan_error);

            /* Pulihkan status error karena sudah ditangkap */
            eval->ada_error = false;
            eval->tipe_error[0] = '\0';
            eval->pesan_error[0] = '\0';

            if (node->as.coba.nama_var != NULL) {
                Nilai *val_err = buat_teks(pesan_lengkap);
                char *err_env = NULL;
                tetapkan_variabel(env, node->as.coba.nama_var, val_err, &err_env);
                free(err_env);
                lepas_ref(val_err);
            }

            h = eksekusi_blok(eval, node->as.coba.blok_tangkap, env);
        } else if (eval->kedalaman_coba == 0) {
            fprintf(stderr, "[%s] %s (Baris %d): %s\n",
                    eval->tipe_error,
                    eval->nama_file ? eval->nama_file : "<input>",
                    eval->baris_error,
                    eval->pesan_error);
        }
    } else if ((h.status == STATUS_ERROR || eval->ada_error) && eval->kedalaman_coba == 0) {
        fprintf(stderr, "[%s] %s (Baris %d): %s\n",
                eval->tipe_error,
                eval->nama_file ? eval->nama_file : "<input>",
                eval->baris_error,
                eval->pesan_error);
    }

    if (node->as.coba.blok_akhirnya != NULL) {
        bool error_sebelumnya = eval->ada_error;
        char tipe_lama[64];
        char pesan_lama[512];
        int baris_lama = eval->baris_error;

        if (error_sebelumnya) {
            memcpy(tipe_lama, eval->tipe_error, sizeof(tipe_lama));
            memcpy(pesan_lama, eval->pesan_error, sizeof(pesan_lama));
            eval->ada_error = false;
        }

        HasilEvaluasi h_akhir = eksekusi_blok(eval, node->as.coba.blok_akhirnya, env);

        if (h_akhir.status == STATUS_ERROR || eval->ada_error) {
            if (h.status == STATUS_OK || h.status == STATUS_KEMBALI) {
                lepas_ref(h.nilai);
            }
            return h_akhir;
        }

        if (h_akhir.status != STATUS_OK) {
            if (h.status == STATUS_OK || h.status == STATUS_KEMBALI) {
                lepas_ref(h.nilai);
            }
            return h_akhir;
        }
        lepas_ref(h_akhir.nilai);

        if (error_sebelumnya) {
            eval->ada_error = true;
            eval->baris_error = baris_lama;
            memcpy(eval->tipe_error, tipe_lama, sizeof(tipe_lama));
            memcpy(eval->pesan_error, pesan_lama, sizeof(pesan_lama));
        }
    }

    return h;
}

static HasilEvaluasi eksekusi_bangkitkan(KonteksEvaluator *eval, const NodeAST *node, Lingkungan *env) {
    if (!node->as.bangkitkan.ekspresi) {
        if (eval->pesan_error[0] != '\0') {
            eval->ada_error = true;
            return hasil_error();
        }
        lapor_runtime_error(eval, node->baris, "KesalahanRuntime",
                            "Kesalahan dibangkitkan secara eksplisit.");
        return hasil_error();
    }

    HasilEvaluasi val = evaluasi_ekspresi(eval, node->as.bangkitkan.ekspresi, env);
    if (val.status != STATUS_OK) return val;

    char *pesan = nilai_ke_string(val.nilai);
    lepas_ref(val.nilai);
    lapor_runtime_error(eval, node->baris, "KesalahanBangkit", "%s", pesan);
    free(pesan);
    return hasil_error();
}

/* ==========================================================
 * SISTEM MODUL (IMPOR & DARI ... IMPOR)
 * ========================================================== */
static char *baca_berkas_modul(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;

    fseek(f, 0, SEEK_END);
    long ukuran = ftell(f);
    if (ukuran < 0) {
        fclose(f);
        return NULL;
    }
    fseek(f, 0, SEEK_SET);

    char *isi = (char *)malloc((size_t)ukuran + 1);
    if (!isi) {
        fclose(f);
        return NULL;
    }
    size_t terbaca = fread(isi, 1, (size_t)ukuran, f);
    isi[terbaca] = '\0';
    fclose(f);
    return isi;
}

static char *cari_sumber_modul(const char *file_aktif, const char *nama_modul, char **out_path) {
    char rel_path[256];
    size_t idx = 0;
    for (const char *p = nama_modul; *p != '\0' && idx + 8 < sizeof(rel_path); p++) {
        rel_path[idx++] = (*p == '.') ? '/' : *p;
    }
    rel_path[idx] = '\0';
    strcat(rel_path, ".indo");

    /* 1. Cari relatif terhadap direktori berkas aktif yang mengimpor */
    if (file_aktif) {
        const char *slash1 = strrchr(file_aktif, '/');
        const char *slash2 = strrchr(file_aktif, '\\');
        const char *sep = (slash1 && slash2) ? ((slash1 > slash2) ? slash1 : slash2)
                                             : (slash1 ? slash1 : slash2);
        if (sep) {
            size_t dir_len = (size_t)(sep - file_aktif + 1);
            size_t total = dir_len + strlen(rel_path) + 1;
            char *kandidat = (char *)malloc(total);
            memcpy(kandidat, file_aktif, dir_len);
            strcpy(kandidat + dir_len, rel_path);

            char *isi = baca_berkas_modul(kandidat);
            if (isi) {
                *out_path = kandidat;
                return isi;
            }
            free(kandidat);
        }
    }

    /* 2. Cari pada direktori kerja saat ini */
    char *isi = baca_berkas_modul(rel_path);
    if (isi) {
        *out_path = (char *)malloc(strlen(rel_path) + 1);
        strcpy(*out_path, rel_path);
        return isi;
    }

    return NULL;
}

static Lingkungan *muat_modul_indthon(KonteksEvaluator *eval, const char *nama_modul, int baris) {
    /* Periksa cache modul terlebih dahulu */
    for (size_t i = 0; i < eval->jumlah_modul; i++) {
        if (strcmp(eval->modul_cache[i].nama, nama_modul) == 0) {
            return eval->modul_cache[i].env_modul;
        }
    }

    char *path_modul = NULL;
    char *sumber = cari_sumber_modul(eval->nama_file, nama_modul, &path_modul);
    if (!sumber) {
        lapor_runtime_error(eval, baris, "KesalahanImpor",
                            "Modul '%s' tidak ditemukan (pastikan berkas '%s.indo' tersedia).",
                            nama_modul, nama_modul);
        return NULL;
    }

    bool ok_lex = false;
    DaftarToken tokens = tokenisasi_sumber(sumber, path_modul, &ok_lex);
    free(sumber);
    if (!ok_lex) {
        bebas_daftar_token(&tokens);
        lapor_runtime_error(eval, baris, "KesalahanImpor",
                            "Terjadi kesalahan leksikal saat memuat modul '%s'.", nama_modul);
        free(path_modul);
        return NULL;
    }

    bool ok_parse = false;
    NodeAST *ast_mod = urai_program(&tokens, path_modul, &ok_parse);
    bebas_daftar_token(&tokens);
    if (!ok_parse || !ast_mod) {
        bebas_ast(ast_mod);
        lapor_runtime_error(eval, baris, "KesalahanImpor",
                            "Terjadi kesalahan sintaks saat memuat modul '%s'.", nama_modul);
        free(path_modul);
        return NULL;
    }

    /* Pisahkan lingkup bawaan sebagai induk agar simbol modul murni hanya berisi definisi modul */
    Lingkungan *env_bawaan = buat_lingkungan(NULL);
    daftarkan_fungsi_bawaan(env_bawaan);
    Lingkungan *env_mod = buat_lingkungan(env_bawaan);
    lepas_ref_lingkungan(env_bawaan);

    const char *file_sebelumnya = eval->nama_file;
    eval->nama_file = path_modul;
    HasilEvaluasi h = eksekusi_blok(eval, ast_mod, env_mod);
    eval->nama_file = file_sebelumnya;
    free(path_modul);

    if (h.status == STATUS_ERROR || eval->ada_error) {
        lepas_ref_lingkungan(env_mod);
        bebas_ast(ast_mod);
        return NULL;
    }
    lepas_ref(h.nilai);

    /* Simpan modul ke dalam cache evaluator */
    if (eval->jumlah_modul >= eval->kapasitas_modul) {
        eval->kapasitas_modul = (eval->kapasitas_modul == 0) ? 8 : eval->kapasitas_modul * 2;
        eval->modul_cache = (CacheModul *)realloc(eval->modul_cache,
                                                  eval->kapasitas_modul * sizeof(CacheModul));
    }
    CacheModul *slot = &eval->modul_cache[eval->jumlah_modul++];
    slot->nama = (char *)malloc(strlen(nama_modul) + 1);
    strcpy(slot->nama, nama_modul);
    slot->env_modul = env_mod;
    slot->ast_modul = ast_mod;

    return env_mod;
}

static Nilai *lingkungan_ke_kamus(const Lingkungan *env_mod) {
    Nilai *obj = buat_kamus();
    for (size_t i = 0; i < env_mod->kapasitas; i++) {
        const EntriSimbol *e = &env_mod->entri[i];
        if (e->terisi && !e->dihapus && !e->adalah_global && !e->adalah_nonlokal && e->nilai != NULL) {
            Nilai *k = buat_teks(e->nama);
            kamus_setel(obj, k, e->nilai);
            lepas_ref(k);
        }
    }
    return obj;
}

static HasilEvaluasi eksekusi_impor(KonteksEvaluator *eval, const NodeAST *node, Lingkungan *env) {
    Lingkungan *env_mod = muat_modul_indthon(eval, node->as.impor.nama_modul, node->baris);
    if (!env_mod) return hasil_error();

    Nilai *obj_modul = lingkungan_ke_kamus(env_mod);
    const char *nama_ikat = node->as.impor.alias ? node->as.impor.alias : node->as.impor.nama_modul;

    char *err = NULL;
    bool ok = tetapkan_variabel(env, nama_ikat, obj_modul, &err);
    lepas_ref(obj_modul);
    if (!ok) {
        lapor_runtime_error(eval, node->baris, "KesalahanLingkup", "%s",
                            err ? err : "Gagal mengikat modul impor.");
        free(err);
        return hasil_error();
    }

    return hasil_ok(buat_kosong());
}

static HasilEvaluasi eksekusi_dari_impor(KonteksEvaluator *eval, const NodeAST *node, Lingkungan *env) {
    Lingkungan *env_mod = muat_modul_indthon(eval, node->as.dari_impor.nama_modul, node->baris);
    if (!env_mod) return hasil_error();

    if (node->as.dari_impor.jumlah == 1 && strcmp(node->as.dari_impor.simbol[0], "*") == 0) {
        salin_simbol_lingkungan(env, env_mod);
        return hasil_ok(buat_kosong());
    }

    for (size_t i = 0; i < node->as.dari_impor.jumlah; i++) {
        const char *nama_sim = node->as.dari_impor.simbol[i];
        Nilai *val = ambil_variabel_lokal(env_mod, nama_sim);
        if (!val) {
            lapor_runtime_error(eval, node->baris, "KesalahanImpor",
                                "Simbol '%s' tidak ditemukan di dalam modul '%s'.",
                                nama_sim, node->as.dari_impor.nama_modul);
            return hasil_error();
        }
        const char *target_nama = node->as.dari_impor.alias[i]
                                  ? node->as.dari_impor.alias[i]
                                  : nama_sim;
        char *err = NULL;
        bool ok = tetapkan_variabel(env, target_nama, val, &err);
        if (!ok) {
            lapor_runtime_error(eval, node->baris, "KesalahanLingkup", "%s",
                                err ? err : "Gagal mengikat simbol impor.");
            free(err);
            return hasil_error();
        }
    }

    return hasil_ok(buat_kosong());
}

/* ==========================================================
 * ENTRY POINT PUBLIK EVALUATOR
 * ========================================================== */
void inisialisasi_evaluator(KonteksEvaluator *eval, const char *nama_file) {
    memset(eval, 0, sizeof(KonteksEvaluator));
    eval->nama_file = nama_file;
}

void bersihkan_evaluator(KonteksEvaluator *eval) {
    if (!eval) return;
    for (size_t i = 0; i < eval->jumlah_modul; i++) {
        free(eval->modul_cache[i].nama);
        lepas_ref_lingkungan(eval->modul_cache[i].env_modul);
        bebas_ast(eval->modul_cache[i].ast_modul);
    }
    free(eval->modul_cache);
    eval->modul_cache = NULL;
    eval->jumlah_modul = 0;
    eval->kapasitas_modul = 0;
}

HasilEvaluasi eksekusi_program(KonteksEvaluator *eval, const NodeAST *program, Lingkungan *env) {
    eval->ada_error = false;
    eval->tipe_error[0] = '\0';
    eval->pesan_error[0] = '\0';
    return eksekusi_blok(eval, program, env);
}

HasilEvaluasi evaluasi_ekspresi_publik(KonteksEvaluator *eval, const NodeAST *ekspresi, Lingkungan *env) {
    eval->ada_error = false;
    eval->tipe_error[0] = '\0';
    eval->pesan_error[0] = '\0';
    return evaluasi_ekspresi(eval, ekspresi, env);
}

