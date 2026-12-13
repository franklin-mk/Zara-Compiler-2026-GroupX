CC = gcc
CFLAGS = -Wall -Wextra -g -Isrc
BISON = bison
FLEX = flex

BUILD_DIR = build
TARGET = $(BUILD_DIR)/zara_sem

SRCS = src/main.c src/symbol_table.c src/semantic.c $(BUILD_DIR)/parser.tab.c $(BUILD_DIR)/lex.yy.c

all: $(TARGET)

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

$(BUILD_DIR)/parser.tab.c $(BUILD_DIR)/parser.tab.h: src/parser.y | $(BUILD_DIR)
	$(BISON) -d -o $(BUILD_DIR)/parser.tab.c src/parser.y

$(BUILD_DIR)/lex.yy.c: src/lexer.l $(BUILD_DIR)/parser.tab.h | $(BUILD_DIR)
	$(FLEX) -o $(BUILD_DIR)/lex.yy.c src/lexer.l

$(TARGET): $(SRCS)
	$(CC) $(CFLAGS) -I$(BUILD_DIR) -o $(TARGET) $(SRCS)

test: $(TARGET)
	@echo ">>> Running Valid Semantics Test..."
	./$(TARGET) tests/valid_semantics.zara
	@echo "\n>>> Running Invalid Semantics Test (Expecting Semantic Errors)..."
	-./$(TARGET) tests/invalid_semantics.zara

clean:
	rm -rf $(BUILD_DIR)

.PHONY: all test clean
