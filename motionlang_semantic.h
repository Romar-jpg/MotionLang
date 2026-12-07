#ifndef MOTIONLANG_SEMANTIC_H
#define MOTIONLANG_SEMANTIC_H

#include <stddef.h>
#include <stdio.h>
#include "motionlang_tokens.h"

/*MotionLang types and symbol metadata */
typedef enum {
    SEM_TYPE_ERROR,
    SEM_TYPE_NUM,
    SEM_TYPE_DEC,
    SEM_TYPE_CHAR,
    SEM_TYPE_FLAG,
    SEM_TYPE_TEXT,
    SEM_TYPE_STASH
} SemanticType;

typedef enum {
    SEM_STORAGE_HOLD,
    SEM_STORAGE_FIXED
} SemanticStorage;

typedef struct {
    char *name;
    SemanticType type;
    SemanticStorage storage;
    int scope_id;
    int line;
    int column;
    int is_array;
    int initialized;
    int used;
    int active;
    int unused_reported;
} SemanticSymbol;

typedef struct {
    SemanticSymbol *symbols;
    size_t symbol_count;
    size_t symbol_capacity;
    int *scope_stack;
    size_t scope_depth;
    size_t scope_capacity;
    int next_scope_id;
    int error_count;
    int warning_count;
    FILE *diagnostics;
} SemanticTable;

/*Table  and scope control */
/* Initialize once per program; all declared names belong to the global scope. */
int semantic_init(SemanticTable *table, FILE *diagnostics);
void semantic_destroy(SemanticTable *table);

/* Leaving a nested scope deactivates its names and reports unused locals. */
int semantic_enter_scope(SemanticTable *table);
int semantic_leave_scope(SemanticTable *table);

/* Declaration, lookup, and assignment API */
/* Declarations start uninitialized; use semantic_assign for an initializer. */
int semantic_declare(SemanticTable *table, const char *name,
                     SemanticType type, SemanticStorage storage,
                     int is_array, int line, int column);
const SemanticSymbol *semantic_lookup(const SemanticTable *table,
                                      const char *name);
SemanticType semantic_read(SemanticTable *table, const char *name,
                           int line, int column);
int semantic_assign(SemanticTable *table, const char *name,
                    SemanticType value_type, int is_initialization,
                    int line, int column);

/*Token conversion and expression type checks */
SemanticType semantic_type_from_token(TokenType type);
SemanticType semantic_unary_type(SemanticTable *table, TokenType op,
                                 SemanticType operand, int line, int column);
SemanticType semantic_binary_type(SemanticTable *table, TokenType op,
                                  SemanticType left, SemanticType right,
                                  int line, int column);
int semantic_require_condition(SemanticTable *table, SemanticType type,
                               int line, int column);

/*Final warnings, export, and diagnostic helpers */
/* Call after parsing the program to report unused variables in active scopes. */
void semantic_check_unused(SemanticTable *table);
int semantic_export(const SemanticTable *table, const char *filename);

const char *semantic_type_name(SemanticType type);
const char *semantic_storage_name(SemanticStorage storage);
void semantic_error(SemanticTable *table, int line, int column,
                    const char *format, ...);
void semantic_warning(SemanticTable *table, int line, int column,
                      const char *format, ...);

#endif
