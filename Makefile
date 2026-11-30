# Command-line build of the LPC55S69 calculator with the Arm GNU toolchain.
# MCUXpresso users can import the project (.project / .cproject) instead.
#
#   make            build build/lpc55s69_calc.axf (+ .bin, .hex)
#   make clean
#   make V=1        show the full compiler command lines

PROJECT  := lpc55s69_calc
BUILD    := build
PREFIX   ?= arm-none-eabi-

CC       := $(PREFIX)gcc
OBJCOPY  := $(PREFIX)objcopy
SIZE     := $(PREFIX)size

# Same source folders as the MCUXpresso project
SRC_DIRS := LPC55S69/drivers board codec codec/port/wm8904 component/i2c \
            component/lists component/osa component/serial_manager \
            component/uart device drivers fatfs/source lcd lcd/fonts \
            sdmmc/host sdmmc/osa sdmmc/src source startup utilities gcc

INC_DIRS := component/osa sdmmc/inc drivers utilities component/uart \
            component/serial_manager fatfs/source sdmmc/host component/lists \
            startup device board CMSIS source codec/port/wm8904 codec/port \
            component/i2c codec lcd sdmmc/osa LPC55S69/drivers

SRCS     := $(foreach d,$(SRC_DIRS),$(wildcard $(d)/*.c))
OBJS     := $(SRCS:%.c=$(BUILD)/%.o)
DEPS     := $(OBJS:.o=.d)

# Same defines as the MCUXpresso Debug configuration
DEFS     := CPU_LPC55S69JBD100 CPU_LPC55S69JBD100_cm33 CPU_LPC55S69JBD100_cm33_core0 \
            USE_HS_SPI=1 BOARD_USE_CODEC=1 SDK_I2C_BASED_COMPONENT_USED=1 \
            CODEC_WM8904_ENABLE SD_ENABLED EMBED FLOAT32 FSL_RTOS_BM \
            SDK_OS_BAREMETAL SDK_DEBUGCONSOLE=0 CR_INTEGER_PRINTF \
            PRINTF_FLOAT_ENABLE=0 SERIAL_PORT_TYPE_UART=1 __USE_CMSIS \
            __NEWLIB__ __MULTICORE_MASTER __MULTICORE_MASTER_SLAVE_M33SLAVE

MCU      := -mcpu=cortex-m33 -mfpu=fpv5-sp-d16 -mfloat-abi=hard -mthumb

CFLAGS   := $(MCU) -std=gnu17 -Og -g3 -Wall -fno-common -ffunction-sections \
            -fdata-sections -ffreestanding -fno-builtin -fmerge-constants \
            $(addprefix -D,$(DEFS)) $(addprefix -I,$(INC_DIRS)) -MMD -MP

LDFLAGS  := $(MCU) -T gcc/$(PROJECT).ld -Wl,--gc-sections \
            -Wl,-Map=$(BUILD)/$(PROJECT).map -Wl,--print-memory-usage \
            --specs=nosys.specs -LLPC55S69/mcuxpresso
LDLIBS   := -lpower_hardabi -lm

ifeq ($(V),1)
Q :=
else
Q := @
endif

all: $(BUILD)/$(PROJECT).axf $(BUILD)/$(PROJECT).bin $(BUILD)/$(PROJECT).hex
	$(Q)$(SIZE) $(BUILD)/$(PROJECT).axf

$(BUILD)/$(PROJECT).axf: $(OBJS) gcc/$(PROJECT).ld
	@echo "LD  $@"
	$(Q)$(CC) $(LDFLAGS) -o $@ $(OBJS) $(LDLIBS)

$(BUILD)/%.bin: $(BUILD)/%.axf
	$(Q)$(OBJCOPY) -O binary $< $@

$(BUILD)/%.hex: $(BUILD)/%.axf
	$(Q)$(OBJCOPY) -O ihex $< $@

$(BUILD)/%.o: %.c
	@echo "CC  $<"
	@mkdir -p $(dir $@)
	$(Q)$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -rf $(BUILD)

# Host unit tests of source/dsp.c with a simulated PowerQuad (tests/host).
# Any C compiler works, e.g.  make test HOSTCC="python -m ziglang cc"
HOSTCC   ?= cc
TEST_EXE := $(BUILD)/host/test_dsp$(if $(filter Windows_NT,$(OS)),.exe,)

test: $(TEST_EXE)
	$(TEST_EXE) 0
	$(TEST_EXE) 1

$(TEST_EXE): tests/host/test_dsp.c tests/host/fakes.c source/dsp.c
	@mkdir -p $(dir $@)
	$(HOSTCC) -std=gnu17 -O1 -Wall -DFLOAT32 -DEMBED -Itests/host -Isource \
	    tests/host/test_dsp.c tests/host/fakes.c source/dsp.c -lm -o $@

.PHONY: all clean test
-include $(DEPS)
