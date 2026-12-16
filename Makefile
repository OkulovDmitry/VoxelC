CC       := gcc
CFLAGS   := -Wall -Wextra -Wshadow -Wpedantic -g -O2 -MMD -MP
CFLAGS   += -Iinclude -Iinclude/common -Iinclude/VoxelC -Iinclude/ds -Iinclude/ds/tree -Iinclude/spu
LDFLAGS  := -O2
LDLIBS   := -lm

SRC_DIR  := src
OBJ_DIR  := obj
LOGS_DIR := logs

SRCS := $(wildcard $(SRC_DIR)/*.c) \
        $(wildcard $(SRC_DIR)/common/*.c) \
        $(wildcard $(SRC_DIR)/VoxelC/*.c) \
        $(wildcard $(SRC_DIR)/ds/*.c) \
        $(wildcard $(SRC_DIR)/ds/tree/*.c) \
        $(wildcard $(SRC_DIR)/spu/*.c)

OBJS := $(patsubst $(SRC_DIR)/%.c, $(OBJ_DIR)/%.o, $(SRCS))
DEPS := $(OBJS:.o=.d)

# Общие файлы (включая asm.o, но без точек входа main.o и decoder_main.o)
BASE_OBJS := $(filter-out $(OBJ_DIR)/main.o $(OBJ_DIR)/spu/decoder_main.o, $(OBJS))

TARGET     := VoxelC
DEC_TARGET := decoder

.PHONY: all run clean dirs

all: $(TARGET)

dirs:
	@mkdir -p $(OBJ_DIR)/common $(OBJ_DIR)/VoxelC $(OBJ_DIR)/ds/tree $(OBJ_DIR)/spu
	@mkdir -p $(LOGS_DIR)/dot $(LOGS_DIR)/svg $(LOGS_DIR)/txt $(LOGS_DIR)/html

run: $(TARGET)
	./$(TARGET)


$(TARGET): $(BASE_OBJS) $(OBJ_DIR)/main.o | dirs
	$(CC) $(CFLAGS) $(filter-out dirs, $^) -o $@ $(LDFLAGS) $(LDLIBS)

$(DEC_TARGET): $(BASE_OBJS) $(OBJ_DIR)/spu/decoder_main.o | dirs
	$(CC) $(CFLAGS) $(filter-out dirs, $^) -o $@ $(LDFLAGS) $(LDLIBS)

$(OBJ_DIR)/%.o: $(SRC_DIR)/%.c | dirs
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@
