#include "builtins.h"
#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdarg.h>

/* ==========================================================
 * PENAMPUNG PESAN ERROR RUNTIME BAWAAN
 * ========================================================== */
static char buffer_error_bawaan[512] = {0};
static bool ada_error_bawaan = false;

static Nilai *set_error_bawaan(const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    vsnprintf(buffer_error_bawaan, sizeof(buffer_error_bawaan), fmt, args);
    va_end(args);
    ada_error_bawaan = true;
    return NULL;
}

const char *ambil_error_bawaan(void) {
    return ada_error_bawaan ? buffer_error_bawaan : NULL;
}

void bersihkan_error_bawaan(void) {
    ada_error_bawaan = false;
    buffer_error_bawaan[0] = '\0';
}

/* ==========================================================
 * HELPER INTERNAL KONVERSI & PERBANDINGAN
 * ========================================================== */
static bool ambil_angka_double(const Nilai *n, double *out) {
    if (!n) return false;
    if (n->tipe == NILAI_BULAT) {
        *out = (double)n->as.bulat;
        return true;
    }
    if (n->tipe == NILAI_DESIMAL) {
        *out = n->as.desimal;
        return true;
    }
    if (n->tipe == NILAI_BOOL) {
        *out = n->as.boolean ? 1.0 : 0.0;
        return true;
    }
    return false;
}

static int bandingkan_dua_nilai(const Nilai *a, const Nilai *b, bool *valid) {
    *valid = true;
    double da = 0.0, db = 0.0;
    if (ambil_angka_double(a, &da) && ambil_angka_double(b, &db)) {
        if (da < db) return -1;
        if (da > db) return 1;
        return 0;
    }
    if (a && b && a->tipe == NILAI_TEKS && b->tipe == NILAI_TEKS) {
        int cmp = strcmp(a->as.teks.data, b->as.teks.data);
        return (cmp < 0) ? -1 : (cmp > 0 ? 1 : 0);
    }
    *valid = false;
    return 0;
}

static char *format_nilai_umum(const Nilai *n) {
    if (!n) {
        char *s = (char *)malloc(7);
        memcpy(s, "Kosong", 7);
        return s;
    }
    if (n->tipe == NILAI_TEKS || n->tipe == NILAI_KOSONG ||
        n->tipe == NILAI_BOOL || n->tipe == NILAI_BULAT ||
        n->tipe == NILAI_DESIMAL || n->tipe == NILAI_FUNGSI ||
        n->tipe == NILAI_KELAS) {
        return nilai_ke_string(n);
    }

    /* Untuk daftar, kamus, dan instans gunakan buffer dinamis */
    size_t kap = 128;
    size_t len = 0;
    char *buf = (char *)malloc(kap);
    buf[0] = '\0';

    if (n->tipe == NILAI_DAFTAR) {
        buf[len++] = '[';
        buf[len] = '\0';
        for (size_t i = 0; i < n->as.daftar.jumlah; i++) {
            if (i > 0) {
                if (len + 3 >= kap) { kap *= 2; buf = (char *)realloc(buf, kap); }
                memcpy(buf + len, ", ", 2);
                len += 2;
                buf[len] = '\0';
            }
            Nilai *el = n->as.daftar.item[i];
            char *sub = format_nilai_umum(el);
            size_t slen = strlen(sub);
            bool kutip = (el && el->tipe == NILAI_TEKS);
            while (len + slen + (kutip ? 2 : 0) + 4 >= kap) {
                kap *= 2;
                buf = (char *)realloc(buf, kap);
            }
            if (kutip) buf[len++] = '"';
            memcpy(buf + len, sub, slen);
            len += slen;
            if (kutip) buf[len++] = '"';
            buf[len] = '\0';
            free(sub);
        }
        buf[len++] = ']';
        buf[len] = '\0';
        return buf;
    }

    if (n->tipe == NILAI_KAMUS) {
        buf[len++] = '{';
        buf[len] = '\0';
        bool pertama = true;
        for (size_t i = 0; i < n->as.kamus.kapasitas; i++) {
            EntriKamus *e = &n->as.kamus.entri[i];
            if (e->terisi && !e->dihapus) {
                if (!pertama) {
                    if (len + 3 >= kap) { kap *= 2; buf = (char *)realloc(buf, kap); }
                    memcpy(buf + len, ", ", 2);
                    len += 2;
                }
                pertama = false;
                char *sk = format_nilai_umum(e->kunci);
                char *sv = format_nilai_umum(e->nilai);
                bool kk = (e->kunci && e->kunci->tipe == NILAI_TEKS);
                bool kv = (e->nilai && e->nilai->tipe == NILAI_TEKS);
                size_t butuh = strlen(sk) + strlen(sv) + 10;
                while (len + butuh >= kap) { kap *= 2; buf = (char *)realloc(buf, kap); }
                if (kk) buf[len++] = '"';
                memcpy(buf + len, sk, strlen(sk)); len += strlen(sk);
                if (kk) buf[len++] = '"';
                memcpy(buf + len, ": ", 2); len += 2;
                if (kv) buf[len++] = '"';
                memcpy(buf + len, sv, strlen(sv)); len += strlen(sv);
                if (kv) buf[len++] = '"';
                buf[len] = '\0';
                free(sk);
                free(sv);
            }
        }
        buf[len++] = '}';
        buf[len] = '\0';
        return buf;
    }

    if (n->tipe == NILAI_INSTANS) {
        snprintf(buf, kap, "<instans %.90s>", n->as.instans.kelas->as.kelas.nama);
        return buf;
    }

    snprintf(buf, kap, "<%s>", nama_tipe_nilai(n));
    return buf;
}

/* ==========================================================
 * FUNGSI BAWAAN GLOBAL (BUILT-IN FUNCTIONS)
 * ========================================================== */
static Nilai *fn_cetak(int argc, Nilai **argv, Lingkungan *env) {
    (void)env;
    for (int i = 0; i < argc; i++) {
        if (i > 0) printf(" ");
        cetak_nilai(argv[i], stdout, false);
    }
    printf("\n");
    fflush(stdout);
    return buat_kosong();
}

static Nilai *fn_masukan(int argc, Nilai **argv, Lingkungan *env) {
    (void)env;
    if (argc > 1) {
        return set_error_bawaan("masukan() menerima maksimal 1 argumen (diberikan %d).", argc);
    }
    if (argc == 1) {
        cetak_nilai(argv[0], stdout, false);
        fflush(stdout);
    }

    size_t kap = 128;
    size_t len = 0;
    char *buf = (char *)malloc(kap);
    int ch;
    while ((ch = fgetc(stdin)) != EOF && ch != '\n') {
        if (len + 2 >= kap) {
            kap *= 2;
            buf = (char *)realloc(buf, kap);
        }
        buf[len++] = (char)ch;
    }
    if (len > 0 && buf[len - 1] == '\r') {
        len--;
    }
    buf[len] = '\0';
    Nilai *hasil = buat_teks_panjang(buf, len);
    free(buf);
    return hasil;
}

static Nilai *fn_panjang(int argc, Nilai **argv, Lingkungan *env) {
    (void)env;
    if (argc != 1) {
        return set_error_bawaan("panjang() membutuhkan tepat 1 argumen (diberikan %d).", argc);
    }
    Nilai *obj = argv[0];
    switch (obj->tipe) {
        case NILAI_TEKS:   return buat_bulat((long long)obj->as.teks.panjang);
        case NILAI_DAFTAR: return buat_bulat((long long)obj->as.daftar.jumlah);
        case NILAI_KAMUS:  return buat_bulat((long long)obj->as.kamus.jumlah);
        default:
            return set_error_bawaan("Objek bertipe '%s' tidak memiliki panjang().",
                                    nama_tipe_nilai(obj));
    }
}

static Nilai *fn_rentang(int argc, Nilai **argv, Lingkungan *env) {
    (void)env;
    if (argc < 1 || argc > 3) {
        return set_error_bawaan("rentang() membutuhkan 1 sampai 3 argumen (diberikan %d).", argc);
    }
    for (int i = 0; i < argc; i++) {
        if (argv[i]->tipe != NILAI_BULAT) {
            return set_error_bawaan("Semua argumen rentang() harus bertipe bilangan bulat.");
        }
    }

    long long awal = 0;
    long long akhir = 0;
    long long langkah = 1;

    if (argc == 1) {
        akhir = argv[0]->as.bulat;
    } else if (argc == 2) {
        awal = argv[0]->as.bulat;
        akhir = argv[1]->as.bulat;
    } else {
        awal = argv[0]->as.bulat;
        akhir = argv[1]->as.bulat;
        langkah = argv[2]->as.bulat;
        if (langkah == 0) {
            return set_error_bawaan("Argumen langkah pada rentang() tidak boleh 0.");
        }
    }

    Nilai *hasil = buat_daftar();
    if (langkah > 0) {
        for (long long i = awal; i < akhir; i += langkah) {
            Nilai *item = buat_bulat(i);
            daftar_tambah(hasil, item);
            lepas_ref(item);
        }
    } else {
        for (long long i = awal; i > akhir; i += langkah) {
            Nilai *item = buat_bulat(i);
            daftar_tambah(hasil, item);
            lepas_ref(item);
        }
    }
    return hasil;
}

static Nilai *fn_tipe(int argc, Nilai **argv, Lingkungan *env) {
    (void)env;
    if (argc != 1) {
        return set_error_bawaan("tipe() membutuhkan tepat 1 argumen.");
    }
    if (argv[0]->tipe == NILAI_INSTANS) {
        return buat_teks(argv[0]->as.instans.kelas->as.kelas.nama);
    }
    return buat_teks(nama_tipe_nilai(argv[0]));
}

static Nilai *fn_bulat(int argc, Nilai **argv, Lingkungan *env) {
    (void)env;
    if (argc == 0) return buat_bulat(0);
    if (argc > 1) return set_error_bawaan("bulat() menerima maksimal 1 argumen.");

    Nilai *x = argv[0];
    switch (x->tipe) {
        case NILAI_BULAT:   return buat_bulat(x->as.bulat);
        case NILAI_DESIMAL: return buat_bulat((long long)x->as.desimal);
        case NILAI_BOOL:    return buat_bulat(x->as.boolean ? 1 : 0);
        case NILAI_TEKS: {
            const char *s = x->as.teks.data;
            while (isspace((unsigned char)*s)) s++;
            if (*s == '\0') {
                return set_error_bawaan("Tidak dapat mengonversi teks kosong ke bulat().");
            }
            char *end = NULL;
            errno = 0;
            long long val = strtoll(s, &end, 10);
            while (end && isspace((unsigned char)*end)) end++;
            if (errno == ERANGE || !end || *end != '\0') {
                return set_error_bawaan("Teks '%s' bukan bilangan bulat yang valid.", x->as.teks.data);
            }
            return buat_bulat(val);
        }
        default:
            return set_error_bawaan("Tidak dapat mengonversi tipe '%s' menjadi bulat.",
                                    nama_tipe_nilai(x));
    }
}

static Nilai *fn_desimal(int argc, Nilai **argv, Lingkungan *env) {
    (void)env;
    if (argc == 0) return buat_desimal(0.0);
    if (argc > 1) return set_error_bawaan("desimal() menerima maksimal 1 argumen.");

    Nilai *x = argv[0];
    switch (x->tipe) {
        case NILAI_DESIMAL: return buat_desimal(x->as.desimal);
        case NILAI_BULAT:   return buat_desimal((double)x->as.bulat);
        case NILAI_BOOL:    return buat_desimal(x->as.boolean ? 1.0 : 0.0);
        case NILAI_TEKS: {
            const char *s = x->as.teks.data;
            while (isspace((unsigned char)*s)) s++;
            if (*s == '\0') {
                return set_error_bawaan("Tidak dapat mengonversi teks kosong ke desimal().");
            }
            char *end = NULL;
            errno = 0;
            double val = strtod(s, &end);
            while (end && isspace((unsigned char)*end)) end++;
            if (errno == ERANGE || !end || *end != '\0') {
                return set_error_bawaan("Teks '%s' bukan bilangan desimal yang valid.", x->as.teks.data);
            }
            return buat_desimal(val);
        }
        default:
            return set_error_bawaan("Tidak dapat mengonversi tipe '%s' menjadi desimal.",
                                    nama_tipe_nilai(x));
    }
}

static Nilai *fn_teks(int argc, Nilai **argv, Lingkungan *env) {
    (void)env;
    if (argc == 0) return buat_teks("");
    if (argc > 1) return set_error_bawaan("teks() menerima maksimal 1 argumen.");
    char *s = format_nilai_umum(argv[0]);
    Nilai *res = buat_teks(s);
    free(s);
    return res;
}

static Nilai *fn_logika(int argc, Nilai **argv, Lingkungan *env) {
    (void)env;
    if (argc == 0) return buat_bool(false);
    if (argc > 1) return set_error_bawaan("logika() menerima maksimal 1 argumen.");
    return buat_bool(nilai_kebenaran(argv[0]));
}

static Nilai *fn_daftar(int argc, Nilai **argv, Lingkungan *env) {
    (void)env;
    if (argc == 0) return buat_daftar();
    if (argc > 1) return set_error_bawaan("daftar() menerima maksimal 1 argumen.");

    Nilai *src = argv[0];
    Nilai *res = buat_daftar();

    if (src->tipe == NILAI_DAFTAR) {
        for (size_t i = 0; i < src->as.daftar.jumlah; i++) {
            daftar_tambah(res, src->as.daftar.item[i]);
        }
        return res;
    }
    if (src->tipe == NILAI_TEKS) {
        for (size_t i = 0; i < src->as.teks.panjang; i++) {
            Nilai *ch = buat_teks_panjang(&src->as.teks.data[i], 1);
            daftar_tambah(res, ch);
            lepas_ref(ch);
        }
        return res;
    }
    if (src->tipe == NILAI_KAMUS) {
        for (size_t i = 0; i < src->as.kamus.kapasitas; i++) {
            EntriKamus *e = &src->as.kamus.entri[i];
            if (e->terisi && !e->dihapus) {
                daftar_tambah(res, e->kunci);
            }
        }
        return res;
    }

    lepas_ref(res);
    return set_error_bawaan("Objek bertipe '%s' tidak dapat diiterasi menjadi daftar().",
                            nama_tipe_nilai(src));
}

static Nilai *fn_kamus(int argc, Nilai **argv, Lingkungan *env) {
    (void)argv;
    (void)env;
    if (argc != 0) {
        return set_error_bawaan("kamus() tidak menerima argumen posisional.");
    }
    return buat_kamus();
}

static Nilai *fn_abs(int argc, Nilai **argv, Lingkungan *env) {
    (void)env;
    if (argc != 1) return set_error_bawaan("abs() membutuhkan tepat 1 argumen.");
    if (argv[0]->tipe == NILAI_BULAT) {
        long long v = argv[0]->as.bulat;
        return buat_bulat(v < 0 ? -v : v);
    }
    if (argv[0]->tipe == NILAI_DESIMAL) {
        return buat_desimal(fabs(argv[0]->as.desimal));
    }
    return set_error_bawaan("abs() hanya mendukung bilangan bulat atau desimal.");
}

static Nilai *fn_min_maks(int argc, Nilai **argv, bool cari_maks) {
    const char *nama_fn = cari_maks ? "maks" : "min";
    if (argc == 0) {
        return set_error_bawaan("%s() membutuhkan minimal 1 argumen.", nama_fn);
    }

    Nilai **items = argv;
    size_t count = (size_t)argc;

    if (argc == 1) {
        if (argv[0]->tipe != NILAI_DAFTAR) {
            return set_error_bawaan("Argumen tunggal pada %s() harus berupa daftar.", nama_fn);
        }
        if (argv[0]->as.daftar.jumlah == 0) {
            return set_error_bawaan("%s() tidak dapat dipanggil pada daftar kosong.", nama_fn);
        }
        items = argv[0]->as.daftar.item;
        count = argv[0]->as.daftar.jumlah;
    }

    Nilai *terbaik = items[0];
    for (size_t i = 1; i < count; i++) {
        bool valid = false;
        int cmp = bandingkan_dua_nilai(items[i], terbaik, &valid);
        if (!valid) {
            return set_error_bawaan("Tipe elemen tidak dapat dibandingkan pada %s().", nama_fn);
        }
        if ((!cari_maks && cmp < 0) || (cari_maks && cmp > 0)) {
            terbaik = items[i];
        }
    }
    return tambah_ref(terbaik);
}

static Nilai *fn_min(int argc, Nilai **argv, Lingkungan *env) {
    (void)env;
    return fn_min_maks(argc, argv, false);
}

static Nilai *fn_maks(int argc, Nilai **argv, Lingkungan *env) {
    (void)env;
    return fn_min_maks(argc, argv, true);
}

static Nilai *fn_jumlah(int argc, Nilai **argv, Lingkungan *env) {
    (void)env;
    if (argc < 1 || argc > 2) {
        return set_error_bawaan("jumlah() membutuhkan 1 atau 2 argumen.");
    }
    if (argv[0]->tipe != NILAI_DAFTAR) {
        return set_error_bawaan("Argumen pertama jumlah() harus berupa daftar.");
    }

    bool pakai_float = false;
    long long total_int = 0;
    double total_flt = 0.0;

    if (argc == 2) {
        if (argv[1]->tipe == NILAI_BULAT) {
            total_int = argv[1]->as.bulat;
            total_flt = (double)total_int;
        } else if (argv[1]->tipe == NILAI_DESIMAL) {
            pakai_float = true;
            total_flt = argv[1]->as.desimal;
        } else {
            return set_error_bawaan("Nilai awal pada jumlah() harus berupa angka.");
        }
    }

    Nilai *list = argv[0];
    for (size_t i = 0; i < list->as.daftar.jumlah; i++) {
        Nilai *el = list->as.daftar.item[i];
        if (el->tipe == NILAI_BULAT) {
            total_int += el->as.bulat;
            total_flt += (double)el->as.bulat;
        } else if (el->tipe == NILAI_DESIMAL) {
            pakai_float = true;
            total_flt += el->as.desimal;
        } else {
            return set_error_bawaan("Semua elemen pada jumlah() harus berupa angka.");
        }
    }

    return pakai_float ? buat_desimal(total_flt) : buat_bulat(total_int);
}

static bool urutkan_daftar_inplace(Nilai *list) {
    size_t n = list->as.daftar.jumlah;
    for (size_t i = 1; i < n; i++) {
        Nilai *kunci = list->as.daftar.item[i];
        size_t j = i;
        while (j > 0) {
            bool valid = false;
            int cmp = bandingkan_dua_nilai(list->as.daftar.item[j - 1], kunci, &valid);
            if (!valid) return false;
            if (cmp <= 0) break;
            list->as.daftar.item[j] = list->as.daftar.item[j - 1];
            j--;
        }
        list->as.daftar.item[j] = kunci;
    }
    return true;
}

static Nilai *fn_urutkan(int argc, Nilai **argv, Lingkungan *env) {
    (void)env;
    if (argc != 1 || argv[0]->tipe != NILAI_DAFTAR) {
        return set_error_bawaan("urutkan() membutuhkan 1 argumen bertipe daftar.");
    }
    Nilai *salinan = buat_daftar();
    for (size_t i = 0; i < argv[0]->as.daftar.jumlah; i++) {
        daftar_tambah(salinan, argv[0]->as.daftar.item[i]);
    }
    if (!urutkan_daftar_inplace(salinan)) {
        lepas_ref(salinan);
        return set_error_bawaan("Elemen di dalam daftar tidak dapat dibandingkan saat mengurutkan.");
    }
    return salinan;
}

static Nilai *fn_balikkan(int argc, Nilai **argv, Lingkungan *env) {
    (void)env;
    if (argc != 1) {
        return set_error_bawaan("balikkan() membutuhkan tepat 1 argumen.");
    }
    Nilai *src = argv[0];
    if (src->tipe == NILAI_DAFTAR) {
        Nilai *res = buat_daftar();
        for (size_t i = src->as.daftar.jumlah; i > 0; i--) {
            daftar_tambah(res, src->as.daftar.item[i - 1]);
        }
        return res;
    }
    if (src->tipe == NILAI_TEKS) {
        size_t len = src->as.teks.panjang;
        char *buf = (char *)malloc(len + 1);
        for (size_t i = 0; i < len; i++) {
            buf[i] = src->as.teks.data[len - 1 - i];
        }
        buf[len] = '\0';
        Nilai *res = buat_teks_panjang(buf, len);
        free(buf);
        return res;
    }
    return set_error_bawaan("balikkan() hanya mendukung daftar atau teks.");
}

static Nilai *fn_keluar(int argc, Nilai **argv, Lingkungan *env) {
    (void)env;
    int kode = 0;
    if (argc >= 1 && argv[0]->tipe == NILAI_BULAT) {
        kode = (int)argv[0]->as.bulat;
    }
    exit(kode);
}

/* ==========================================================
 * METODE OBJEK BAWAAN (DAFTAR, TEKS, KAMUS)
 * ========================================================== */
static Nilai *metode_daftar(Nilai *list, const char *nama, int argc, Nilai **argv, bool *found) {
    *found = true;

    if (strcmp(nama, "tambah") == 0) {
        if (argc != 1) return set_error_bawaan("daftar.tambah() membutuhkan 1 argumen.");
        daftar_tambah(list, argv[0]);
        return buat_kosong();
    }

    if (strcmp(nama, "sisip") == 0) {
        if (argc != 2 || argv[0]->tipe != NILAI_BULAT) {
            return set_error_bawaan("daftar.sisip() membutuhkan (indeks_bulat, nilai).");
        }
        long long idx = argv[0]->as.bulat;
        long long len = (long long)list->as.daftar.jumlah;
        if (idx < 0) idx += len;
        if (idx < 0) idx = 0;
        if (idx > len) idx = len;

        daftar_tambah(list, argv[1]);
        for (long long i = len; i > idx; i--) {
            list->as.daftar.item[i] = list->as.daftar.item[i - 1];
        }
        list->as.daftar.item[idx] = tambah_ref(argv[1]);
        lepas_ref(argv[1]); /* Seimbangkan ref_count dari daftar_tambah */
        return buat_kosong();
    }

    if (strcmp(nama, "hapus") == 0) {
        if (argc > 1) return set_error_bawaan("daftar.hapus() menerima maksimal 1 argumen.");
        if (list->as.daftar.jumlah == 0) {
            return set_error_bawaan("Tidak dapat menghapus dari daftar kosong.");
        }
        if (argc == 0) {
            return daftar_hapus_akhir(list);
        }
        if (argv[0]->tipe != NILAI_BULAT) {
            return set_error_bawaan("Indeks pada daftar.hapus() harus bilangan bulat.");
        }
        long long idx = argv[0]->as.bulat;
        long long len = (long long)list->as.daftar.jumlah;
        if (idx < 0) idx += len;
        if (idx < 0 || idx >= len) {
            return set_error_bawaan("Indeks daftar.hapus() di luar jangkauan.");
        }
        Nilai *diambil = list->as.daftar.item[idx];
        for (long long i = idx; i + 1 < len; i++) {
            list->as.daftar.item[i] = list->as.daftar.item[i + 1];
        }
        list->as.daftar.jumlah--;
        return diambil;
    }

    if (strcmp(nama, "bersihkan") == 0) {
        if (argc != 0) return set_error_bawaan("daftar.bersihkan() tidak menerima argumen.");
        for (size_t i = 0; i < list->as.daftar.jumlah; i++) {
            lepas_ref(list->as.daftar.item[i]);
        }
        list->as.daftar.jumlah = 0;
        return buat_kosong();
    }

    if (strcmp(nama, "balik") == 0) {
        if (argc != 0) return set_error_bawaan("daftar.balik() tidak menerima argumen.");
        size_t n = list->as.daftar.jumlah;
        for (size_t i = 0; i < n / 2; i++) {
            Nilai *tmp = list->as.daftar.item[i];
            list->as.daftar.item[i] = list->as.daftar.item[n - 1 - i];
            list->as.daftar.item[n - 1 - i] = tmp;
        }
        return buat_kosong();
    }

    if (strcmp(nama, "urut") == 0) {
        if (argc != 0) return set_error_bawaan("daftar.urut() tidak menerima argumen.");
        if (!urutkan_daftar_inplace(list)) {
            return set_error_bawaan("Elemen di dalam daftar tidak dapat dibandingkan saat mengurutkan.");
        }
        return buat_kosong();
    }

    if (strcmp(nama, "indeks") == 0) {
        if (argc != 1) return set_error_bawaan("daftar.indeks() membutuhkan 1 argumen.");
        for (size_t i = 0; i < list->as.daftar.jumlah; i++) {
            if (nilai_sama(list->as.daftar.item[i], argv[0])) {
                return buat_bulat((long long)i);
            }
        }
        return set_error_bawaan("Item tidak ditemukan di dalam daftar.");
    }

    if (strcmp(nama, "hitung") == 0) {
        if (argc != 1) return set_error_bawaan("daftar.hitung() membutuhkan 1 argumen.");
        long long hitungan = 0;
        for (size_t i = 0; i < list->as.daftar.jumlah; i++) {
            if (nilai_sama(list->as.daftar.item[i], argv[0])) {
                hitungan++;
            }
        }
        return buat_bulat(hitungan);
    }

    *found = false;
    return NULL;
}

static Nilai *metode_teks(Nilai *str_obj, const char *nama, int argc, Nilai **argv, bool *found) {
    *found = true;
    const char *s = str_obj->as.teks.data;
    size_t len = str_obj->as.teks.panjang;

    if (strcmp(nama, "huruf_besar") == 0) {
        if (argc != 0) return set_error_bawaan("teks.huruf_besar() tidak menerima argumen.");
        char *buf = (char *)malloc(len + 1);
        for (size_t i = 0; i < len; i++) buf[i] = (char)toupper((unsigned char)s[i]);
        buf[len] = '\0';
        Nilai *res = buat_teks_panjang(buf, len);
        free(buf);
        return res;
    }

    if (strcmp(nama, "huruf_kecil") == 0) {
        if (argc != 0) return set_error_bawaan("teks.huruf_kecil() tidak menerima argumen.");
        char *buf = (char *)malloc(len + 1);
        for (size_t i = 0; i < len; i++) buf[i] = (char)tolower((unsigned char)s[i]);
        buf[len] = '\0';
        Nilai *res = buat_teks_panjang(buf, len);
        free(buf);
        return res;
    }

    if (strcmp(nama, "pangkas") == 0) {
        if (argc != 0) return set_error_bawaan("teks.pangkas() tidak menerima argumen.");
        size_t awal = 0;
        while (awal < len && isspace((unsigned char)s[awal])) awal++;
        size_t akhir = len;
        while (akhir > awal && isspace((unsigned char)s[akhir - 1])) akhir--;
        return buat_teks_panjang(s + awal, akhir - awal);
    }

    if (strcmp(nama, "pisah") == 0) {
        if (argc > 1) return set_error_bawaan("teks.pisah() menerima maksimal 1 argumen.");
        Nilai *hasil = buat_daftar();

        if (argc == 0) {
            /* Pisahkan berdasarkan spasi putih */
            size_t i = 0;
            while (i < len) {
                while (i < len && isspace((unsigned char)s[i])) i++;
                if (i >= len) break;
                size_t mulai = i;
                while (i < len && !isspace((unsigned char)s[i])) i++;
                Nilai *potong = buat_teks_panjang(s + mulai, i - mulai);
                daftar_tambah(hasil, potong);
                lepas_ref(potong);
            }
            return hasil;
        }

        if (argv[0]->tipe != NILAI_TEKS || argv[0]->as.teks.panjang == 0) {
            lepas_ref(hasil);
            return set_error_bawaan("Pemisah pada teks.pisah() harus teks tidak kosong.");
        }

        const char *sep = argv[0]->as.teks.data;
        size_t sep_len = argv[0]->as.teks.panjang;
        const char *cur = s;
        const char *pos = NULL;

        while ((pos = strstr(cur, sep)) != NULL) {
            Nilai *potong = buat_teks_panjang(cur, (size_t)(pos - cur));
            daftar_tambah(hasil, potong);
            lepas_ref(potong);
            cur = pos + sep_len;
        }
        Nilai *sisa = buat_teks(cur);
        daftar_tambah(hasil, sisa);
        lepas_ref(sisa);
        return hasil;
    }

    if (strcmp(nama, "gabung") == 0) {
        if (argc != 1 || argv[0]->tipe != NILAI_DAFTAR) {
            return set_error_bawaan("teks.gabung() membutuhkan 1 argumen bertipe daftar.");
        }
        Nilai *list = argv[0];
        size_t kap = 64;
        size_t total = 0;
        char *buf = (char *)malloc(kap);
        buf[0] = '\0';

        for (size_t i = 0; i < list->as.daftar.jumlah; i++) {
            if (list->as.daftar.item[i]->tipe != NILAI_TEKS) {
                free(buf);
                return set_error_bawaan("Semua elemen pada teks.gabung() harus bertipe teks.");
            }
            if (i > 0) {
                while (total + len + 2 >= kap) { kap *= 2; buf = (char *)realloc(buf, kap); }
                memcpy(buf + total, s, len);
                total += len;
            }
            Nilai *item = list->as.daftar.item[i];
            while (total + item->as.teks.panjang + 2 >= kap) {
                kap *= 2;
                buf = (char *)realloc(buf, kap);
            }
            memcpy(buf + total, item->as.teks.data, item->as.teks.panjang);
            total += item->as.teks.panjang;
        }
        buf[total] = '\0';
        Nilai *res = buat_teks_panjang(buf, total);
        free(buf);
        return res;
    }

    if (strcmp(nama, "ganti") == 0) {
        if (argc != 2 || argv[0]->tipe != NILAI_TEKS || argv[1]->tipe != NILAI_TEKS) {
            return set_error_bawaan("teks.ganti() membutuhkan 2 argumen bertipe teks (lama, baru).");
        }
        const char *lama = argv[0]->as.teks.data;
        size_t lama_len = argv[0]->as.teks.panjang;
        const char *baru = argv[1]->as.teks.data;
        size_t baru_len = argv[1]->as.teks.panjang;
        if (lama_len == 0) return tambah_ref(str_obj);

        size_t kap = len + 64;
        size_t total = 0;
        char *buf = (char *)malloc(kap);
        const char *cur = s;
        const char *pos = NULL;

        while ((pos = strstr(cur, lama)) != NULL) {
            size_t pref = (size_t)(pos - cur);
            while (total + pref + baru_len + 2 >= kap) { kap *= 2; buf = (char *)realloc(buf, kap); }
            memcpy(buf + total, cur, pref);
            total += pref;
            memcpy(buf + total, baru, baru_len);
            total += baru_len;
            cur = pos + lama_len;
        }
        size_t sisa = strlen(cur);
        while (total + sisa + 2 >= kap) { kap *= 2; buf = (char *)realloc(buf, kap); }
        memcpy(buf + total, cur, sisa + 1);
        total += sisa;

        Nilai *res = buat_teks_panjang(buf, total);
        free(buf);
        return res;
    }

    if (strcmp(nama, "mulai_dengan") == 0) {
        if (argc != 1 || argv[0]->tipe != NILAI_TEKS) {
            return set_error_bawaan("teks.mulai_dengan() membutuhkan 1 argumen teks.");
        }
        size_t alen = argv[0]->as.teks.panjang;
        bool ok = (alen <= len) && (memcmp(s, argv[0]->as.teks.data, alen) == 0);
        return buat_bool(ok);
    }

    if (strcmp(nama, "akhir_dengan") == 0) {
        if (argc != 1 || argv[0]->tipe != NILAI_TEKS) {
            return set_error_bawaan("teks.akhir_dengan() membutuhkan 1 argumen teks.");
        }
        size_t alen = argv[0]->as.teks.panjang;
        bool ok = (alen <= len) && (memcmp(s + len - alen, argv[0]->as.teks.data, alen) == 0);
        return buat_bool(ok);
    }

    if (strcmp(nama, "cari") == 0) {
        if (argc != 1 || argv[0]->tipe != NILAI_TEKS) {
            return set_error_bawaan("teks.cari() membutuhkan 1 argumen teks.");
        }
        const char *pos = strstr(s, argv[0]->as.teks.data);
        return buat_bulat(pos ? (long long)(pos - s) : -1);
    }

    *found = false;
    return NULL;
}

static Nilai *metode_kamus(Nilai *dict, const char *nama, int argc, Nilai **argv, bool *found) {
    *found = true;

    if (strcmp(nama, "kunci") == 0) {
        if (argc != 0) return set_error_bawaan("kamus.kunci() tidak menerima argumen.");
        Nilai *res = buat_daftar();
        for (size_t i = 0; i < dict->as.kamus.kapasitas; i++) {
            EntriKamus *e = &dict->as.kamus.entri[i];
            if (e->terisi && !e->dihapus) daftar_tambah(res, e->kunci);
        }
        return res;
    }

    if (strcmp(nama, "nilai") == 0) {
        if (argc != 0) return set_error_bawaan("kamus.nilai() tidak menerima argumen.");
        Nilai *res = buat_daftar();
        for (size_t i = 0; i < dict->as.kamus.kapasitas; i++) {
            EntriKamus *e = &dict->as.kamus.entri[i];
            if (e->terisi && !e->dihapus) daftar_tambah(res, e->nilai);
        }
        return res;
    }

    if (strcmp(nama, "ambil") == 0) {
        if (argc < 1 || argc > 2) return set_error_bawaan("kamus.ambil() membutuhkan 1 atau 2 argumen.");
        Nilai *val = kamus_ambil(dict, argv[0]);
        if (val) return tambah_ref(val);
        return (argc == 2) ? tambah_ref(argv[1]) : buat_kosong();
    }

    if (strcmp(nama, "hapus") == 0) {
        if (argc != 1) return set_error_bawaan("kamus.hapus() membutuhkan 1 argumen kunci.");
        Nilai *val = kamus_ambil(dict, argv[0]);
        if (!val) return set_error_bawaan("Kunci tidak ditemukan di dalam kamus.");
        tambah_ref(val);
        kamus_hapus(dict, argv[0]);
        return val;
    }

    if (strcmp(nama, "bersihkan") == 0) {
        if (argc != 0) return set_error_bawaan("kamus.bersihkan() tidak menerima argumen.");
        for (size_t i = 0; i < dict->as.kamus.kapasitas; i++) {
            EntriKamus *e = &dict->as.kamus.entri[i];
            if (e->terisi && !e->dihapus) {
                lepas_ref(e->kunci);
                lepas_ref(e->nilai);
                e->terisi = false;
                e->dihapus = false;
            }
        }
        dict->as.kamus.jumlah = 0;
        return buat_kosong();
    }

    *found = false;
    return NULL;
}

Nilai *panggil_metode_bawaan(Nilai *objek, const char *nama_metode,
                             int argc, Nilai **argv, Lingkungan *env,
                             bool *metode_ditemukan) {
    (void)env;
    if (metode_ditemukan) *metode_ditemukan = false;
    if (!objek || !nama_metode) return NULL;

    bool found = false;
    Nilai *hasil = NULL;

    if (objek->tipe == NILAI_DAFTAR) {
        hasil = metode_daftar(objek, nama_metode, argc, argv, &found);
    } else if (objek->tipe == NILAI_TEKS) {
        hasil = metode_teks(objek, nama_metode, argc, argv, &found);
    } else if (objek->tipe == NILAI_KAMUS) {
        hasil = metode_kamus(objek, nama_metode, argc, argv, &found);
    }

    if (metode_ditemukan) *metode_ditemukan = found;
    return hasil;
}

/* ==========================================================
 * REGISTRASI SELURUH FUNGSI BAWAAN KE LINGKUNGAN GLOBAL
 * ========================================================== */
static void pasang_bawaan(Lingkungan *env, const char *nama, FungsiBawaanPtr ptr) {
    Nilai *fn = buat_fungsi_bawaan(nama, ptr);
    tetapkan_variabel_lokal(env, nama, fn);
    lepas_ref(fn);
}

void daftarkan_fungsi_bawaan(Lingkungan *env_global) {
    if (!env_global) return;
    pasang_bawaan(env_global, "cetak",    fn_cetak);
    pasang_bawaan(env_global, "masukan",  fn_masukan);
    pasang_bawaan(env_global, "panjang",  fn_panjang);
    pasang_bawaan(env_global, "rentang",  fn_rentang);
    pasang_bawaan(env_global, "tipe",     fn_tipe);
    pasang_bawaan(env_global, "bulat",    fn_bulat);
    pasang_bawaan(env_global, "desimal",  fn_desimal);
    pasang_bawaan(env_global, "teks",     fn_teks);
    pasang_bawaan(env_global, "logika",   fn_logika);
    pasang_bawaan(env_global, "daftar",   fn_daftar);
    pasang_bawaan(env_global, "kamus",    fn_kamus);
    pasang_bawaan(env_global, "abs",      fn_abs);
    pasang_bawaan(env_global, "min",      fn_min);
    pasang_bawaan(env_global, "maks",     fn_maks);
    pasang_bawaan(env_global, "jumlah",   fn_jumlah);
    pasang_bawaan(env_global, "urutkan",  fn_urutkan);
    pasang_bawaan(env_global, "balikkan", fn_balikkan);
    pasang_bawaan(env_global, "keluar",   fn_keluar);
}
