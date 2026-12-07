#include <stdio.h>
#include "motionlang_parser.h"
#include "motionlang_semantic.h"

int main(int argc, char *argv[]) {
    const char *symbol_file = (argc > 1) ? argv[1] : "Symbol Table.txt";
    const char *output_file = (argc > 2) ? argv[2] : "Semantic_Symbol_Table.txt";
    Parser parser = {0};
    SemanticTable semantic = {0};
    int failed;
    int hooks_pending;

    /*Initialize the semantic state and load lexer output */
    if (!semantic_init(&semantic, stderr)) {
        return 1;
    }
    if (!load_tokens_from_symbol_table(symbol_file, &parser)) {
        semantic_destroy(&semantic);
        return 1;
    }

    printf("Loaded %d tokens from '%s'. Checking syntax before semantic analysis...\n",
           parser.count, symbol_file);

    /*Skip semantic processing when syntax parsing fails */
    parse_program(&parser);
    if (parser.error_count > 0) {
        fprintf(stderr,
                "Semantic analysis skipped because the input contains syntax errors.\n");
        free_parser(&parser);
        semantic_destroy(&semantic);
        return 1;
    }

    /*Report, export, and release analysis state */
    hooks_pending = semantic.symbol_count == 0;
    if (hooks_pending) {
        fprintf(stderr,
                "[Semantic Notice] No symbols were registered. The parser statement and expression modules still need semantic hooks.\n");
    }

    semantic_check_unused(&semantic);
    if (!semantic_export(&semantic, output_file)) {
        free_parser(&parser);
        semantic_destroy(&semantic);
        return 1;
    }

    if (hooks_pending) {
        printf("Placeholder symbol table written to '%s'; semantic analysis is incomplete.\n",
               output_file);
    } else {
        printf("Semantic symbol table written to '%s'. Found %d semantic error(s) and %d warning(s).\n",
               output_file, semantic.error_count, semantic.warning_count);
    }
    failed = semantic.error_count > 0;
    free_parser(&parser);
    semantic_destroy(&semantic);
    return failed ? 1 : (hooks_pending ? 2 : 0);
}
