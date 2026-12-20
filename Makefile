# HQ Cash Control Makefile
#
#   make        build hq-cash-control.elf (requires PS5_PAYLOAD_SDK)
#   make test   build and run host unit + live x86-64 hook tests
#   make clean  remove build outputs

SDK        ?= $(PS5_PAYLOAD_SDK)
CC         := $(SDK)/bin/prospero-clang
CFLAGS     := -target x86_64-sie-ps5 -O2 -Wall -Wextra -Wno-unused-parameter -Wno-unused-function
HOSTCC     ?= $(shell command -v clang 2>/dev/null || echo gcc)
HOSTCFLAGS := -O1 -g -Wall -Wextra -Wno-unused-parameter -Wno-unused-function -fsanitize=address,undefined
PYTHON     ?= python3

TARGET     := hq-cash-control.elf
PS5_CAVE_H := build/ps5/pad_hook_cave.h
PS5_SYSUI_H := build/ps5/sysui_hook_cave.h
PS5_OWN_H := build/ps5/own_loader_cave.h
TST_CAVE_H := build/test/pad_hook_cave.h
TST_SYSUI_H := build/test/sysui_hook_cave.h
TST_OWN_H := build/test/own_loader_cave.h

.PHONY: all test clean

all: $(TARGET)

build/ps5/pad_hook.o: src/cave/pad_hook.S
	mkdir -p build/ps5
	$(CC) -target x86_64-sie-ps5 -fno-pic -fno-pie -c $< -o $@

$(PS5_CAVE_H): build/ps5/pad_hook.o tools/gen_cave.py
	$(PYTHON) tools/gen_cave.py $< $@

build/ps5/sysui_hook.o: src/cave/sysui_hook.S
	mkdir -p build/ps5
	$(CC) -target x86_64-sie-ps5 -fno-pic -fno-pie -c $< -o $@

$(PS5_SYSUI_H): build/ps5/sysui_hook.o tools/gen_cave.py
	$(PYTHON) tools/gen_cave.py $< $@ SYSUI_HOOK

build/ps5/own_loader.o: src/cave/own_loader.S
	mkdir -p build/ps5
	$(CC) -target x86_64-sie-ps5 -fno-pic -fno-pie -c $< -o $@

$(PS5_OWN_H): build/ps5/own_loader.o tools/gen_cave.py
	$(PYTHON) tools/gen_cave.py $< $@ OWN_LOADER

$(TARGET): src/main.c src/klock.c src/klock.h src/version.h src/cash_ctrl.h src/cave_find.h src/repeater.h src/screen_detect.h src/prompts.h src/ime_keypad.h $(PS5_CAVE_H) $(PS5_SYSUI_H) $(PS5_OWN_H)
	$(CC) $(CFLAGS) -Isrc -Ibuild/ps5 -o $@ src/main.c src/klock.c -lkernel_sys -lpthread -lkernel

T := build/test

build/test/pad_hook.o: src/cave/pad_hook.S
	mkdir -p $(T)
	$(HOSTCC) -fno-pic -fno-pie -c $< -o $@

$(TST_CAVE_H): build/test/pad_hook.o tools/gen_cave.py
	$(PYTHON) tools/gen_cave.py $< $@

build/test/sysui_hook.o: src/cave/sysui_hook.S
	mkdir -p $(T)
	$(HOSTCC) -fno-pic -fno-pie -c $< -o $@

$(TST_SYSUI_H): build/test/sysui_hook.o tools/gen_cave.py
	$(PYTHON) tools/gen_cave.py $< $@ SYSUI_HOOK

build/test/own_loader.o: src/cave/own_loader.S
	mkdir -p $(T)
	$(HOSTCC) -fno-pic -fno-pie -c $< -o $@

$(TST_OWN_H): build/test/own_loader.o tools/gen_cave.py
	$(PYTHON) tools/gen_cave.py $< $@ OWN_LOADER

$(T)/repeater: tests/repeater_test.c src/repeater.h src/cash_ctrl.h | $(T)
	$(HOSTCC) $(HOSTCFLAGS) -Isrc -o $@ $<

$(T)/screen_detect: tests/screen_detect_test.c src/screen_detect.h | $(T)
	$(HOSTCC) $(HOSTCFLAGS) -Isrc -o $@ $<

$(T)/prompts: tests/prompts_test.c src/prompts.h src/repeater.h src/screen_detect.h src/cash_ctrl.h | $(T)
	$(HOSTCC) $(HOSTCFLAGS) -Isrc -o $@ $<

$(T)/cave_find: tests/cave_find_test.c src/cave_find.h | $(T)
	$(HOSTCC) $(HOSTCFLAGS) -Isrc -o $@ $<

$(T)/pad_hook: tests/pad_hook_test.c src/cash_ctrl.h src/cave_find.h $(TST_CAVE_H) $(TST_SYSUI_H) $(TST_OWN_H) | $(T)
	$(HOSTCC) $(HOSTCFLAGS) -fno-sanitize=function -Isrc -Ibuild/test -o $@ $<

$(T)/ime_keypad: tests/ime_keypad_test.c src/ime_keypad.h src/prompts.h src/repeater.h src/screen_detect.h src/cash_ctrl.h | $(T)
	$(HOSTCC) $(HOSTCFLAGS) -Isrc -o $@ $<

$(T):
	mkdir -p $@

test: $(T)/repeater $(T)/screen_detect $(T)/prompts $(T)/cave_find $(T)/pad_hook $(T)/ime_keypad
	./$(T)/repeater
	./$(T)/screen_detect
	./$(T)/prompts
	./$(T)/cave_find
	./$(T)/pad_hook
	./$(T)/ime_keypad

clean:
	rm -rf build $(TARGET) SHA256SUMS.txt
