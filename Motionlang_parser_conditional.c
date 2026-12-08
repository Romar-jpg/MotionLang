#include "motionlang_parser.h"

#ifndef EVAL_EXPR_TYPE
#define EVAL_EXPR_TYPE(p, call) ((void)(call), SEM_TYPE_ERROR)
#endif

static Token last_consumed_token(const Parser *parser) {
    if (parser != NULL && parser->tokens != NULL && parser->current > 0 &&
        parser->current <= parser->count) {
        return parser->tokens[parser->current - 1];
    }
    Token fallback = {TOKEN_UNKNOWN, NULL, 0, 0};
    return fallback;
}

// Error resync for a broken HEADER (condition / init / step / wrong noise word).
// Skips ahead to the block that belongs to the statement and skips the whole
// { ... } (braces are counted, so nested blocks are handled), then clears
// panic mode. This avoids a pile of fake errors from parsing the body as if
// it were new top-level statements.
//   stop_at_semicolon = 1: if a ';' comes before any '{', the block was
//   probably forgotten, so consume the ';' and stop there.
//   Use 0 for a for-style header, where ';' is a normal part of the header.
static void skip_control_block(Parser *parser, int stop_at_semicolon) {
    while (!check(parser, TOKEN_EOF) &&
           !check(parser, TOKEN_LBRACE) &&
           !check(parser, TOKEN_RBRACE)) {
        if (stop_at_semicolon && check(parser, TOKEN_SEMICOLON)) {
            advance(parser);
            parser->panic_mode = 0;
            return;
        }
        advance(parser);
    }

    if (check(parser, TOKEN_LBRACE)) {
        int nesting = 0;
        do {
            if (check(parser, TOKEN_LBRACE))      nesting++;
            else if (check(parser, TOKEN_RBRACE)) nesting--;
            advance(parser);
        } while (nesting > 0 && !check(parser, TOKEN_EOF));
    }
    parser->panic_mode = 0;
}

// <cond_body> -> <expr> [ "then" ] <block>
// Returns 1 if parsing of the if-statement can continue (Else branches etc.),
// 0 if we must stop (block failed and panic mode is still set).
static int parse_cond_body(Parser *parser) {
    SemanticTable *sem = parser->semantic;

    SemanticType cond_type = EVAL_EXPR_TYPE(parser, parse_expr(parser)); // the condition
    if (parser->panic_mode) {
        skip_control_block(parser, 1);
        return 1;
    }

    if (sem != NULL) {
        Token cond_tok = last_consumed_token(parser);
        semantic_require_condition(sem, cond_type, cond_tok.line, cond_tok.column);
    }

    accept_noise(parser, "then");             // optional noise word

    if (check(parser, TOKEN_NOISE)) {         // wrong noise word, e.g. "do"
        noise_misplaced(parser);
        skip_control_block(parser, 0);
        return 1;
    }

    if (sem != NULL) semantic_enter_scope(sem);
    parse_block(parser);                      // { ... }
    if (sem != NULL) semantic_leave_scope(sem);

    if (parser->panic_mode) return 0;         // block could not recover itself

    return 1;
}

void parse_if_stmt(Parser *parser) {
    SemanticTable *sem = parser->semantic;

    // 1. "If"
    if (!consume(parser, TOKEN_IF, "Expected 'If'.")) {
        recover(parser);
        return;
    }

    // 2. condition [then] { ... }
    if (!parse_cond_body(parser)) {
        if (parser->panic_mode) recover(parser);
        return;
    }

    // 3. zero or more "Else If" branches
    while (check(parser, TOKEN_ELSE_IF) ||
           (check(parser, TOKEN_ELSE) && peek_next(parser).type == TOKEN_IF)) {

        if (check(parser, TOKEN_ELSE_IF)) {
            advance(parser);                  // single "Else If" token
        } else {
            advance(parser);                  // "Else"
            advance(parser);                  // "If"
        }

        if (!parse_cond_body(parser)) {
            if (parser->panic_mode) recover(parser);
            return;
        }
    }

    // 4. optional final "Else" { ... }
    if (match(parser, TOKEN_ELSE)) {
        if (sem != NULL) semantic_enter_scope(sem);
        parse_block(parser);
        if (sem != NULL) semantic_leave_scope(sem);

        if (parser->panic_mode) {
            recover(parser);
            return;
        }
    }
}