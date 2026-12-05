#include "nilai.h"
#include "env.h"

/* ==========================================================
 * FUNGSI BANTU INTERNAL
 * ========================================================== */
static char *salin_str(const char *s, size_t panjang) {
    char *buf = (char *)malloc(panjang + 1);
    if (!buf) {
        fprintf(stderr, "[FATAL] Kehabisan memori saat alokasi string.\n");
        exit(1);
    }
    if (s && panjang > 0) {
        memcpy(buf, s, panjang);
    }
    buf[panjang] = '\0';
    return buf;
}

static uint64_t hash_fnv1a(const char *data, size_t panjang) {
    uint64_t hash = 14695981039346656037ULL;
    for (size_t i = 0; i < panjang; i++) {
        hash ^= (uint8_t)data[i];
        hash *= 1099511628211ULL;
    }
    return hash;
}

static Nilai *alokasi_nilai(TipeNilai tipe) {
    Nilai *n = (Nilai *)calloc(1, sizeof(Nilai));
    if (!n) {
        fprintf(stderr, "[FATAL] Kehabisan memori saat membuat objek nilai.\n");
        exit(1);
    }
    n->tipe = tipe;
    n->ref_count = 1;
    return n;
}

/* ==========================================================
 * REFERENCE COUNTING
 * ========================================================== */
Nilai *tambah_ref(Nilai *n) {
    if (n) {
        n->ref_count++;
    }
    return n;
}

void lepas_ref(Nilai *n) {
    if (!n) return;
    n->ref_count--;
    if (n->ref_count > 0) return;

    switch (n->tipe) {
        case NILAI_TEKS:
            free(n->as.teks.data);
            break;

        case NILAI_DAFTAR:
            for (size_t i = 0; i < n->as.daftar.jumlah; i++) {
                lepas_ref(n->as.daftar.item[i]);
            }
            free(n->as.daftar.item);
            break;

        case NILAI_KAMUS:
            for (size_t i = 0; i < n->as.kamus.kapasitas; i++) {
                if (n->as.kamus.entri[i].terisi && !n->as.kamus.entri[i].dihapus) {
                    lepas_ref(n->as.kamus.entri[i].kunci);
                    lepas_ref(n->as.kamus.entri[i].nilai);
                }
            }
            free(n->as.kamus.entri);
            break;

        case NILAI_FUNGSI:
            free(n->as.fungsi.nama);
            for (size_t i = 0; i < n->as.fungsi.jumlah_param; i++) {
                free(n->as.fungsi.parameter[i]);
            }
            free(n->as.fungsi.parameter);
            free(n->as.fungsi.nilai_default);
            lepas_ref_lingkungan(n->as.fungsi.closure);
            break;

        case NILAI_FUNGSI_BAWAAN:
            free(n->as.bawaan.nama);
            break;

        case NILAI_KELAS:
            free(n->as.kelas.nama);
            lepas_ref(n->as.kelas.induk);
            lepas_ref(n->as.kelas.metode);
            break;

        case NILAI_INSTANS:
            lepas_ref(n->as.instans.kelas);
            lepas_ref(n->as.instans.atribut);
            break;

        case NILAI_KOSONG:
        case NILAI_BOOL:
        case NILAI_BULAT:
        case NILAI_DESIMAL:
            break;
    }

    free(n);
}

/* ==========================================================
 * KONSTRUKTOR OBJEK
 * ========================================================== */
Nilai *buat_kosong(void) {
    return alokasi_nilai(NILAI_KOSONG);
}

Nilai *buat_bool(bool b) {
    Nilai *n = alokasi_nilai(NILAI_BOOL);
    n->as.boolean = b;
    return n;
}

Nilai *buat_bulat(long long v) {
    Nilai *n = alokasi_nilai(NILAI_BULAT);
    n->as.bulat = v;
    return n;
}

Nilai *buat_desimal(double v) {
    Nilai *n = alokasi_nilai(NILAI_DESIMAL);
    n->as.desimal = v;
    return n;
}

Nilai *buat_teks_panjang(const char *s, size_t panjang) {
    Nilai *n = alokasi_nilai(NILAI_TEKS);
    n->as.teks.data = salin_str(s, panjang);
    n->as.teks.panjang = panjang;
    n->as.teks.hash = hash_fnv1a(n->as.teks.data, panjang);
    return n;
}

Nilai *buat_teks(const char *s) {
    size_t panjang = s ? strlen(s) : 0;
    return buat_teks_panjang(s, panjang);
}

Nilai *buat_daftar(void) {
    Nilai *n = alokasi_nilai(NILAI_DAFTAR);
    n->as.daftar.kapasitas = 8;
    n->as.daftar.jumlah = 0;
    n->as.daftar.item = (Nilai **)calloc(n->as.daftar.kapasitas, sizeof(Nilai *));
    return n;
}

Nilai *buat_kamus(void) {
    Nilai *n = alokasi_nilai(NILAI_KAMUS);
    n->as.kamus.kapasitas = 8;
    n->as.kamus.jumlah = 0;
    n->as.kamus.entri = (EntriKamus *)calloc(n->as.kamus.kapasitas, sizeof(EntriKamus));
    return n;
}

Nilai *buat_fungsi(const char *nama, char **param, struct NodeAST **defaults,
                   size_t jumlah_param, struct NodeAST *badan, struct Lingkungan *closure) {
    Nilai *n = alokasi_nilai(NILAI_FUNGSI);
    n->as.fungsi.nama = salin_str(nama ? nama : "<lambda>", strlen(nama ? nama : "<lambda>"));
    n->as.fungsi.jumlah_param = jumlah_param;
    n->as.fungsi.badan = badan;
    n->as.fungsi.closure = tambah_ref_lingkungan(closure);

    if (jumlah_param > 0) {
        n->as.fungsi.parameter = (char **)calloc(jumlah_param, sizeof(char *));
        n->as.fungsi.nilai_default = (struct NodeAST **)calloc(jumlah_param, sizeof(struct NodeAST *));
        for (size_t i = 0; i < jumlah_param; i++) {
            n->as.fungsi.parameter[i] = salin_str(param[i], strlen(param[i]));
            n->as.fungsi.nilai_default[i] = defaults ? defaults[i] : NULL;
        }
    }
    return n;
}

Nilai *buat_fungsi_bawaan(const char *nama, FungsiBawaanPtr fn) {
    Nilai *n = alokasi_nilai(NILAI_FUNGSI_BAWAAN);
    n->as.bawaan.nama = salin_str(nama, strlen(nama));
    n->as.bawaan.ptr = fn;
    return n;
}

Nilai *buat_kelas(const char *nama, Nilai *induk) {
    Nilai *n = alokasi_nilai(NILAI_KELAS);
    n->as.kelas.nama = salin_str(nama, strlen(nama));
    n->as.kelas.induk = tambah_ref(induk);
    n->as.kelas.metode = buat_kamus();
    return n;
}

Nilai *buat_instans(Nilai *kelas) {
    Nilai *n = alokasi_nilai(NILAI_INSTANS);
    n->as.instans.kelas = tambah_ref(kelas);
    n->as.instans.atribut = buat_kamus();
    return n;
}

/* ==========================================================
 * LOGIKA NILAI, HASH, & FORMAT CETAK
 * ========================================================== */
bool nilai_kebenaran(const Nilai *n) {
    if (!n) return false;
    switch (n->tipe) {
        case NILAI_KOSONG:  return false;
        case NILAI_BOOL:    return n->as.boolean;
        case NILAI_BULAT:   return n->as.bulat != 0;
        case NILAI_DESIMAL: return n->as.desimal != 0.0;
        case NILAI_TEKS:    return n->as.teks.panjang > 0;
        case NILAI_DAFTAR:  return n->as.daftar.jumlah > 0;
        case NILAI_KAMUS:   return n->as.kamus.jumlah > 0;
        default:            return true;
    }
}

bool nilai_sama(const Nilai *a, const Nilai *b) {
    if (a == b) return true;
    if (!a || !b) return false;

    if ((a->tipe == NILAI_BULAT || a->tipe == NILAI_DESIMAL) &&
        (b->tipe == NILAI_BULAT || b->tipe == NILAI_DESIMAL)) {
        double va = (a->tipe == NILAI_BULAT) ? (double)a->as.bulat : a->as.desimal;
        double vb = (b->tipe == NILAI_BULAT) ? (double)b->as.bulat : b->as.desimal;
        return va == vb;
    }

    if (a->tipe != b->tipe) return false;

    switch (a->tipe) {
        case NILAI_KOSONG:
            return true;
        case NILAI_BOOL:
            return a->as.boolean == b->as.boolean;
        case NILAI_TEKS:
            return a->as.teks.panjang == b->as.teks.panjang &&
                   a->as.teks.hash == b->as.teks.hash &&
                   memcmp(a->as.teks.data, b->as.teks.data, a->as.teks.panjang) == 0;
        case NILAI_DAFTAR:
            if (a->as.daftar.jumlah != b->as.daftar.jumlah) return false;
            for (size_t i = 0; i < a->as.daftar.jumlah; i++) {
                if (!nilai_sama(a->as.daftar.item[i], b->as.daftar.item[i])) return false;
            }
            return true;
        default:
            return a == b;
    }
}

uint64_t nilai_hash(const Nilai *n) {
    if (!n) return 0;
    switch (n->tipe) {
        case NILAI_KOSONG:  return 1;
        case NILAI_BOOL:    return n->as.boolean ? 3 : 2;
        case NILAI_BULAT:   return (uint64_t)n->as.bulat * 2654435761ULL;
        case NILAI_DESIMAL: {
            uint64_t bits = 0;
            memcpy(&bits, &n->as.desimal, sizeof(double));
            return bits;
        }
        case NILAI_TEKS:    return n->as.teks.hash;
        default:            return (uint64_t)(uintptr_t)n;
    }
}

const char *nama_tipe_nilai(const Nilai *n) {
    if (!n) return "kosong";
    switch (n->tipe) {
        case NILAI_KOSONG:        return "kosong";
        case NILAI_BOOL:          return "bool";
        case NILAI_BULAT:         return "bulat";
        case NILAI_DESIMAL:       return "desimal";
        case NILAI_TEKS:          return "teks";
        case NILAI_DAFTAR:        return "daftar";
        case NILAI_KAMUS:         return "kamus";
        case NILAI_FUNGSI:        return "fungsi";
        case NILAI_FUNGSI_BAWAAN: return "fungsi_bawaan";
        case NILAI_KELAS:         return "kelas";
        case NILAI_INSTANS:       return "instans";
    }
    return "tidak_dikenal";
}

void cetak_nilai(const Nilai *n, FILE *out, bool mode_repr) {
    if (!n) {
        fprintf(out, "Kosong");
        return;
    }
    switch (n->tipe) {
        case NILAI_KOSONG:
            fprintf(out, "Kosong");
            break;
        case NILAI_BOOL:
            fprintf(out, "%s", n->as.boolean ? "Benar" : "Salah");
            break;
        case NILAI_BULAT:
            fprintf(out, "%lld", n->as.bulat);
            break;
        case NILAI_DESIMAL:
            fprintf(out, "%g", n->as.desimal);
            break;
        case NILAI_TEKS:
            if (mode_repr) {
                fprintf(out, "\"%s\"", n->as.teks.data);
            } else {
                fprintf(out, "%s", n->as.teks.data);
            }
            break;
        case NILAI_DAFTAR:
            fprintf(out, "[");
            for (size_t i = 0; i < n->as.daftar.jumlah; i++) {
                if (i > 0) fprintf(out, ", ");
                cetak_nilai(n->as.daftar.item[i], out, true);
            }
            fprintf(out, "]");
            break;
        case NILAI_KAMUS: {
            fprintf(out, "{");
            bool pertama = true;
            for (size_t i = 0; i < n->as.kamus.kapasitas; i++) {
                EntriKamus *e = &n->as.kamus.entri[i];
                if (e->terisi && !e->dihapus) {
                    if (!pertama) fprintf(out, ", ");
                    pertama = false;
                    cetak_nilai(e->kunci, out, true);
                    fprintf(out, ": ");
                    cetak_nilai(e->nilai, out, true);
                }
            }
            fprintf(out, "}");
            break;
        }
        case NILAI_FUNGSI:
            fprintf(out, "<fungsi %s>", n->as.fungsi.nama);
            break;
        case NILAI_FUNGSI_BAWAAN:
            fprintf(out, "<fungsi_bawaan %s>", n->as.bawaan.nama);
            break;
        case NILAI_KELAS:
            fprintf(out, "<kelas %s>", n->as.kelas.nama);
            break;
        case NILAI_INSTANS:
            fprintf(out, "<instans %s>", n->as.instans.kelas->as.kelas.nama);
            break;
    }
}

char *nilai_ke_string(const Nilai *n) {
    if (!n) return salin_str("Kosong", 6);
    if (n->tipe == NILAI_TEKS) {
        return salin_str(n->as.teks.data, n->as.teks.panjang);
    }
    char buf[128];
    switch (n->tipe) {
        case NILAI_KOSONG:  return salin_str("Kosong", 6);
        case NILAI_BOOL:    return n->as.boolean ? salin_str("Benar", 5) : salin_str("Salah", 5);
        case NILAI_BULAT:
            snprintf(buf, sizeof(buf), "%lld", n->as.bulat);
            return salin_str(buf, strlen(buf));
        case NILAI_DESIMAL:
            snprintf(buf, sizeof(buf), "%g", n->as.desimal);
            return salin_str(buf, strlen(buf));
        case NILAI_FUNGSI:
            snprintf(buf, sizeof(buf), "<fungsi %.90s>", n->as.fungsi.nama);
            return salin_str(buf, strlen(buf));
        case NILAI_KELAS:
            snprintf(buf, sizeof(buf), "<kelas %.90s>", n->as.kelas.nama);
            return salin_str(buf, strlen(buf));
        default:
            return salin_str("<objek>", 7);
    }
}

/* ==========================================================
 * OPERASI DAFTAR (LIST)
 * ========================================================== */
void daftar_tambah(Nilai *daftar, Nilai *item) {
    if (!daftar || daftar->tipe != NILAI_DAFTAR) return;
    if (daftar->as.daftar.jumlah >= daftar->as.daftar.kapasitas) {
        daftar->as.daftar.kapasitas *= 2;
        daftar->as.daftar.item = (Nilai **)realloc(
            daftar->as.daftar.item,
            daftar->as.daftar.kapasitas * sizeof(Nilai *)
        );
    }
    daftar->as.daftar.item[daftar->as.daftar.jumlah++] = tambah_ref(item);
}

Nilai *daftar_ambil(const Nilai *daftar, long long indeks) {
    if (!daftar || daftar->tipe != NILAI_DAFTAR) return NULL;
    long long jumlah = (long long)daftar->as.daftar.jumlah;
    if (indeks < 0) indeks += jumlah;
    if (indeks < 0 || indeks >= jumlah) return NULL;
    return daftar->as.daftar.item[indeks];
}

bool daftar_setel(Nilai *daftar, long long indeks, Nilai *item) {
    if (!daftar || daftar->tipe != NILAI_DAFTAR) return false;
    long long jumlah = (long long)daftar->as.daftar.jumlah;
    if (indeks < 0) indeks += jumlah;
    if (indeks < 0 || indeks >= jumlah) return false;
    lepas_ref(daftar->as.daftar.item[indeks]);
    daftar->as.daftar.item[indeks] = tambah_ref(item);
    return true;
}

Nilai *daftar_hapus_akhir(Nilai *daftar) {
    if (!daftar || daftar->tipe != NILAI_DAFTAR || daftar->as.daftar.jumlah == 0) {
        return NULL;
    }
    daftar->as.daftar.jumlah--;
    return daftar->as.daftar.item[daftar->as.daftar.jumlah];
}

/* ==========================================================
 * OPERASI KAMUS (DICTIONARY / HASH TABLE)
 * ========================================================== */
static EntriKamus *cari_slot_kamus(EntriKamus *entri, size_t kapasitas, const Nilai *kunci) {
    uint64_t h = nilai_hash(kunci);
    size_t idx = (size_t)(h & (kapasitas - 1));
    EntriKamus *tombstone = NULL;

    for (;;) {
        EntriKamus *e = &entri[idx];
        if (!e->terisi) {
            if (e->dihapus) {
                if (!tombstone) tombstone = e;
            } else {
                return tombstone ? tombstone : e;
            }
        } else if (nilai_sama(e->kunci, kunci)) {
            return e;
        }
        idx = (idx + 1) & (kapasitas - 1);
    }
}

static void perbesar_kamus(Nilai *kamus) {
    size_t kap_lama = kamus->as.kamus.kapasitas;
    EntriKamus *entri_lama = kamus->as.kamus.entri;

    size_t kap_baru = kap_lama * 2;
    EntriKamus *entri_baru = (EntriKamus *)calloc(kap_baru, sizeof(EntriKamus));

    kamus->as.kamus.kapasitas = kap_baru;
    kamus->as.kamus.entri = entri_baru;
    kamus->as.kamus.jumlah = 0;

    for (size_t i = 0; i < kap_lama; i++) {
        if (entri_lama[i].terisi && !entri_lama[i].dihapus) {
            EntriKamus *dest = cari_slot_kamus(entri_baru, kap_baru, entri_lama[i].kunci);
            dest->kunci = entri_lama[i].kunci;
            dest->nilai = entri_lama[i].nilai;
            dest->terisi = true;
            dest->dihapus = false;
            kamus->as.kamus.jumlah++;
        }
    }
    free(entri_lama);
}

void kamus_setel(Nilai *kamus, Nilai *kunci, Nilai *nilai) {
    if (!kamus || kamus->tipe != NILAI_KAMUS || !kunci) return;
    if ((kamus->as.kamus.jumlah + 1) * 4 >= kamus->as.kamus.kapasitas * 3) {
        perbesar_kamus(kamus);
    }
    EntriKamus *slot = cari_slot_kamus(kamus->as.kamus.entri, kamus->as.kamus.kapasitas, kunci);
    if (!slot->terisi) {
        slot->kunci = tambah_ref(kunci);
        slot->nilai = tambah_ref(nilai);
        slot->terisi = true;
        slot->dihapus = false;
        kamus->as.kamus.jumlah++;
    } else {
        lepas_ref(slot->nilai);
        slot->nilai = tambah_ref(nilai);
    }
}

Nilai *kamus_ambil(const Nilai *kamus, const Nilai *kunci) {
    if (!kamus || kamus->tipe != NILAI_KAMUS || !kunci || kamus->as.kamus.jumlah == 0) {
        return NULL;
    }
    EntriKamus *slot = cari_slot_kamus(kamus->as.kamus.entri, kamus->as.kamus.kapasitas, kunci);
    return (slot->terisi && !slot->dihapus) ? slot->nilai : NULL;
}

bool kamus_ada(const Nilai *kamus, const Nilai *kunci) {
    return kamus_ambil(kamus, kunci) != NULL;
}

bool kamus_hapus(Nilai *kamus, const Nilai *kunci) {
    if (!kamus || kamus->tipe != NILAI_KAMUS || !kunci || kamus->as.kamus.jumlah == 0) {
        return false;
    }
    EntriKamus *slot = cari_slot_kamus(kamus->as.kamus.entri, kamus->as.kamus.kapasitas, kunci);
    if (!slot->terisi || slot->dihapus) return false;

    lepas_ref(slot->kunci);
    lepas_ref(slot->nilai);
    slot->kunci = NULL;
    slot->nilai = NULL;
    slot->terisi = false;
    slot->dihapus = true;
    kamus->as.kamus.jumlah--;
    return true;
}
