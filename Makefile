#---------------------------------------------------------------------------------
.SUFFIXES:
#---------------------------------------------------------------------------------

ifeq ($(strip $(DEVKITPPC)),)
$(error "Please set DEVKITPPC in your environment. export DEVKITPPC=<path to>devkitPPC")
endif

TOPDIR ?= $(CURDIR)
include $(DEVKITPPC)/wiiu_rules

#---------------------------------------------------------------------------------
# TARGET is the name of the output (.wuhb / .rpx)
# BUILD is the directory where object files & intermediate files will be placed
# SOURCES is a list of directories containing source code
# DATA is a list of directories containing data files
# INCLUDES is a list of directories containing header files
#---------------------------------------------------------------------------------
TARGET		:=	MiiWeather
BUILD		:=	build
SOURCES		:=	source
DATA		:=	data
INCLUDES	:=	include

#---------------------------------------------------------------------------------
# WUHB packaging metadata & bundled repo assets (assets/ -> fs:/vol/content/)
#---------------------------------------------------------------------------------
APP_NAME		:=	MiiWeather
APP_AUTHOR		:=	MiiWeather Dev
APP_SHORTNAME	:=	MiiWeather
CONTENT_DIR		:=	assets

# Uncomment these lines once you create your custom icon/splash PNGs in the repo root:
# ICON			:=	icon.png
# TVSPLASH		:=	bootTvTex.png
# DRCSPLASH		:=	bootDrcTex.png

#---------------------------------------------------------------------------------
# options for code generation
#---------------------------------------------------------------------------------
ARCH	:=	-mcpu=750 -meabi -mhard-float

CFLAGS	:=	-g -Wall -O2 -ffunction-sections \
			$(ARCH) $(DEFINES)

CFLAGS	+=	$(INCLUDE) -D__WIIU__ -D__WUT__

CXXFLAGS	:= $(CFLAGS) -std=gnu++17

LDFLAGS	=	-g $(ARCH) -Wl,-Map,$(notdir $*.map)

LIBS	:= -lSDL2_mixer -lSDL2_image -lSDL2_ttf -lSDL2 \
           -lmpg123 -lvorbisidec -logg -lpng -ljpeg -lfreetype -lbz2 \
           -lcurl -lmbedtls -lmbedx509 -lmbedcrypto -lz -lm

#---------------------------------------------------------------------------------
# list of directories containing libraries, this must be the top level containing
# include and lib
#---------------------------------------------------------------------------------
LIBDIRS	:= $(PORTLIBS) $(WUT_ROOT)

#---------------------------------------------------------------------------------
# no real need to edit anything past this point unless you need to add additional
# rules for different file extensions
#---------------------------------------------------------------------------------
ifneq ($(BUILD),$(notdir $(CURDIR)))

export OUTPUT	:=	$(CURDIR)/$(TARGET)
export TOPDIR	:=	$(CURDIR)

export VPATH	:=	$(foreach dir,$(SOURCES),$(CURDIR)/$(dir)) \
					$(foreach dir,$(DATA),$(CURDIR)/$(dir))

export DEPSDIR	:=	$(CURDIR)/$(BUILD)

CFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
CPPFILES	:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.cpp)))
SFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.s)))
BINFILES	:=	$(foreach dir,$(DATA),$(notdir $(wildcard $(dir)/*.*)))

ifeq ($(strip $(CPPFILES)),)
	export LD	:=	$(CC)
else
	export LD	:=	$(CXX)
endif

export OFILES_SOURCES := $(CPPFILES:.cpp=.o) $(CFILES:.c=.o) $(SFILES:.s=.o)
export OFILES_BIN := $(addsuffix .o,$(BINFILES))
export OFILES := $(OFILES_BIN) $(OFILES_SOURCES)

export HFILES_BIN := $(addsuffix .h,$(subst .,_,$(BINFILES)))

export INCLUDE	:=	$(foreach dir,$(INCLUDES),-I$(CURDIR)/$(dir)) \
					$(foreach dir,$(LIBDIRS),-I$(dir)/include) \
					-I$(CURDIR)/$(BUILD)

export LIBPATHS	:=	$(foreach dir,$(LIBDIRS),-L$(dir)/lib)

export WUHBFLAGS := --name="$(APP_NAME)" --short-name="$(APP_SHORTNAME)" --author="$(APP_AUTHOR)"

ifneq ($(ICON),)
	export WUHBFLAGS += --icon="$(CURDIR)/$(ICON)"
endif
ifneq ($(TVSPLASH),)
	export WUHBFLAGS += --tv-image="$(CURDIR)/$(TVSPLASH)"
endif
ifneq ($(DRCSPLASH),)
	export WUHBFLAGS += --drc-image="$(CURDIR)/$(DRCSPLASH)"
endif
ifneq ($(CONTENT_DIR),)
	export WUHBFLAGS += --content="$(CURDIR)/$(CONTENT_DIR)"
endif

.PHONY: $(BUILD) clean all

all: $(BUILD)

$(BUILD):
	@[ -d $@ ] || mkdir -p $@
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile

clean:
	@echo clean ...
	@rm -fr $(BUILD) $(TARGET).rpx $(TARGET).elf $(TARGET).wuhb

else

DEPENDS	:=	$(OFILES:.o=.d)

$(OUTPUT).wuhb: $(OUTPUT).rpx
$(OUTPUT).rpx: $(OUTPUT).elf

$(OUTPUT).elf: $(OFILES)

%.bin.o %_bin.h : %.bin
	@echo $(notdir $<)
	@$(bin2o)

-include $(DEPENDS)

endif
