/* Standalone lexer driver: NUL-separated sources on stdin, one block each. */
#include "p8_lex.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(void)
{
    static char in[1 << 22];
    const size_t n = fread(in, 1, sizeof in - 1, stdin);
    for (size_t at = 0; at < n; at += strlen(in + at) + 1) {
        /* An exact copy, so that a read past the end is caught. */
        const size_t length = strlen(in + at);
        char *source = malloc(length ? length : 1);
        memcpy(source, in + at, length);
        P8Tokens tokens;
        P8Error err;
        if (p8_lex(source, length, &tokens, &err)) {
            printf("error %u %u %s\n", err.line, err.col, err.message);
        } else {
            for (size_t i = 0; i < tokens.count; ++i) {
                const P8Token *t = &tokens.token[i];
                printf("%s %u %u %u %u %u ", p8_kind_name(t->kind), t->line, t->col,
                       t->flags, t->start, t->length);
                if (t->kind == P8T_NUMBER) printf("%08x", t->value);
                else if (t->kind == P8T_NAME || t->kind == P8T_STRING)
                    for (uint32_t j = 0; j < t->size; ++j)
                        printf("%02x", (unsigned char)tokens.pool[t->value + j]);
                putchar('\n');
            }
            p8_tokens_free(&tokens);
        }
        puts("");
        free(source);
    }
    return 0;
}
