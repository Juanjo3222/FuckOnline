ifeq ($(strip $(DEVKITPRO)),)
$(error "Set DEVKITPRO")
endif
TOPDIR ?= $(CURDIR)
include $(DEVKITPRO)/libnx/switch_rules

TARGET      := FuckOnline
BUILD       := build
SOURCES     := source
APP_TITLE   := FuckOnline
APP_AUTHOR  := JuanBrew
APP_VERSION := 0.9.0

ARCH     := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE
CFLAGS   := -g -Wall -Wextra -O2 -ffunction-sections $(ARCH) $(INCLUDE) -I$(PORTLIBS)/include/freetype2 -D__SWITCH__
CXXFLAGS := $(CFLAGS)
ASFLAGS  := -g $(ARCH)
LDFLAGS   = -specs=$(DEVKITPRO)/libnx/switch.specs -g $(ARCH) -Wl,-Map,$(notdir $*.map)
LIBS     := -lcurl -lfreetype -lharfbuzz -lpng16 -lminizip -lbz2 -lz -lnx -lstdc++ -lm
LIBDIRS  := $(PORTLIBS) $(LIBNX)

ifneq ($(BUILD),$(notdir $(CURDIR)))
export OUTPUT  := $(CURDIR)/$(TARGET)
export TOPDIR  := $(CURDIR)
export VPATH   := $(foreach d,$(SOURCES),$(CURDIR)/$(d))
export DEPSDIR := $(CURDIR)/$(BUILD)
export OFILES  := $(patsubst %.c,%.o,$(foreach d,$(SOURCES),$(notdir $(wildcard $(d)/*.c))))
export LD      := $(CC)
export INCLUDE := $(foreach d,$(LIBDIRS),-I$(d)/include) -I$(CURDIR)/source
export LIBPATHS := $(foreach d,$(LIBDIRS),-L$(d)/lib)
export NROFLAGS := --nacp=$(CURDIR)/$(TARGET).nacp --icon=$(CURDIR)/icon.jpg
.PHONY: all clean
all:
	@mkdir -p $(BUILD)
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile
clean:
	@rm -rf $(BUILD) $(TARGET).nro $(TARGET).nacp $(TARGET).elf
else
.PHONY: all
all: $(OUTPUT).nro
$(OUTPUT).nro: $(OUTPUT).elf $(OUTPUT).nacp
$(OUTPUT).elf: $(OFILES)
-include $(DEPSDIR)/*.d
endif
