#---------------------------------------------------------------------------------
.SUFFIXES:
#---------------------------------------------------------------------------------

ifeq ($(strip $(DEVKITARM)),)
$(error "Please set DEVKITARM in your environment. export DEVKITARM=<path to>devkitARM")
endif

GAME_TITLE		:= Empires DS
GAME_SUBTITLE1	:= DSi TWL Title 256x192
GAME_SUBTITLE2	:= 16MB + NiFi + SD

export LD := $(CC)

include $(DEVKITARM)/ds_rules

#---------------------------------------------------------------------------------
# Target configuration
#---------------------------------------------------------------------------------
TARGET		:=	empires-ds
BUILD		:=	build
SOURCES		:=	source
INCLUDES	:=	include
DATA		:=

#---------------------------------------------------------------------------------
# Options for code generation
#---------------------------------------------------------------------------------
ARCH		:=	-march=armv5te -mtune=arm946e-s

CFLAGS		:=	-g -Wall -O3 \
				-ffunction-sections -fdata-sections \
				$(ARCH) $(INCLUDE) -DARM9

CXXFLAGS	:=	$(CFLAGS) -fno-rtti -fno-exceptions
ASFLAGS		:=	-g $(ARCH)
LDFLAGS		:=	-specs=ds_arm9.specs -g -Wl,-Map,$(notdir $*.map)

LIBDIRS		:=	$(LIBNDS)
ifneq ($(strip $(CALICO)),)
LIBDIRS		+=	$(CALICO)
endif
ifneq ($(wildcard $(DEVKITPRO)/dswifi),)
LIBDIRS		+=	$(DEVKITPRO)/dswifi
endif
ifneq ($(wildcard $(DEVKITPRO)/libfat),)
LIBDIRS		+=	$(DEVKITPRO)/libfat
endif
ifneq ($(wildcard $(DEVKITPRO)/maxmod),)
LIBDIRS		+=	$(DEVKITPRO)/maxmod
endif
ifneq ($(wildcard $(DEVKITPRO)/portlibs/nds),)
LIBDIRS		+=	$(DEVKITPRO)/portlibs/nds
endif
ifneq ($(wildcard $(DEVKITPRO)/portlibs/armv5te),)
LIBDIRS		+=	$(DEVKITPRO)/portlibs/armv5te
endif

LIBS		:=	-ldswifi9 -lmm9
ifneq ($(wildcard $(DEVKITPRO)/portlibs/nds/lib/libmad.a)$(wildcard $(DEVKITPRO)/portlibs/armv5te/lib/libmad.a),)
LIBS		+=	-lmad
CFLAGS		+=	-DHAVE_LIBMAD
endif
ifneq ($(wildcard $(LIBNDS)/lib/libfat.a)$(wildcard $(DEVKITPRO)/libfat/lib/libfat.a),)
LIBS		+=	-lfat
endif
LIBS		+=	-lnds9

#---------------------------------------------------------------------------------
ifneq ($(BUILD),$(notdir $(CURDIR)))
#---------------------------------------------------------------------------------

export OUTPUT	:=	$(CURDIR)/$(TARGET)
export VPATH	:=	$(foreach dir,$(SOURCES),$(CURDIR)/$(dir))
export DEPSDIR	:=	$(CURDIR)/$(BUILD)

CFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
CPPFILES	:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.cpp)))
SFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.s)))

export OFILES	:=	$(CPPFILES:.cpp=.o) $(CFILES:.c=.o) $(SFILES:.s=.o)

export INCLUDE	:=	$(foreach dir,$(INCLUDES),-I$(CURDIR)/$(dir)) \
					$(foreach dir,$(LIBDIRS),-I$(dir)/include) \
					-I$(CURDIR)/$(BUILD)

export LIBPATHS	:=	$(foreach dir,$(LIBDIRS),-L$(dir)/lib)

.PHONY: all clean

all: $(BUILD)
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile

$(BUILD):
	@mkdir -p $@

clean:
	@echo clean ...
	@rm -fr $(BUILD) $(TARGET).nds $(TARGET).dsi $(TARGET).elf

#---------------------------------------------------------------------------------
else
#---------------------------------------------------------------------------------

DEPENDS	:=	$(OFILES:.o=.d)

all: $(OUTPUT).dsi $(OUTPUT).nds

# Compile native Nintendo DSi (TWL) Title (.dsi) with DSi GameCode/MakerCode/TitleID
$(OUTPUT).dsi	:	$(OUTPUT).elf
	@HELP=$$(ndstool 2>&1 || true); \
	DSI_FLAGS="-g KEMP -m 01"; \
	if echo "$$HELP" | grep -q -- "-uc "; then DSI_FLAGS="$$DSI_FLAGS -uc 3"; fi; \
	if echo "$$HELP" | grep -q -- "-u "; then DSI_FLAGS="$$DSI_FLAGS -u 00030004"; fi; \
	ndstool -c $@ -9 $< $(_ARM7_ELF) -b $(GAME_ICON) "$(GAME_TITLE);$(GAME_SUBTITLE1);$(GAME_SUBTITLE2)" $$DSI_FLAGS $(_ADDFILES) || \
	ndstool -c $@ -9 $< $(_ARM7_ELF) -b $(GAME_ICON) "$(GAME_TITLE);$(GAME_SUBTITLE1);$(GAME_SUBTITLE2)" -g KEMP -m 01 $(_ADDFILES)
	@echo "built DSi Title ... $(notdir $@)"

$(OUTPUT).nds	:	$(OUTPUT).elf

$(OUTPUT).elf	:	$(OFILES)

-include $(DEPENDS)

#---------------------------------------------------------------------------------
endif
#---------------------------------------------------------------------------------
