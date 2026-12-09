#include "motionlang_semantic.h"

#include <limits.h>
#include <stdarg.h>
#include <stdlib.h>

/*Shared allocation, diagnostic, and display helpers */
static size_t string_length(const char *text) {
    size_t length = 0;
    while (text[length] != '\0') {
        length++;
    }
    return length;
}

static int strings_equal(const char *left, const char *right) {
    size_t i = 0;
    while (left[i] != '\0' && right[i] != '\0') {
        if (left[i] != right[i]) {
            return 0;
        }
        i++;
    }
    return left[i] == '\0' && right[i] == '\0';
}

static char *copy_string(const char *text) {
    size_t length = string_length(text);
    char *copy = (char *)malloc(length + 1);
    if (!copy) {
        return NULL;
    }

    for (size_t i = 0; i <= length; i++) {
        copy[i] = text[i];
    }
    return copy;
}

static int reserve_array(void **array, size_t *capacity, size_t required,
                         size_t element_size) {
    size_t new_capacity;
    void *new_array;

    if (required <= *capacity) {
        return 1;
    }

    new_capacity = (*capacity == 0) ? 8 : *capacity;
    while (new_capacity < required) {
        if (new_capacity > ((size_t)-1) / 2) {
            new_capacity = required;
            break;
        }
        new_capacity *= 2;
    }

    if (new_capacity > ((size_t)-1) / element_size) {
        return 0;
    }

    new_array = realloc(*array, new_capacity * element_size);
    if (!new_array) {
        return 0;
    }

    *array = new_array;
    *capacity = new_capacity;
    return 1;
}

static FILE *diagnostic_stream(SemanticTable *table) {
    return (table && table->diagnostics) ? table->diagnostics : stderr;
}

static void semantic_vmessage(SemanticTable *table, int is_warning,
                              int line, int column, const char *format,
                              va_list args) {
    FILE *output = diagnostic_stream(table);

    if (table) {
        if (is_warning) {
            table->warning_count++;
        } else {
            table->error_count++;
        }
    }

    fprintf(output, "[Semantic %s]", is_warning ? "Warning" : "Error");
    if (line > 0) {
        fprintf(output, " Line %d", line);
        if (column > 0) {
            fprintf(output, ", Col %d", column);
        }
    }
    fputs(": ", output);
    vfprintf(output, format, args);
    fputc('\n', output);
}

void semantic_error(SemanticTable *table, int line, int column,
                    const char *format, ...) {
    va_list args;
    va_start(args, format);
    semantic_vmessage(table, 0, line, column, format, args);
    va_end(args);
}

void semantic_warning(SemanticTable *table, int line, int column,
                      const char *format, ...) {
    va_list args;
    va_start(args, format);
    semantic_vmessage(table, 1, line, column, format, args);
    va_end(args);
}

const char *semantic_type_name(SemanticType type) {
    switch (type) {
        case SEM_TYPE_NUM:   return "num";
        case SEM_TYPE_DEC:   return "dec";
        case SEM_TYPE_CHAR:  return "char";
        case SEM_TYPE_FLAG:  return "flag";
        case SEM_TYPE_TEXT:  return "text";
        case SEM_TYPE_STASH: return "stash";
        case SEM_TYPE_ERROR:
        default:             return "invalid";
    }
}

const char *semantic_storage_name(SemanticStorage storage) {
    switch (storage) {
        case SEM_STORAGE_HOLD:  return "hold";
        case SEM_STORAGE_FIXED: return "fixed";
        default:                return "invalid";
    }
}

static int valid_type(SemanticType type) {
    return type >= SEM_TYPE_NUM && type <= SEM_TYPE_STASH;
}

static int valid_storage(SemanticStorage storage) {
    return storage == SEM_STORAGE_HOLD || storage == SEM_STORAGE_FIXED;
}

/*Semantic table and nested-scope management */
int semantic_init(SemanticTable *table, FILE *diagnostics) {
    if (!table) {
        return 0;
    }

    table->symbols = NULL;
    table->symbol_count = 0;
    table->symbol_capacity = 0;
    table->scope_stack = NULL;
    table->scope_depth = 0;
    table->scope_capacity = 0;
    table->next_scope_id = 1;
    table->error_count = 0;
    table->warning_count = 0;
    table->diagnostics = diagnostics ? diagnostics : stderr;

    if (!reserve_array((void **)&table->scope_stack, &table->scope_capacity,
                       1, sizeof(*table->scope_stack))) {
        fprintf(table->diagnostics,
                "[Semantic Error] Unable to allocate the global scope.\n");
        table->error_count++;
        return 0;
    }

    table->scope_stack[0] = 0;
    table->scope_depth = 1;
    return 1;
}

void semantic_destroy(SemanticTable *table) {
    if (!table) {
        return;
    }

    for (size_t i = 0; i < table->symbol_count; i++) {
        free(table->symbols[i].name);
    }
    free(table->symbols);
    free(table->scope_stack);

    table->symbols = NULL;
    table->symbol_count = 0;
    table->symbol_capacity = 0;
    table->scope_stack = NULL;
    table->scope_depth = 0;
    table->scope_capacity = 0;
}

int semantic_enter_scope(SemanticTable *table) {
    if (!table || table->scope_depth == 0) {
        return 0;
    }
    if (table->next_scope_id <= 0 || table->next_scope_id == INT_MAX) {
        semantic_error(table, 0, 0, "Maximum scope count exceeded.");
        return 0;
    }
    if (!reserve_array((void **)&table->scope_stack, &table->scope_capacity,
                       table->scope_depth + 1, sizeof(*table->scope_stack))) {
        semantic_error(table, 0, 0, "Unable to allocate a nested scope.");
        return 0;
    }

    table->scope_stack[table->scope_depth++] = table->next_scope_id++;
    return 1;
}

static void report_unused_in_scope(SemanticTable *table, int scope_id) {
    for (size_t i = 0; i < table->symbol_count; i++) {
        SemanticSymbol *symbol = &table->symbols[i];
        if (symbol->scope_id == scope_id && !symbol->used &&
            !symbol->unused_reported) {
            semantic_warning(table, symbol->line, symbol->column,
                             "Variable '%s' was declared but never used.",
                             symbol->name);
            symbol->unused_reported = 1;
        }
    }
}

int semantic_leave_scope(SemanticTable *table) {
    int scope_id;

    if (!table || table->scope_depth <= 1) {
        if (table) {
            semantic_error(table, 0, 0,
                           "Cannot leave the global scope.");
        }
        return 0;
    }

    scope_id = table->scope_stack[table->scope_depth - 1];
    report_unused_in_scope(table, scope_id);
    for (size_t i = 0; i < table->symbol_count; i++) {
        if (table->symbols[i].scope_id == scope_id) {
            table->symbols[i].active = 0;
        }
    }
    table->scope_depth--;
    return 1;
}

static int is_declared_in_scope(const SemanticTable *table, const char *name,
                                int scope_id) {
    for (size_t i = table->symbol_count; i > 0; i--) {
        const SemanticSymbol *symbol = &table->symbols[i - 1];
        if (symbol->active && symbol->scope_id == scope_id &&
            strings_equal(symbol->name, name)) {
            return 1;
        }
    }
    return 0;
}

/*Declaration, lookup, and identifier-use tracking */
int semantic_declare(SemanticTable *table, const char *name,
                     SemanticType type, SemanticStorage storage,
                     int is_array, int line, int column) {
    SemanticSymbol symbol;
    int scope_id;

    if (!table || table->scope_depth == 0) {
        return 0;
    }
    if (!name || name[0] == '\0') {
        semantic_error(table, line, column, "Cannot declare an empty name.");
        return 0;
    }
    if (!valid_type(type) || !valid_storage(storage)) {
        semantic_error(table, line, column,
                       "Declaration of '%s' has an invalid type or storage kind.",
                       name);
        return 0;
    }

    scope_id = table->scope_stack[table->scope_depth - 1];
    if (is_declared_in_scope(table, name, scope_id)) {
        semantic_error(table, line, column,
                       "Variable '%s' is already declared in this scope.", name);
        return 0;
    }
    if (!reserve_array((void **)&table->symbols, &table->symbol_capacity,
                       table->symbol_count + 1, sizeof(*table->symbols))) {
        semantic_error(table, line, column,
                       "Unable to grow the semantic symbol table.");
        return 0;
    }

    symbol.name = copy_string(name);
    if (!symbol.name) {
        semantic_error(table, line, column,
                       "Unable to store variable name '%s'.", name);
        return 0;
    }
    symbol.type = type;
    symbol.storage = storage;
    symbol.scope_id = scope_id;
    symbol.line = line;
    symbol.column = column;
    symbol.is_array = is_array != 0;
    symbol.initialized = 0;
    symbol.used = 0;
    symbol.active = 1;
    symbol.unused_reported = 0;
    table->symbols[table->symbol_count++] = symbol;
    return 1;
}

static size_t lookup_index(const SemanticTable *table, const char *name) {
    if (!table || !name) {
        return (size_t)-1;
    }

    for (size_t depth = table->scope_depth; depth > 0; depth--) {
        int scope_id = table->scope_stack[depth - 1];
        for (size_t i = table->symbol_count; i > 0; i--) {
            const SemanticSymbol *symbol = &table->symbols[i - 1];
            if (symbol->active && symbol->scope_id == scope_id &&
                strings_equal(symbol->name, name)) {
                return i - 1;
            }
        }
    }
    return (size_t)-1;
}

static SemanticSymbol *lookup_mutable(SemanticTable *table,
                                      const char *name) {
    size_t index = lookup_index(table, name);
    return index == (size_t)-1 ? NULL : &table->symbols[index];
}

const SemanticSymbol *semantic_lookup(const SemanticTable *table,
                                      const char *name) {
    size_t index = lookup_index(table, name);
    return index == (size_t)-1 ? NULL : &table->symbols[index];
}

SemanticType semantic_read(SemanticTable *table, const char *name,
                           int line, int column) {
    SemanticSymbol *found = lookup_mutable(table, name);

    if (!found) {
        semantic_error(table, line, column,
                       "Variable '%s' is not declared in this scope.",
                       name ? name : "");
        return SEM_TYPE_ERROR;
    }

    found->used = 1;
    return found->type;
}

/*Assignment rules and expression type checking */
static int is_numeric(SemanticType type) {
    return type == SEM_TYPE_NUM || type == SEM_TYPE_DEC;
}

static int types_assignable(SemanticType target, SemanticType value) {
    return target == value ||
           (target == SEM_TYPE_DEC && value == SEM_TYPE_NUM);
}

int semantic_assign(SemanticTable *table, const char *name,
                    SemanticType value_type, int is_initialization,
                    int line, int column) {
    SemanticSymbol *symbol = lookup_mutable(table, name);

    if (!symbol) {
        semantic_error(table, line, column,
                       "Variable '%s' is not declared in this scope.",
                       name ? name : "");
        return 0;
    }
    if (value_type == SEM_TYPE_ERROR) {
        return 0;
    }

    if (symbol->storage == SEM_STORAGE_FIXED && !is_initialization) {
        semantic_error(table, line, column,
                       "Cannot assign to fixed variable '%s'.", name);
        return 0;
    }
    if (is_initialization && symbol->initialized) {
        semantic_error(table, line, column,
                       "Variable '%s' has already been initialized.", name);
        return 0;
    }
    if (!types_assignable(symbol->type, value_type)) {
        semantic_error(table, line, column,
                       "Cannot assign a %s value to %s variable '%s'.",
                       semantic_type_name(value_type),
                       semantic_type_name(symbol->type), name);
        return 0;
    }

    symbol->initialized = 1;
    return 1;
}

SemanticType semantic_type_from_token(TokenType type) {
    switch (type) {
        case TOKEN_NUM:   return SEM_TYPE_NUM;
        case TOKEN_DEC:   return SEM_TYPE_DEC;
        case TOKEN_CHAR:  return SEM_TYPE_CHAR;
        case TOKEN_FLAG:  return SEM_TYPE_FLAG;
        case TOKEN_TEXT:  return SEM_TYPE_TEXT;
        case TOKEN_STASH: return SEM_TYPE_STASH;
        case TOKEN_INTEGER_LITERAL: return SEM_TYPE_NUM;
        case TOKEN_DECIMAL_LITERAL: return SEM_TYPE_DEC;
        case TOKEN_CHAR_LITERAL:    return SEM_TYPE_CHAR;
        case TOKEN_STRING_LITERAL:  return SEM_TYPE_TEXT;
        default:          return SEM_TYPE_ERROR;
    }
}

static int require_type(SemanticTable *table, SemanticType actual,
                        SemanticType expected, int line, int column,
                        const char *context) {
    if (actual == SEM_TYPE_ERROR) {
        return 0;
    }
    if (actual != expected) {
        semantic_error(table, line, column,
                       "%s requires %s, but expression has type %s.",
                       context, semantic_type_name(expected),
                       semantic_type_name(actual));
        return 0;
    }
    return 1;
}

SemanticType semantic_unary_type(SemanticTable *table, TokenType op,
                                 SemanticType operand, int line, int column) {
    if (operand == SEM_TYPE_ERROR) {
        return SEM_TYPE_ERROR;
    }
    if (op == TOKEN_NOT) {
        return require_type(table, operand, SEM_TYPE_FLAG, line, column,
                            "Logical NOT") ? SEM_TYPE_FLAG : SEM_TYPE_ERROR;
    }
    if (op == TOKEN_MINUS) {
        if (is_numeric(operand)) {
            return operand;
        }
        semantic_error(table, line, column,
                       "Unary minus requires a numeric value, but expression has type %s.",
                       semantic_type_name(operand));
        return SEM_TYPE_ERROR;
    }

    semantic_error(table, line, column, "Unsupported unary operator.");
    return SEM_TYPE_ERROR;
}

SemanticType semantic_binary_type(SemanticTable *table, TokenType op,
                                  SemanticType left, SemanticType right,
                                  int line, int column) {
    if (left == SEM_TYPE_ERROR || right == SEM_TYPE_ERROR) {
        return SEM_TYPE_ERROR;
    }

    if (op == TOKEN_AND || op == TOKEN_OR) {
        if (!require_type(table, left, SEM_TYPE_FLAG, line, column,
                          "Logical operator") ||
            !require_type(table, right, SEM_TYPE_FLAG, line, column,
                          "Logical operator")) {
            return SEM_TYPE_ERROR;
        }
        return SEM_TYPE_FLAG;
    }

    if (op == TOKEN_PLUS &&
        (left == SEM_TYPE_TEXT || right == SEM_TYPE_TEXT)) {
        return SEM_TYPE_TEXT;
    }

    if (op == TOKEN_PLUS || op == TOKEN_MINUS || op == TOKEN_STAR ||
        op == TOKEN_SLASH || op == TOKEN_DIV_OP || op == TOKEN_MODULO ||
        op == TOKEN_CARET) {
        if (!is_numeric(left) || !is_numeric(right)) {
            semantic_error(table, line, column,
                           "Arithmetic operator requires numeric operands; found %s and %s.",
                           semantic_type_name(left), semantic_type_name(right));
            return SEM_TYPE_ERROR;
        }
        if (op == TOKEN_DIV_OP || op == TOKEN_MODULO) {
            if (left != SEM_TYPE_NUM || right != SEM_TYPE_NUM) {
                semantic_error(table, line, column,
                               "Operator requires num operands; found %s and %s.",
                               semantic_type_name(left), semantic_type_name(right));
                return SEM_TYPE_ERROR;
            }
            return SEM_TYPE_NUM;
        }
        if (op == TOKEN_SLASH || left == SEM_TYPE_DEC || right == SEM_TYPE_DEC) {
            return SEM_TYPE_DEC;
        }
        return SEM_TYPE_NUM;
    }

    if (op == TOKEN_EQUAL || op == TOKEN_NOT_EQUAL) {
        if ((is_numeric(left) && is_numeric(right)) || left == right) {
            return SEM_TYPE_FLAG;
        }
        semantic_error(table, line, column,
                       "Equality comparison requires compatible operand types; found %s and %s.",
                       semantic_type_name(left), semantic_type_name(right));
        return SEM_TYPE_ERROR;
    }

    if (op == TOKEN_LESS || op == TOKEN_GREATER ||
        op == TOKEN_LESS_EQUAL || op == TOKEN_GREATER_EQUAL) {
        if (is_numeric(left) && is_numeric(right)) {
            return SEM_TYPE_FLAG;
        }
        semantic_error(table, line, column,
                       "Ordering comparison requires numeric operands; found %s and %s.",
                       semantic_type_name(left), semantic_type_name(right));
        return SEM_TYPE_ERROR;
    }

    semantic_error(table, line, column, "Unsupported binary operator.");
    return SEM_TYPE_ERROR;
}

int semantic_require_condition(SemanticTable *table, SemanticType type,
                               int line, int column) {
    return require_type(table, type, SEM_TYPE_FLAG, line, column,
                        "Condition");
}

/*Unused-variable reporting and symbol-table export */
void semantic_check_unused(SemanticTable *table) {
    if (!table) {
        return;
    }
    for (size_t i = 0; i < table->symbol_count; i++) {
        SemanticSymbol *symbol = &table->symbols[i];
        if (!symbol->used && !symbol->unused_reported) {
            semantic_warning(table, symbol->line, symbol->column,
                             "Variable '%s' was declared but never used.",
                             symbol->name);
            symbol->unused_reported = 1;
        }
    }
}

int semantic_export(const SemanticTable *table, const char *filename) {
    FILE *file;

    if (!table || !filename || filename[0] == '\0') {
        fprintf(stderr,
                "[Semantic Error] Cannot export symbol table without a valid filename.\n");
        return 0;
    }

    file = fopen(filename, "w");
    if (!file) {
        perror("[Semantic Error] Unable to create semantic symbol table");
        return 0;
    }

    fprintf(file,
            "%-20s | %-8s | %-8s | %-5s | %-5s | %-6s | %-5s | %-11s | %-4s\n",
            "NAME", "TYPE", "STORAGE", "SCOPE", "LINE", "COLUMN",
            "ARRAY", "INITIALIZED", "USED");
    for (size_t i = 0; i < table->symbol_count; i++) {
        const SemanticSymbol *symbol = &table->symbols[i];
        fprintf(file,
                "%-20s | %-8s | %-8s | %-5d | %-5d | %-6d | %-5s | %-11s | %-4s\n",
                symbol->name, semantic_type_name(symbol->type),
                semantic_storage_name(symbol->storage), symbol->scope_id,
                symbol->line, symbol->column,
                symbol->is_array ? "yes" : "no",
                symbol->initialized ? "yes" : "no",
                symbol->used ? "yes" : "no");
    }

    if (ferror(file)) {
        fprintf(stderr,
                "[Semantic Error] Failed while writing '%s'.\n", filename);
        fclose(file);
        return 0;
    }
    if (fclose(file) != 0) {
        perror("[Semantic Error] Unable to finish semantic symbol table");
        return 0;
    }
    return 1;
}
