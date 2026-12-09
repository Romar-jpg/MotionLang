# Compiler and flags
CC = gcc
CFLAGS = -Wall -g

# Target executable names
LEXER_TARGET = motionlang_lexer
PARSER_TARGET = motionlang_parser
SEMANTIC_TARGET = motionlang_semantic

# Lexer source files
LEXER_SRCS = main.c motionlang_tokens.c motionlang_lexer.c motionlang_stream.c

# Parser implementation files shared by the parser and semantic runners
PARSER_CORE_SRCS = motionlang_tokens.c motionlang_parser.c \
                   motionlang_parser_assign.c motionlang_parser_conditional.c \
                   motionlang_parser_declaration.c \
                   motionlang_parser_exprs.c motionlang_parser_io.c \
                   motionlang_parser_iterative.c motionlang_parser_noise.c

PARSER_SRCS = parser_main.c $(PARSER_CORE_SRCS) motionlang_semantic.c
SEMANTIC_SRCS = motionlang_semantic_main.c $(PARSER_CORE_SRCS) \
                motionlang_semantic.c

# Default rule builds all executables
all: $(LEXER_TARGET) $(PARSER_TARGET) $(SEMANTIC_TARGET)

$(LEXER_TARGET): $(LEXER_SRCS)
	$(CC) $(CFLAGS) $(LEXER_SRCS) -o $(LEXER_TARGET)

$(PARSER_TARGET): $(PARSER_SRCS) motionlang_parser.h motionlang_semantic.h
	$(CC) $(CFLAGS) $(PARSER_SRCS) -o $(PARSER_TARGET)

$(SEMANTIC_TARGET): $(SEMANTIC_SRCS) motionlang_parser.h motionlang_semantic.h
	$(CC) $(CFLAGS) $(SEMANTIC_SRCS) -o $(SEMANTIC_TARGET)

# Clean generated binaries and output
clean:
	-del /f /q $(LEXER_TARGET).exe $(PARSER_TARGET).exe $(SEMANTIC_TARGET).exe "Symbol Table.txt" "parse_tree.txt" "Semantic_Symbol_Table.txt" 2>nul