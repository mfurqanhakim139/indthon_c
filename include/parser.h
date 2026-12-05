#ifndef PARSER_H
#define PARSER_H

#include "indthon.h"
#include "lexer.h"
#include "ast.h"

typedef struct {
    const Token *tokens;
    size_t jumlah;
    size_t pos;
    const char *nama_file;
    bool ada_error;
    int kedalaman_loop;
    int kedalaman_fungsi;
} KonteksParser;

/* Fungsi Utama Parser */
NodeAST *urai_program(const DaftarToken *daftar, const char *nama_file, bool *sukses);
NodeAST *urai_ekspresi_tunggal(const DaftarToken *daftar, const char *nama_file, bool *sukses);

#endif /* PARSER_H */
