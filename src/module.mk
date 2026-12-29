# The program around the engines, for ScummVM's Makefile. scripts/prepare.sh puts this folder there as backends/platform/pogue
MODULE := backends/platform/pogue

MODULE_OBJS := \
	events.o \
	graphics.o \
	input.o \
	letters.o \
	library.o \
	link.o \
	main.o \
	net.o \
	peers.o \
	play.o \
	pogue_overlay_gl.o \
	pogue_controllers.o \
	pogue_overlay_sdl3.o \
	pogue_update.o \
	screen.o \
	script.o \
	settings.o \
	sound.o \
	system.o \
	video.o \
	watch.o \
	words.o

# Newer C++ than the engines, and the standard library, which they go without
$(MODULE)/%.o: CXXFLAGS += -std=c++17 -fexceptions -Wextra -Wno-reorder -Wno-unused-parameter
$(MODULE)/%.o: CPPFLAGS += -I$(srcdir)/backends/platform/pogue
$(MODULE)/peers.o: CPPFLAGS += -D_GNU_SOURCE

# (this isn't in the list of parts that rules.mk knows)
MODULE_OBJS := $(addprefix $(MODULE)/, $(MODULE_OBJS))
OBJS := $(MODULE_OBJS) $(OBJS)
# pogue-overlay and SDL, which opens the desktop's libraries as it needs them
LIBS += -lpogue_overlay -lSDL3 -lpthread -ldl -lm
MODULE_DIRS += $(sort $(dir $(MODULE_OBJS)))
