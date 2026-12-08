#include "motionlang_parser.h"

/*
 * Parses an assignment statement:
 * <assignment_stmt> -> <IDENTIFIER> [ "[" <expr> "]" ] = <expr> ;
 */
void parse_assign_stmt(Parser *parser) {
    Token id_tok = peek(parser);
    int is_indexed = 0;
    Token lbrack_tok = id_tok;
    SemanticType idx_type = SEM_TYPE_ERROR;

    // 1. Expect and consume the variable name (<IDENTIFIER>)
    if (!consume(parser, TOKEN_IDENTIFIER,
                 "Expected an identifier at the start of assignment statement.")) {
        recover(parser);
        return;
    }

    // Optional array indexing: identifier[index] = expr;
    if (check(parser, TOKEN_LBRACKET)) {
        is_indexed = 1;
        lbrack_tok = advance(parser);
        idx_type = parse_expr(parser);

        if (parser->panic_mode) {
            recover(parser);
            return;
        }

        if (!consume(parser, TOKEN_RBRACKET,
                     "Expected ']' after array index in assignment statement.")) {
            recover(parser);
            return;
        }
    }

    // 2. Expect and consume the '=' operator (TOKEN_ASSIGN)
    if (!consume(parser, TOKEN_ASSIGN,
                 "Expected '=' after identifier in assignment statement.")) {
        recover(parser);
        return;
    }

    // 3. Parse the right-hand side expression (<expr>) and capture its data type
    SemanticType value_type = parse_expr(parser);

    // If an error happened inside the expression, recover before checking ';'
    if (parser->panic_mode) {
        recover(parser);
        return;
    }

    // 4. Expect and consume the closing semicolon (';')
    if (!consume(parser, TOKEN_SEMICOLON,
                 "Expected ';' at the end of assignment statement.")) {
        recover(parser);
        return;
    }

    // 5. Semantic checks (undeclared variable, array checks, fixed check, type mismatch)
    if (parser->semantic) {
        const SemanticSymbol *sym = semantic_lookup(parser->semantic, id_tok.lexeme);

        if (sym) {
            if (is_indexed) {
                if (!sym->is_array) {
                    semantic_error(parser->semantic, lbrack_tok.line, lbrack_tok.column,
                                   "Cannot index non-array variable '%s'.",
                                   id_tok.lexeme);
                    return;
                }
                if (idx_type != SEM_TYPE_ERROR && idx_type != SEM_TYPE_NUM) {
                    semantic_error(parser->semantic, lbrack_tok.line, lbrack_tok.column,
                                   "Array index must be of type 'num', got '%s'.",
                                   semantic_type_name(idx_type));
                    return;
                }
            } else if (sym->is_array) {
                semantic_error(parser->semantic, id_tok.line, id_tok.column,
                               "Array '%s' must be indexed with '[index]' when assigning.",
                               id_tok.lexeme);
                return;
            }
        }

        semantic_assign(parser->semantic, id_tok.lexeme, value_type,
                        0, id_tok.line, id_tok.column);
    }
}
