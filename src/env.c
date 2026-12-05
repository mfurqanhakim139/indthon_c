#include "env.h"

/* ==========================================================
 * FUNGSI BANTU INTERNAL (HASH & ALOKASI)
 * ========================================================== */
static uint64_t hash_nama_simbol(const char *s) {
    uint64_t hash = 14695981039346656037ULL;
    for (const unsigned char *p = (const unsigned char *)s; *p != '\0'; p++) {
        hash ^= (uint64_t)(*p);
        hash *= 1099511628211ULL;
    }
    return hash;
}

static char *duplikat_nama(const char *s) {
    size_t len = strlen(s);
    char *buf = (char *)malloc(len + 1);
    if (!buf) {
        fprintf(stderr, "[FATAL] Kehabisan memori saat menyalin nama variabel.\n");
        exit(1);
    }
    memcpy(buf, s, len + 1);
    return buf;
}

static void atur_pesan_error(char **pesan_error, const char *teks) {
    if (!pesan_error) return;
    free(*pesan_error);
    *pesan_error = duplikat_nama(teks);
}

static EntriSimbol *cari_slot_simbol(EntriSimbol *entri, size_t kapasitas,
                                     const char *nama, uint64_t hash) {
    size_t idx = (size_t)(hash & (kapasitas - 1));
    EntriSimbol *tombstone = NULL;

    for (;;) {
        EntriSimbol *e = &entri[idx];
        if (!e->terisi) {
            if (e->dihapus) {
                if (!tombstone) tombstone = e;
            } else {
                return tombstone ? tombstone : e;
            }
        } else if (e->hash == hash && strcmp(e->nama, nama) == 0) {
            return e;
        }
        idx = (idx + 1) & (kapasitas - 1);
    }
}

static void perbesar_tabel_simbol(Lingkungan *env) {
    size_t kap_lama = env->kapasitas;
    EntriSimbol *entri_lama = env->entri;

    size_t kap_baru = kap_lama * 2;
    EntriSimbol *entri_baru = (EntriSimbol *)calloc(kap_baru, sizeof(EntriSimbol));
    if (!entri_baru) {
        fprintf(stderr, "[FATAL] Kehabisan memori saat memperbesar tabel simbol.\n");
        exit(1);
    }

    env->kapasitas = kap_baru;
    env->entri = entri_baru;
    env->jumlah = 0;

    for (size_t i = 0; i < kap_lama; i++) {
        EntriSimbol *lama = &entri_lama[i];
        if (lama->terisi && !lama->dihapus) {
            EntriSimbol *dest = cari_slot_simbol(entri_baru, kap_baru, lama->nama, lama->hash);
            *dest = *lama;
            env->jumlah++;
        }
    }
    free(entri_lama);
}

static EntriSimbol *dapatkan_atau_buat_slot(Lingkungan *env, const char *nama) {
    if ((env->jumlah + 1) * 4 >= env->kapasitas * 3) {
        perbesar_tabel_simbol(env);
    }
    uint64_t h = hash_nama_simbol(nama);
    EntriSimbol *slot = cari_slot_simbol(env->entri, env->kapasitas, nama, h);
    if (!slot->terisi) {
        slot->nama = duplikat_nama(nama);
        slot->hash = h;
        slot->nilai = NULL;
        slot->terisi = true;
        slot->dihapus = false;
        slot->adalah_global = false;
        slot->adalah_nonlokal = false;
        env->jumlah++;
    }
    return slot;
}

static EntriSimbol *cari_entri_aktif(const Lingkungan *env, const char *nama) {
    if (!env || env->kapasitas == 0) return NULL;
    uint64_t h = hash_nama_simbol(nama);
    EntriSimbol *slot = cari_slot_simbol(env->entri, env->kapasitas, nama, h);
    return (slot->terisi && !slot->dihapus) ? slot : NULL;
}

/* ==========================================================
 * MANAJEMEN SIKLUS HIDUP LINGKUNGAN
 * ========================================================== */
Lingkungan *buat_lingkungan(Lingkungan *induk) {
    Lingkungan *env = (Lingkungan *)calloc(1, sizeof(Lingkungan));
    if (!env) {
        fprintf(stderr, "[FATAL] Kehabisan memori saat membuat lingkungan.\n");
        exit(1);
    }
    env->induk = tambah_ref_lingkungan(induk);
    env->ref_count = 1;
    env->kapasitas = 16;
    env->jumlah = 0;
    env->entri = (EntriSimbol *)calloc(env->kapasitas, sizeof(EntriSimbol));
    if (!env->entri) {
        fprintf(stderr, "[FATAL] Kehabisan memori untuk entri lingkungan.\n");
        exit(1);
    }
    return env;
}

Lingkungan *tambah_ref_lingkungan(Lingkungan *env) {
    if (env) {
        env->ref_count++;
    }
    return env;
}

void lepas_ref_lingkungan(Lingkungan *env) {
    while (env) {
        env->ref_count--;
        if (env->ref_count > 0) {
            return;
        }

        Lingkungan *induk = env->induk;
        for (size_t i = 0; i < env->kapasitas; i++) {
            EntriSimbol *e = &env->entri[i];
            if (e->terisi && !e->dihapus) {
                free(e->nama);
                lepas_ref(e->nilai);
            }
        }
        free(env->entri);
        free(env);

        env = induk;
    }
}

Lingkungan *akar_lingkungan(Lingkungan *env) {
    if (!env) return NULL;
    Lingkungan *curr = env;
    while (curr->induk != NULL) {
        curr = curr->induk;
    }
    return curr;
}

/* ==========================================================
 * PENCARIAN & PENETAPAN VARIABEL (LEXICAL SCOPING)
 * ========================================================== */
static Lingkungan *cari_lingkup_nonlokal(Lingkungan *env, const char *nama) {
    if (!env) return NULL;
    Lingkungan *curr = env->induk;
    while (curr != NULL && curr->induk != NULL) {
        EntriSimbol *e = cari_entri_aktif(curr, nama);
        if (e && !e->adalah_global && !e->adalah_nonlokal && e->nilai != NULL) {
            return curr;
        }
        curr = curr->induk;
    }
    return NULL;
}

Nilai *ambil_variabel_lokal(Lingkungan *env, const char *nama) {
    EntriSimbol *e = cari_entri_aktif(env, nama);
    if (!e || e->adalah_global || e->adalah_nonlokal) {
        return NULL;
    }
    return e->nilai;
}

Nilai *ambil_variabel(Lingkungan *env, const char *nama) {
    if (!env || !nama) return NULL;

    /* Periksa apakah lingkup aktif memiliki arahan global/nonlokal untuk variabel ini */
    EntriSimbol *lokal = cari_entri_aktif(env, nama);
    if (lokal) {
        if (lokal->adalah_global) {
            return ambil_variabel_lokal(akar_lingkungan(env), nama);
        }
        if (lokal->adalah_nonlokal) {
            Lingkungan *target = cari_lingkup_nonlokal(env, nama);
            return target ? ambil_variabel_lokal(target, nama) : NULL;
        }
        if (lokal->nilai != NULL) {
            return lokal->nilai;
        }
    }

    /* Telusuri rantai lingkup induk (Enclosing -> Global) */
    Lingkungan *curr = env->induk;
    while (curr != NULL) {
        EntriSimbol *e = cari_entri_aktif(curr, nama);
        if (e) {
            if (e->adalah_global) {
                return ambil_variabel_lokal(akar_lingkungan(curr), nama);
            }
            if (!e->adalah_nonlokal && e->nilai != NULL) {
                return e->nilai;
            }
        }
        curr = curr->induk;
    }

    return NULL;
}

bool tetapkan_variabel_lokal(Lingkungan *env, const char *nama, Nilai *nilai) {
    if (!env || !nama) return false;
    EntriSimbol *slot = dapatkan_atau_buat_slot(env, nama);
    slot->adalah_global = false;
    slot->adalah_nonlokal = false;

    tambah_ref(nilai);
    lepas_ref(slot->nilai);
    slot->nilai = nilai;
    return true;
}

bool tetapkan_variabel(Lingkungan *env, const char *nama, Nilai *nilai, char **pesan_error) {
    if (!env || !nama) return false;

    EntriSimbol *lokal = cari_entri_aktif(env, nama);
    if (lokal) {
        if (lokal->adalah_global) {
            return tetapkan_variabel_lokal(akar_lingkungan(env), nama, nilai);
        }
        if (lokal->adalah_nonlokal) {
            Lingkungan *target = cari_lingkup_nonlokal(env, nama);
            if (!target) {
                char buf[160];
                snprintf(buf, sizeof(buf),
                         "Variabel nonlokal '%s' tidak ditemukan pada lingkup fungsi pembungkus.", nama);
                atur_pesan_error(pesan_error, buf);
                return false;
            }
            return tetapkan_variabel_lokal(target, nama, nilai);
        }
    }

    return tetapkan_variabel_lokal(env, nama, nilai);
}

bool hapus_variabel(Lingkungan *env, const char *nama) {
    if (!env || !nama) return false;

    Lingkungan *target = env;
    EntriSimbol *lokal = cari_entri_aktif(env, nama);
    if (lokal) {
        if (lokal->adalah_global) {
            target = akar_lingkungan(env);
        } else if (lokal->adalah_nonlokal) {
            target = cari_lingkup_nonlokal(env, nama);
            if (!target) return false;
        }
    }

    EntriSimbol *slot = cari_entri_aktif(target, nama);
    if (!slot) return false;

    free(slot->nama);
    lepas_ref(slot->nilai);
    slot->nama = NULL;
    slot->nilai = NULL;
    slot->terisi = false;
    slot->dihapus = true;
    slot->adalah_global = false;
    slot->adalah_nonlokal = false;
    target->jumlah--;
    return true;
}

/* ==========================================================
 * DEKLARASI GLOBAL, NONLOKAL, & SALIN MODUL
 * ========================================================== */
bool tandai_global(Lingkungan *env, const char *nama, char **pesan_error) {
    if (!env || !nama) return false;

    /* Pada lingkup akar sendiri, variabel memang sudah global */
    if (env->induk == NULL) {
        return true;
    }

    EntriSimbol *slot = cari_entri_aktif(env, nama);
    if (slot) {
        if (slot->adalah_nonlokal) {
            char buf[160];
            snprintf(buf, sizeof(buf),
                     "Nama '%s' tidak dapat dideklarasikan sebagai 'global' sekaligus 'nonlokal'.", nama);
            atur_pesan_error(pesan_error, buf);
            return false;
        }
        if (!slot->adalah_global && slot->nilai != NULL) {
            char buf[160];
            snprintf(buf, sizeof(buf),
                     "Nama '%s' sudah diberi nilai lokal sebelum deklarasi 'global'.", nama);
            atur_pesan_error(pesan_error, buf);
            return false;
        }
        slot->adalah_global = true;
        return true;
    }

    slot = dapatkan_atau_buat_slot(env, nama);
    slot->adalah_global = true;
    return true;
}

bool tandai_nonlokal(Lingkungan *env, const char *nama, char **pesan_error) {
    if (!env || !nama) return false;

    if (env->induk == NULL) {
        atur_pesan_error(pesan_error, "Deklarasi 'nonlokal' tidak diperbolehkan pada lingkup global.");
        return false;
    }

    EntriSimbol *slot = cari_entri_aktif(env, nama);
    if (slot) {
        if (slot->adalah_global) {
            char buf[160];
            snprintf(buf, sizeof(buf),
                     "Nama '%s' tidak dapat dideklarasikan sebagai 'nonlokal' sekaligus 'global'.", nama);
            atur_pesan_error(pesan_error, buf);
            return false;
        }
        if (!slot->adalah_nonlokal && slot->nilai != NULL) {
            char buf[160];
            snprintf(buf, sizeof(buf),
                     "Nama '%s' sudah diberi nilai lokal sebelum deklarasi 'nonlokal'.", nama);
            atur_pesan_error(pesan_error, buf);
            return false;
        }
    }

    if (!cari_lingkup_nonlokal(env, nama)) {
        char buf[160];
        snprintf(buf, sizeof(buf),
                 "Tidak ditemukan ikatan variabel untuk nonlokal '%s' di lingkup luar.", nama);
        atur_pesan_error(pesan_error, buf);
        return false;
    }

    if (!slot) {
        slot = dapatkan_atau_buat_slot(env, nama);
    }
    slot->adalah_nonlokal = true;
    return true;
}

void salin_simbol_lingkungan(Lingkungan *tujuan, const Lingkungan *sumber) {
    if (!tujuan || !sumber) return;
    for (size_t i = 0; i < sumber->kapasitas; i++) {
        const EntriSimbol *e = &sumber->entri[i];
        if (e->terisi && !e->dihapus && !e->adalah_global && !e->adalah_nonlokal && e->nilai != NULL) {
            /* Abaikan simbol privat berawalan '_' saat impor * */
            if (e->nama[0] == '_') continue;
            tetapkan_variabel_lokal(tujuan, e->nama, e->nilai);
        }
    }
}
