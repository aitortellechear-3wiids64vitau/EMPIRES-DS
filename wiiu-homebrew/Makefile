.SUFFIXES:

ifeq ($(strip $(DEVKITPPC)),)
$(error "Please set DEVKITPPC in your environment. export DEVKITPPC=<path to>devkitPPC")
endif

TOPDIR ?= $(CURDIR)
include $(DEVKITPRO)/wut/share/wut_rules

TARGET		:= empires-wiiu
BUILD		:= build
SOURCES		:= source
INCLUDES	:= include

APP_TITLE	:= Empires DS (Wii U)
APP_AUTHOR	:= Empires DS

ARCH	:= -mcpu=750 -meabi -mhard-float
CFLAGS	:= -g -O2 -Wall $(MACHDEP) $(INCLUDE) -DWIIU
CXXFLAGS := $(CFLAGS) -fno-rtti -fno-exceptions
ASFLAGS	:= -g $(ARCH)
LDFLAGS	:= -g $(MACHDEP) $(RPXSPECS) -Wl,-Map,$(notdir $*.map)

LIBDIRS	:= $(WUT_ROOT) $(DEVKITPRO)/portlibs/wiiu $(DEVKITPRO)/portlibs/ppc
LIBS	:=
ifneq ($(wildcard $(DEVKITPRO)/portlibs/wiiu/lib/libmad.a)$(wildcard $(DEVKITPRO)/portlibs/ppc/lib/libmad.a),)
LIBS	+= -lmad
CFLAGS	+= -DHAVE_LIBMAD
endif
LIBS	+= -lwut -lm

ifneq ($(BUILD),$(notdir $(CURDIR)))

# Match devkitPro's makefile pattern: link through the compiler driver.
export LD := $(CC)

export LD		:= $(CC)
export OUTPUT	:= $(CURDIR)/$(TARGET)
export TOPDIR	:= $(CURDIR)
export VPATH	:= $(foreach dir,$(SOURCES),$(CURDIR)/$(dir))
export DEPSDIR	:= $(CURDIR)/$(BUILD)

CFILES		:= $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
export OFILES	:= $(CFILES:.c=.o)

export INCLUDE	:= $(foreach dir,$(INCLUDES),-I$(CURDIR)/$(dir)) \
					$(foreach dir,$(LIBDIRS),-I$(dir)/include) \
					-I$(CURDIR)/$(BUILD)
export LIBPATHS	:= $(foreach dir,$(LIBDIRS),-L$(dir)/lib)

.PHONY: all clean

all: $(BUILD)
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile

$(BUILD):
	@mkdir -p $@

clean:
	@echo clean ...
	@rm -fr $(BUILD) $(TARGET).elf $(TARGET).rpx $(TARGET).wuhb

else

DEPENDS := $(OFILES:.o=.d)

all: $(OUTPUT).rpx

$(OUTPUT).rpx: $(OUTPUT).elf
$(OUTPUT).elf: $(OFILES)

-include $(DEPENDS)

endif
