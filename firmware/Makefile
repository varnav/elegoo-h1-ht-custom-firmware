CROSS ?= arm-none-eabi-
HOST_CC ?= cc
HOST_CXX ?= c++
TOUCH_I2C_ADDRESS ?=
BUILD ?= build
ifneq ($(TOUCH_I2C_ADDRESS),)
override BUILD := $(BUILD)/touch-$(TOUCH_I2C_ADDRESS)
endif
VERSION := $(shell sed -n 's/.*define H1_VERSION "\(.*\)"/\1/p' version.hpp)
# The build number names the source: the last commit's time (YYMMDDHHMM, local time) and short
# hash, plus -dirty when files under firmware/ differ from that commit, e.g.
# 2612181318-7345cb2-dirty. The same commit always builds the same number. Outside a git
# checkout it falls back to the build time. Pass BUILD_NUMBER=... on the command line to override.
ifneq ($(origin BUILD_NUMBER),command line)
GIT_HASH := $(shell git rev-parse --short=7 HEAD 2>/dev/null)
ifneq ($(GIT_HASH),)
BUILD_NUMBER := $(shell git log -1 --format=%cd --date=format-local:%y%m%d%H%M)-$(GIT_HASH)$(shell git diff --quiet HEAD -- . || echo -dirty)
else
BUILD_NUMBER := $(shell date +%y%m%d%H%M)
endif
endif
# version.hpp takes H1_BUILD from this header; it is rewritten only when the number changes,
# so only files that show the number are recompiled.
BUILD_HEADER := $(BUILD)/build_number.hpp
TARGET := $(BUILD)/h1ht-beta-$(VERSION)-build$(BUILD_NUMBER)
PACKAGE ?= $(BUILD)/ELEGOO_H1_HT_Beta_$(VERSION)_build$(BUILD_NUMBER).zip
LVGL_DIR ?= ../lvgl
NEWLIB_SYSROOT ?=
REFERENCE := drivers
APP := app.cpp ui.cpp cold_outputs.cpp cycle.cpp service.cpp fan_warmup.cpp storage.cpp journal_flash.cpp uart.cpp
HAL := board.cpp i2c.cpp sensors.cpp humidity_sensor.cpp vent_control.cpp heat_control.cpp $(patsubst $(REFERENCE)/%,%,$(wildcard $(REFERENCE)/hal/*.cpp))
LVGL_C := $(shell cd "$(LVGL_DIR)" 2>/dev/null && find src -name '*.c' | LC_ALL=C sort)
LV_CONF := -I. -isystem $(LVGL_DIR) -DLV_CONF_INCLUDE_SIMPLE
COMMON := -Os -ffunction-sections -fdata-sections
# Single-precision FPU; Reset_Handler enables it.
CPU := -mcpu=cortex-m4 -mthumb -mfloat-abi=hard -mfpu=fpv4-sp-d16
# Keep conditional register writes outside multi-instruction IT blocks for the MMIO tests.
ARM_C := $(CPU) $(COMMON) -DH1_ARM_FIRMWARE -ffreestanding -fno-if-conversion -fno-if-conversion2
ARM_CPP = $(ARM_C) -std=c++17 -fno-exceptions -fno-rtti -fno-threadsafe-statics \
           -fno-unwind-tables -fno-asynchronous-unwind-tables \
           -Wall -Wextra -Wconversion -Werror
ifneq ($(strip $(NEWLIB_SYSROOT)),)
ARM_C += -isystem $(NEWLIB_SYSROOT)/usr/include/newlib
ARM_LIB := -L$(NEWLIB_SYSROOT)/usr/lib/arm-none-eabi/newlib/$(shell $(CROSS)gcc $(CPU) -print-multi-directory)
endif
# Subset fonts written by fonts/generate.sh.
FONTS := fonts/status_numbers_20.c
ARM_OBJECTS := $(addprefix $(BUILD)/app/,$(APP:.cpp=.o)) \
               $(addprefix $(BUILD)/app/,$(FONTS:.c=.o)) \
               $(addprefix $(BUILD)/hal/,$(HAL:.cpp=.o)) \
               $(addprefix $(BUILD)/lvgl/,$(LVGL_C:.c=.o))
HOST_LVGL := $(addprefix $(BUILD)/host/,$(LVGL_C:.c=.o))
HOST_FONTS := $(addprefix $(BUILD)/host-app/,$(FONTS:.c=.o))

.PHONY: all check-lvgl package test preview hardware-test FORCE
all: $(TARGET).bin

check-lvgl:
	@test -f "$(LVGL_DIR)/lvgl.h" || { echo "Set LVGL_DIR to LVGL v8.3.11 source"; exit 1; }
	@awk '/^#define LVGL_VERSION_MAJOR / {a=$$3} /^#define LVGL_VERSION_MINOR / {b=$$3} /^#define LVGL_VERSION_PATCH / {c=$$3} END {exit !(a==8 && b==3 && c==11)}' "$(LVGL_DIR)/lvgl.h" || { echo "LVGL v8.3.11 required"; exit 1; }

$(BUILD_HEADER): FORCE
	@mkdir -p $(@D)
	@echo '#define H1_BUILD "$(BUILD_NUMBER)"' > $@.new
	@if cmp -s $@.new $@; then rm $@.new; else mv $@.new $@; fi

$(BUILD)/app/%.o: %.cpp | check-lvgl $(BUILD_HEADER)
	@mkdir -p $(@D)
	$(CROSS)g++ $(ARM_CPP) $(LV_CONF) -I$(BUILD) -I$(REFERENCE) -MMD -MP -c $< -o $@

$(BUILD)/app/fonts/%.o: fonts/%.c | check-lvgl
	@mkdir -p $(@D)
	$(CROSS)gcc $(ARM_C) $(LV_CONF) -DLV_LVGL_H_INCLUDE_SIMPLE -MMD -MP -c $< -o $@

$(BUILD)/host-app/fonts/%.o: fonts/%.c | check-lvgl
	@mkdir -p $(@D)
	$(HOST_CC) $(COMMON) $(LV_CONF) -DLV_LVGL_H_INCLUDE_SIMPLE -MMD -MP -c $< -o $@

$(BUILD)/hal/%.o: $(REFERENCE)/%.cpp
	@mkdir -p $(@D)
	$(CROSS)g++ $(ARM_CPP) -MMD -MP -c $< -o $@

ifneq ($(TOUCH_I2C_ADDRESS),)
$(BUILD)/hal/hal/touchscreen.o: private ARM_CPP += -DH1_TOUCH_I2C_ADDRESS=$(TOUCH_I2C_ADDRESS)
endif

$(BUILD)/lvgl/%.o: $(LVGL_DIR)/%.c | check-lvgl
	@mkdir -p $(@D)
	$(CROSS)gcc $(ARM_C) $(if $(filter src/draw/%,$*),-O2) $(LV_CONF) -MMD -MP -c $< -o $@

$(BUILD)/host/%.o: $(LVGL_DIR)/%.c | check-lvgl
	@mkdir -p $(@D)
	$(HOST_CC) $(COMMON) $(LV_CONF) -MMD -MP -c $< -o $@

$(TARGET).elf: $(ARM_OBJECTS) gd32f303.ld
	$(CROSS)g++ $(CPU) -nostdlib -T gd32f303.ld -Wl,--gc-sections,-Map,$(TARGET).map \
		$(ARM_OBJECTS) $(ARM_LIB) -Wl,--start-group -lc_nano -lgcc -Wl,--end-group -o $@
	$(CROSS)size $@

$(TARGET).bin: $(TARGET).elf
	$(CROSS)objcopy -O binary $< $@

package: $(TARGET).bin
	python3 package.py "$<" "$(PACKAGE)"

HOST_CYCLE_SOURCES := cycle_test.cpp cycle.cpp service.cpp fan_warmup.cpp storage.cpp \
                      $(addprefix $(REFERENCE)/,heat_control.cpp humidity_sensor.cpp sensors.cpp vent_control.cpp)
HOST_CYCLE_HEADERS := cycle.hpp fan_warmup.hpp storage.hpp service.hpp \
                      $(addprefix $(REFERENCE)/,heat_control.hpp humidity_sensor.hpp sensors.hpp vent_control.hpp)

$(BUILD)/cycle_test: $(HOST_CYCLE_SOURCES) $(HOST_CYCLE_HEADERS)
	@mkdir -p $(@D)
	$(HOST_CXX) -std=c++17 -Wall -Wextra -Wconversion -Werror -fsanitize=address,undefined -fno-pie -no-pie \
		-I$(REFERENCE) $(HOST_CYCLE_SOURCES) -o $@

test: $(BUILD)/cycle_test
	"$<"

$(BUILD)/ui_test: ui_test.cpp ui.cpp cycle.cpp service.cpp storage.cpp $(HOST_LVGL) $(HOST_FONTS) ui.hpp cycle.hpp $(BUILD_HEADER)
	$(HOST_CXX) -std=c++17 $(COMMON) $(LV_CONF) -I$(BUILD) -I$(REFERENCE) \
		ui_test.cpp ui.cpp cycle.cpp service.cpp storage.cpp $(HOST_LVGL) $(HOST_FONTS) -Wl,--gc-sections -o $@

preview: $(BUILD)/ui_test
	"$<" "$(BUILD)"

-include $(ARM_OBJECTS:.o=.d) $(HOST_LVGL:.o=.d) $(HOST_FONTS:.o=.d)

# Runs the Unicorn emulator tests on this build's binary.
PYTHON ?= python3
hardware-test: $(TARGET).bin
	$(PYTHON) hardware_test.py $<
