#include <stdio.h>
#include "motionlang_parser.h"
#include "motionlang_semantic.h"

int main(int argc, char *argv[]) {
    const char *symbol_file   = (argc > 1) ? argv[1] : "Symbol Table.txt";
    const char *tree_file     = (argc > 2) ? argv[2] : "parse_tree.txt";
    const char *semantic_file = (argc > 3) ? argv[3] : "Semantic_Symbol_Table.txt";

    Parser parser = {0};
    SemanticTable semantic = {0};

    // 1. Initialize Semantic Symbol Table
    if (!semantic_init(&semantic, stderr)) {
        return 1;
    }

    // 2. Load tokens from Symbol Table.txt
    if (!load_tokens_from_symbol_table(symbol_file, &parser)) {
        semantic_destroy(&semantic);
        return 1;
    }

    // 3. Connect SemanticTable and parse_tree.txt stream to Parser
    parser.semantic = &semantic;
    parser.tree_out = fopen(tree_file, "w");
    if (!parser.tree_out) {
        fprintf(stderr, "Warning: Could not open '%s' for parse tree output.\n", tree_file);
    }

    printf("Loaded %d tokens from '%s'. Starting syntax & semantic analysis...\n",
           parser.count, symbol_file);

    // 4. Run Recursive Descent Parser (with inline semantic hooks)
    parse_program(&parser);

    if (parser.tree_out) {
        fclose(parser.tree_out);
        parser.tree_out = NULL;
        printf("Parse tree written to '%s'.\n", tree_file);
    }

    // 5. Abort semantic reporting if syntax errors were found
    if (parser.error_count > 0) {
        fprintf(stderr,
                "Syntax analysis completed with %d syntax error(s). Semantic export skipped.\n",
                parser.error_count);
        free_parser(&parser);
        semantic_destroy(&semantic);
        return 1;
    }

    printf("Syntax analysis successful! 0 syntax errors found.\n");

    // 6. Finalize global unused-variable warnings & export Semantic_Symbol_Table.txt
    semantic_check_unused(&semantic);
    if (!semantic_export(&semantic, semantic_file)) {
        free_parser(&parser);
        semantic_destroy(&semantic);
        return 1;
    }

    if (semantic.symbol_count == 0) {
        printf("Semantic analysis notice: 0 symbols registered (awaiting teammate semantic hooks). Exported '%s'.\n",
               semantic_file);
    } else {
        printf("Semantic analysis complete! Exported '%s' (%d error(s), %d warning(s)).\n",
               semantic_file, semantic.error_count, semantic.warning_count);
    }

    int failed = (semantic.error_count > 0);
    free_parser(&parser);
    semantic_destroy(&semantic);
    return failed ? 1 : 0;
}