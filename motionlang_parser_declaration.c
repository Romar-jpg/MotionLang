#include "motionlang_parser.h"

/*
 * declaration_stmt
 *   = storage data_type declaration_list ";"
 *
 * declaration_list
 *   = decl_item { "," decl_item }
 */

static int parse_storage(Parser *parser, SemanticStorage *out_storage) {
    if (match(parser, TOKEN_HOLD)) {
        *out_storage = SEM_STORAGE_HOLD;
        return 1;
    }
    if (match(parser, TOKEN_FIXED)) {
        *out_storage = SEM_STORAGE_FIXED;
        return 1;
    }

    syntax_error(parser, "Expected 'hold' or 'fixed' before declaration.");
    return 0;
}

static int parse_data_type(Parser *parser, SemanticType *out_type, int *out_is_array) {
    if (check(parser, TOKEN_NUM) ||
        check(parser, TOKEN_DEC) ||
        check(parser, TOKEN_CHAR) ||
        check(parser, TOKEN_FLAG) ||
        check(parser, TOKEN_TEXT)) {
        Token type_tok = advance(parser);
        *out_type = semantic_type_from_token(type_tok.type);
        *out_is_array = 0;
        return 1;
    }

    if (match(parser, TOKEN_STASH)) {
        *out_type = SEM_TYPE_STASH;
        *out_is_array = 1;

        if (match(parser, TOKEN_LBRACKET)) {
            if (!consume(parser, TOKEN_INTEGER_LITERAL,
                         "Expected an integer array size after '['.")) {
                return 0;
            }
            if (!consume(parser, TOKEN_RBRACKET,
                         "Expected ']' after array size.")) {
                return 0;
            }
        }

        /* MotionLang also permits "stash num name[size]". */
        if (check(parser, TOKEN_NUM) || check(parser, TOKEN_DEC) ||
            check(parser, TOKEN_CHAR) || check(parser, TOKEN_FLAG) ||
            check(parser, TOKEN_TEXT)) {
            Token elem_tok = advance(parser);
            *out_type = semantic_type_from_token(elem_tok.type);
        }
        return 1;
    }

    *out_type = SEM_TYPE_ERROR;
    *out_is_array = 0;
    syntax_error(parser,
                 "Expected a data type: num, dec, char, flag, text, or stash.");
    return 0;
}

static void parse_decl_item(Parser *parser, SemanticStorage storage,
                            SemanticType data_type, int base_is_array) {
    Token id_tok = peek(parser);
    int item_is_array = base_is_array;
    int has_init = 0;
    SemanticType init_type = SEM_TYPE_ERROR;

    if (!consume(parser, TOKEN_IDENTIFIER,
                 "Expected an identifier in the declaration list.")) {
        return;
    }

    /* Array declarations may use name[size] after the identifier. */
    if (match(parser, TOKEN_LBRACKET)) {
        item_is_array = 1;
        if (!consume(parser, TOKEN_INTEGER_LITERAL,
                     "Expected an integer array size after '['.")) {
            return;
        }
        consume(parser, TOKEN_RBRACKET, "Expected ']' after array size.");
        if (parser->panic_mode) {
            return;
        }
    }

    if (match(parser, TOKEN_ASSIGN)) {
        has_init = 1;
        init_type = parse_expr(parser);
        if (parser->panic_mode) {
            return;
        }
    }

    if (parser->semantic) {
        int declared = semantic_declare(parser->semantic, id_tok.lexeme,
                                        data_type, storage, item_is_array,
                                        id_tok.line, id_tok.column);

        if (declared && has_init) {
            semantic_assign(parser->semantic, id_tok.lexeme, init_type,
                            1, id_tok.line, id_tok.column);
        }
    }
}

static void parse_declaration_list(Parser *parser, SemanticStorage storage,
                                   SemanticType data_type, int is_array) {
    parse_decl_item(parser, storage, data_type, is_array);

    while (!parser->panic_mode && match(parser, TOKEN_COMMA)) {
        parse_decl_item(parser, storage, data_type, is_array);
    }
}

void parse_declaration_stmt(Parser *parser) {
    SemanticStorage storage = SEM_STORAGE_HOLD;
    SemanticType data_type = SEM_TYPE_ERROR;
    int is_array = 0;

    if (!parse_storage(parser, &storage) || parser->panic_mode) return;
    if (!parse_data_type(parser, &data_type, &is_array) || parser->panic_mode) return;

    parse_declaration_list(parser, storage, data_type, is_array);
    if (!parser->panic_mode) {
        consume(parser, TOKEN_SEMICOLON,
                "Expected ';' at the end of declaration.");
    }
}

void parse_routine_decl(Parser *parser) {
    Token routine_tok;
    int entered_scope = 0;

    if (!consume(parser, TOKEN_ROUTINE,
                 "Expected 'routine' at the start of declaration.")) {
        return;
    }

    routine_tok = peek(parser);
    if (!consume(parser, TOKEN_IDENTIFIER, "Expected routine name.")) {
        return;
    }

    if (parser->semantic) {
        semantic_declare(parser->semantic, routine_tok.lexeme,
                         SEM_TYPE_NUM, SEM_STORAGE_FIXED, 0,
                         routine_tok.line, routine_tok.column);
    }

    if (!consume(parser, TOKEN_LPAREN,
                 "Expected '(' after routine name.")) {
        return;
    }

    if (parser->semantic) {
        entered_scope = semantic_enter_scope(parser->semantic);
    }

    if (!check(parser, TOKEN_RPAREN)) {
        do {
            SemanticType param_type = SEM_TYPE_ERROR;
            int param_is_array = 0;
            Token param_tok;

            if (!parse_data_type(parser, &param_type, &param_is_array) ||
                parser->panic_mode) {
                if (entered_scope) semantic_leave_scope(parser->semantic);
                return;
            }

            param_tok = peek(parser);
            if (!consume(parser, TOKEN_IDENTIFIER,
                         "Expected parameter name.")) {
                if (entered_scope) semantic_leave_scope(parser->semantic);
                return;
            }

            if (parser->semantic) {
                if (semantic_declare(parser->semantic, param_tok.lexeme,
                                     param_type, SEM_STORAGE_HOLD, param_is_array,
                                     param_tok.line, param_tok.column)) {
                    semantic_assign(parser->semantic, param_tok.lexeme,
                                    param_type, 1,
                                    param_tok.line, param_tok.column);
                }
            }
        } while (match(parser, TOKEN_COMMA));
    }

    if (!consume(parser, TOKEN_RPAREN,
                 "Expected ')' after routine parameters.")) {
        if (entered_scope) semantic_leave_scope(parser->semantic);
        return;
    }

    parse_block(parser);

    if (entered_scope) {
        semantic_leave_scope(parser->semantic);
    }
}
