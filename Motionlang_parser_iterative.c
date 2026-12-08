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

void parse_loop_stmt(Parser *parser) {
    SemanticTable *sem = parser->semantic;
    int entered_loop_scope = 0;

    // 1. "spin"
    if (!consume(parser, TOKEN_SPIN, "Expected 'spin'.")) {
        recover(parser);
        return;
    }

    int has_paren = match(parser, TOKEN_LPAREN);

    if (check(parser, TOKEN_IDENTIFIER) &&
        peek_next(parser).type == TOKEN_ASSIGN) {

        // === for-style header ===
        if (sem != NULL) {
            semantic_enter_scope(sem);
            entered_loop_scope = 1;
        }

        int errors_before = parser->error_count;
        parse_assign_stmt(parser);
        if (parser->panic_mode || parser->error_count > errors_before) {
            skip_control_block(parser, 0);
            if (entered_loop_scope && sem != NULL) semantic_leave_scope(sem);
            return;
        }

        // condition
        SemanticType cond_type = EVAL_EXPR_TYPE(parser, parse_expr(parser));
        if (parser->panic_mode) {
            skip_control_block(parser, 0);
            if (entered_loop_scope && sem != NULL) semantic_leave_scope(sem);
            return;
        }
        if (sem != NULL) {
            Token cond_tok = last_consumed_token(parser);
            semantic_require_condition(sem, cond_type, cond_tok.line, cond_tok.column);
        }

        if (!consume(parser, TOKEN_SEMICOLON, "Expected ';' after loop condition.")) {
            skip_control_block(parser, 0);
            if (entered_loop_scope && sem != NULL) semantic_leave_scope(sem);
            return;
        }

        // step: IDENTIFIER = <expr> (no ';')
        if (!consume(parser, TOKEN_IDENTIFIER, "Expected an assignment as the loop step.")) {
            skip_control_block(parser, 0);
            if (entered_loop_scope && sem != NULL) semantic_leave_scope(sem);
            return;
        }
        Token step_ident = last_consumed_token(parser);

        if (!consume(parser, TOKEN_ASSIGN, "Expected '=' in the loop step.")) {
            skip_control_block(parser, 0);
            if (entered_loop_scope && sem != NULL) semantic_leave_scope(sem);
            return;
        }

        SemanticType step_type = EVAL_EXPR_TYPE(parser, parse_expr(parser));
        if (parser->panic_mode) {
            skip_control_block(parser, 0);
            if (entered_loop_scope && sem != NULL) semantic_leave_scope(sem);
            return;
        }

        if (sem != NULL && step_ident.lexeme != NULL) {
            if (semantic_lookup(sem, step_ident.lexeme) == NULL) {
                semantic_error(sem, step_ident.line, step_ident.column,
                               "Undeclared variable '%s' in loop step.",
                               step_ident.lexeme);
            } else {
                semantic_assign(sem, step_ident.lexeme, step_type, 0,
                                step_ident.line, step_ident.column);
            }
        }
        // ==================================

    } else {
        // === while-style header ===
        SemanticType cond_type = EVAL_EXPR_TYPE(parser, parse_expr(parser)); // parses 'counter < 10'
        if (parser->panic_mode) {
            skip_control_block(parser, 1);
            return;
        }
        if (sem != NULL) {
            Token cond_tok = last_consumed_token(parser);
            semantic_require_condition(sem, cond_type, cond_tok.line, cond_tok.column);
        }
        // ====================================
    }

    accept_noise(parser, "times");

    if (has_paren) {
        if (!consume(parser, TOKEN_RPAREN, "Expected ')' after loop header.")) {
            skip_control_block(parser, 1);
            if (entered_loop_scope && sem != NULL) semantic_leave_scope(sem);
            return;
        }
        accept_noise(parser, "times");        // also allow 'times' after ')' if written that way
    }

    if (check(parser, TOKEN_NOISE)) {         // wrong noise word, e.g. "then" or "do"
        noise_misplaced(parser);
        skip_control_block(parser, 0);
        if (entered_loop_scope && sem != NULL) semantic_leave_scope(sem);
        return;
    }

    if (!entered_loop_scope && sem != NULL) {
        semantic_enter_scope(sem);
        entered_loop_scope = 1;
    }

    parse_block(parser);                      // body { ... }

    if (entered_loop_scope && sem != NULL) {
        semantic_leave_scope(sem);
    }

    if (parser->panic_mode) recover(parser);
}

void parse_flow_stmt(Parser *parser) {
    if (match(parser, TOKEN_HALT) || match(parser, TOKEN_SKIP)) {
        consume(parser, TOKEN_SEMICOLON,
                "Expected ';' after 'halt' or 'skip'.");
        return;
    }

    if (!consume(parser, TOKEN_RETURN,
                 "Expected 'halt', 'skip', or 'return'.")) {
        return;
    }

    if (!check(parser, TOKEN_SEMICOLON)) {
        (void)EVAL_EXPR_TYPE(parser, parse_expr(parser));
    }

    if (!parser->panic_mode) {
        consume(parser, TOKEN_SEMICOLON,
                "Expected ';' after return statement.");
    }
}