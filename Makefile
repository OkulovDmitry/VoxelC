CC       := gcc
CFLAGS   := -Wall -Wextra -Wshadow -Wpedantic -g -O2 -MMD -MP
CFLAGS   += -Iinclude
CFLAGS   += -Iinclude/common -Iinclude/VoxelC -Iinclude/ds -Iinclude/ds/tree
LDFLAGS  := -O2
LDLIBS   := -lm

SRC_DIR   := src
INC_DIR   := include
OBJ_DIR   := obj
LOGS_DIR  := logs

SRCS := $(wildcard $(SRC_DIR)/*.c) \
        $(wildcard $(SRC_DIR)/common/*.c) \
        $(wildcard $(SRC_DIR)/VoxelC/*.c) \
        $(wildcard $(SRC_DIR)/ds/*.c) \
        $(wildcard $(SRC_DIR)/ds/tree/*.c)

OBJS := $(patsubst $(SRC_DIR)/%.c, $(OBJ_DIR)/%.o, $(SRCS))
DEPS := $(OBJS:.o=.d)

TARGET := VoxelC

.PHONY: all run clean dirs help

all: dirs $(TARGET)

dirs:
	@mkdir -p $(OBJ_DIR)/common $(OBJ_DIR)/VoxelC $(OBJ_DIR)/ds/tree
	@mkdir -p $(LOGS_DIR)/dot $(LOGS_DIR)/svg $(LOGS_DIR)/txt $(LOGS_DIR)/html

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS) $(LDLIBS)

$(OBJ_DIR)/%.o: $(SRC_DIR)/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

run: all
	./$(TARGET)

clean:
	rm -rf $(OBJ_DIR) $(LOGS_DIR) errors.log

-include $(DEPS)

help:
	@echo "Доступные цели:"
	@echo "  make          - собрать проект"
	@echo "  make run      - собрать и запустить"
	@echo "  make clean    - удалить obj и logs"
	@echo "  make help     - показать эту справку"
