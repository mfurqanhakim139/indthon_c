CC = gcc
CFLAGS = -std=c11 -O2 -Wall -Wextra -Iinclude
TARGET = indthon.exe

SRCS = src/nilai.c \
       src/lexer.c \
       src/ast.c \
       src/parser.c \
       src/env.c \
       src/builtins.c \
       src/evaluator.c \
       src/main.c

OBJS = $(SRCS:.c=.o)

all: $(TARGET)

$(TARGET): $(OBJS)
$(CC) $(CFLAGS) -o $(TARGET) $(OBJS)

src/%.o: src/%.c
$(CC) $(CFLAGS) -c $< -o $@

clean:
rm -f src/*.o $(TARGET)
