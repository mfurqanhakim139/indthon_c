#ifndef LEXER_H
#define LEXER_H

#include "indthon.h"

typedef enum {
    /* Token Struktur & Akhir */
    TOKEN_EOF = 0,
    TOKEN_BARIS_BARU,
    TOKEN_INDENT,
    TOKEN_DEDENT,
    TOKEN_ERROR,

    /* Literal & Identifier */
    TOKEN_IDENT,
    TOKEN_BULAT,
    TOKEN_DESIMAL,
    TOKEN_TEKS,

    /* Kata Kunci Nilai & Logika */
    TOKEN_KOSONG,       /* Kosong */
    TOKEN_BENAR,        /* Benar */
    TOKEN_SALAH,        /* Salah */
    TOKEN_DAN,          /* dan */
    TOKEN_ATAU,         /* atau */
    TOKEN_BUKAN,        /* bukan */
    TOKEN_ADALAH,       /* adalah */
    TOKEN_DALAM,        /* dalam */

    /* Kata Kunci Kontrol Alur & Fungsi/Kelas */
    TOKEN_JIKA,         /* jika */
    TOKEN_SELAIN_JIKA,  /* selain_jika */
    TOKEN_LAINNYA,      /* lainnya */
    TOKEN_UNTUK,        /* untuk */
    TOKEN_SELAMA,       /* selama */
    TOKEN_HENTI,        /* henti */
    TOKEN_LANJUT,       /* lanjut */
    TOKEN_LEWATI,       /* lewati */
    TOKEN_FUNGSI,       /* fungsi */
    TOKEN_KEMBALIKAN,   /* kembalikan */
    TOKEN_LAMBDA,       /* lambda */
    TOKEN_KELAS,        /* kelas */
    TOKEN_COBA,         /* coba */
    TOKEN_TANGKAP,      /* tangkap */
    TOKEN_AKHIRNYA,     /* akhirnya */
    TOKEN_BANGKITKAN,   /* bangkitkan */
    TOKEN_IMPOR,        /* impor */
    TOKEN_DARI,         /* dari */
    TOKEN_SEBAGAI,      /* sebagai */
    TOKEN_GLOBAL,       /* global */
    TOKEN_NONLOKAL,     /* nonlokal */

    /* Operator Aritmetika & Penugasan */
    TOKEN_TAMBAH,           /* + */
    TOKEN_KURANG,           /* - */
    TOKEN_KALI,             /* * */
    TOKEN_BAGI,             /* / */
    TOKEN_BAGI_BULAT,       /* // */
    TOKEN_MODULO,           /* % */
    TOKEN_PANGKAT,          /* ** */
    TOKEN_SAMA_DENGAN,      /* = */
    TOKEN_TAMBAH_SAMA,      /* += */
    TOKEN_KURANG_SAMA,      /* -= */
    TOKEN_KALI_SAMA,        /* *= */
    TOKEN_BAGI_SAMA,        /* /= */
    TOKEN_BAGI_BULAT_SAMA,  /* //= */
    TOKEN_MODULO_SAMA,      /* %= */
    TOKEN_PANGKAT_SAMA,     /* **= */

    /* Operator Perbandingan */
    TOKEN_SAMA_SAMA,        /* == */
    TOKEN_TIDAK_SAMA,       /* != */
    TOKEN_KURANG_DARI,      /* < */
    TOKEN_LEBIH_DARI,       /* > */
    TOKEN_KURANG_SAMA_DGN,  /* <= */
    TOKEN_LEBIH_SAMA_DGN,   /* >= */

    /* Pembatas & Tanda Baca */
    TOKEN_KURUNG_BUKA,      /* ( */
    TOKEN_KURUNG_TUTUP,     /* ) */
    TOKEN_SIKU_BUKA,        /* [ */
    TOKEN_SIKU_TUTUP,       /* ] */
    TOKEN_KURAWAL_BUKA,     /* { */
    TOKEN_KURAWAL_TUTUP,    /* } */
    TOKEN_KOMA,             /* , */
    TOKEN_TITIK_DUA,        /* : */
    TOKEN_TITIK,            /* . */
    TOKEN_TITIK_KOMA,       /* ; */
    TOKEN_PANAH             /* -> */
} TipeToken;

typedef struct {
    TipeToken tipe;
    char *lexeme;
    long long nilai_bulat;
    double nilai_desimal;
    int baris;
    int kolom;
} Token;

typedef struct {
    Token *data;
    size_t jumlah;
    size_t kapasitas;
} DaftarToken;

/* Fungsi Utama Lexer */
DaftarToken tokenisasi_sumber(const char *sumber, const char *nama_file, bool *sukses);
void bebas_daftar_token(DaftarToken *daftar);
const char *nama_tipe_token(TipeToken tipe);

#endif /* LEXER_H */
