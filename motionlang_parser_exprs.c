#include "motionlang_parser.h"
#include "motionlang_tokens.h"
#include "motionlang_semantic.h"

// Helper to compare strings without <string.h>
static int lexeme_equals(const char *a, const char *b) {
    if (!a || !b) return 0;
    int i = 0;
    while (a[i] != '\0' && b[i] != '\0') {
        if (a[i] != b[i]) return 0;
        i++;
    }
    return a[i] == b[i];
}

// -------------------------------------------------------------------------
// <expr> -> <or_expr>
// -------------------------------------------------------------------------
SemanticType parse_expr(Parser *parser) {
    return parse_or_expr(parser);
}

// -------------------------------------------------------------------------
// parse_or_expr: logical OR, Left-associative
// -------------------------------------------------------------------------
SemanticType parse_or_expr(Parser *parser) {
    SemanticType left = parse_and_expr(parser);

    while (check(parser, TOKEN_OR)) {
        Token op = advance(parser);
        SemanticType right = parse_and_expr(parser);
        left = semantic_binary_type(parser->sem_table, op.type, left, right, op.line, op.column);
    }

    return left;
}

// -------------------------------------------------------------------------
// parse_and_expr: logical AND, Left-associative
// -------------------------------------------------------------------------
SemanticType parse_and_expr(Parser *parser) {
    SemanticType left = parse_rel_expr(parser);

    while (check(parser, TOKEN_AND)) {
        Token op = advance(parser);
        SemanticType right = parse_rel_expr(parser);
        left = semantic_binary_type(parser->sem_table, op.type, left, right, op.line, op.column);
    }

    return left;
}

// -------------------------------------------------------------------------
// parse_rel_expr: relational / comparison
// Non-associative: <rel_expr> -> <add_expr> [ <relational_op> <add_expr> ]
// -------------------------------------------------------------------------
SemanticType parse_rel_expr(Parser *parser) {
    SemanticType left = parse_add_expr(parser);

    if (check(parser, TOKEN_EQUAL)          ||
        check(parser, TOKEN_NOT_EQUAL)      ||
        check(parser, TOKEN_LESS)           ||
        check(parser, TOKEN_GREATER)        ||
        check(parser, TOKEN_LESS_EQUAL)     ||
        check(parser, TOKEN_GREATER_EQUAL)) {
        Token op = advance(parser);
        SemanticType right = parse_add_expr(parser);
        left = semantic_binary_type(parser->sem_table, op.type, left, right, op.line, op.column);
    }

    return left;
}

// -------------------------------------------------------------------------
// parse_add_expr: additive, Left-associative
// -------------------------------------------------------------------------
SemanticType parse_add_expr(Parser *parser) {
    SemanticType left = parse_mul_expr(parser);

    while (check(parser, TOKEN_PLUS) || check(parser, TOKEN_MINUS)) {
        Token op = advance(parser);
        SemanticType right = parse_mul_expr(parser);
        left = semantic_binary_type(parser->sem_table, op.type, left, right, op.line, op.column);
    }

    return left;
}

// -------------------------------------------------------------------------
// parse_mul_expr: multiplicative, Left-associative
// -------------------------------------------------------------------------
SemanticType parse_mul_expr(Parser *parser) {
    SemanticType left = parse_unary(parser);

    while (check(parser, TOKEN_STAR)    ||
           check(parser, TOKEN_SLASH)   ||
           check(parser, TOKEN_DIV_OP)  ||
           check(parser, TOKEN_MODULO)) {
        Token op = advance(parser);
        SemanticType right = parse_unary(parser);
        left = semantic_binary_type(parser->sem_table, op.type, left, right, op.line, op.column);
    }

    return left;
}

// -------------------------------------------------------------------------
// parse_unary: unary NOT and unary minus, Right-associative
// -------------------------------------------------------------------------
SemanticType parse_unary(Parser *parser) {
    if (check(parser, TOKEN_NOT) || check(parser, TOKEN_MINUS)) {
        Token op = advance(parser);
        SemanticType operand = parse_unary(parser);
        return semantic_unary_type(parser->sem_table, op.type, operand, op.line, op.column);
    }

    return parse_exponent_expr(parser);
}

// -------------------------------------------------------------------------
// parse_exponent_expr: exponentiation, ^ is right-associative
// <exponent_expr> -> <primary> [ "^" <unary> ]
// -------------------------------------------------------------------------
SemanticType parse_exponent_expr(Parser *parser) {
    SemanticType base = parse_primary(parser);

    if (check(parser, TOKEN_CARET)) {
        Token op = advance(parser);
        SemanticType exp = parse_unary(parser);
        return semantic_binary_type(parser->sem_table, op.type, base, exp, op.line, op.column);
    }

    return base;
}

// -------------------------------------------------------------------------
// parse_primary: highest level. Handles literals, identifiers, and ( expr ).
// -------------------------------------------------------------------------
SemanticType parse_primary(Parser *parser) {
    // Integer literal
    if (check(parser, TOKEN_INTEGER_LITERAL)) {
        Token tok = advance(parser);
        return semantic_type_from_token(tok.type);
    }

    // Decimal literal
    if (check(parser, TOKEN_DECIMAL_LITERAL)) {
        Token tok = advance(parser);
        return semantic_type_from_token(tok.type);
    }

    // String literal: " STRING_LITERAL "
    if (check(parser, TOKEN_DOUBLE_QUOTE)) {
        advance(parser);
        if (check(parser, TOKEN_STRING_LITERAL)) {
            Token str_tok = advance(parser);
            consume(parser, TOKEN_DOUBLE_QUOTE, "Expected closing double quote after string literal.");
            return semantic_type_from_token(str_tok.type);
        } else {
            syntax_error(parser, "Expected string literal inside double quotes.");
            return SEM_TYPE_ERROR;
        }
    }

    // Char literal: ' CHAR_LITERAL '
    if (check(parser, TOKEN_SINGLE_QUOTE)) {
        advance(parser);
        if (check(parser, TOKEN_CHAR_LITERAL)) {
            Token char_tok = advance(parser);
            consume(parser, TOKEN_SINGLE_QUOTE, "Expected closing single quote after char literal.");
            return semantic_type_from_token(char_tok.type);
        } else {
            syntax_error(parser, "Expected char literal inside single quotes.");
            return SEM_TYPE_ERROR;
        }
    }

    // Identifier (boolean literals, variables, array lookups, or routine calls)
    if (check(parser, TOKEN_IDENTIFIER)) {
        Token id_tok = advance(parser);

        if (lexeme_equals(id_tok.lexeme, "true") || lexeme_equals(id_tok.lexeme, "false")) {
            return SEM_TYPE_FLAG;
        }

        // Routine call: identifier(arg1, arg2, ...)
        if (check(parser, TOKEN_LPAREN)) {
            advance(parser);
            if (!check(parser, TOKEN_RPAREN)) {
                do {
                    parse_expr(parser);
                } while (match(parser, TOKEN_COMMA));
            }
            consume(parser, TOKEN_RPAREN, "Expected ')' after routine arguments.");
            return semantic_read(parser->sem_table, id_tok.lexeme, id_tok.line, id_tok.column);
        }

        SemanticType id_type = semantic_read(parser->sem_table, id_tok.lexeme, id_tok.line, id_tok.column);
        const SemanticSymbol *sym = semantic_lookup(parser->sem_table, id_tok.lexeme);

        // Array element lookup: identifier[index]
        if (check(parser, TOKEN_LBRACKET)) {
            Token lbrack = advance(parser);
            SemanticType idx_type = parse_expr(parser);
            consume(parser, TOKEN_RBRACKET, "Expected ']' after array index expression.");

            if (id_type != SEM_TYPE_ERROR && sym && !sym->is_array) {
                semantic_error(parser->sem_table, lbrack.line, lbrack.column,
                               "Cannot index non-array variable '%s'.", id_tok.lexeme);
                return SEM_TYPE_ERROR;
            }

            if (idx_type != SEM_TYPE_ERROR && idx_type != SEM_TYPE_NUM) {
                semantic_error(parser->sem_table, lbrack.line, lbrack.column,
                               "Array index must be of type 'num', got '%s'.",
                               semantic_type_name(idx_type));
                return SEM_TYPE_ERROR;
            }

            return id_type;
        }

        // Plain variable read
        if (id_type != SEM_TYPE_ERROR && sym) {
            if (sym->is_array) {
                semantic_error(parser->sem_table, id_tok.line, id_tok.column,
                               "Array '%s' must be indexed with '[index]'.", id_tok.lexeme);
                return SEM_TYPE_ERROR;
            }
            if (!sym->initialized) {
                semantic_error(parser->sem_table, id_tok.line, id_tok.column,
                               "Variable '%s' is used before being initialized.", id_tok.lexeme);
                return SEM_TYPE_ERROR;
            }
        }

        return id_type;
    }

    // Parenthesized expression
    if (check(parser, TOKEN_LPAREN)) {
        advance(parser);
        SemanticType inner = parse_expr(parser);
        consume(parser, TOKEN_RPAREN, "Expected ')' after expression.");
        return inner;
    }

    // Unexpected token
    syntax_error(parser, "Expected an expression (literal, identifier, or '(').");
    return SEM_TYPE_ERROR;
}
