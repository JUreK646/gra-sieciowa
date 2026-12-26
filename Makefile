# Budowanie natywnej gry (Linux). Użycie:  make -j8   ->  build/operator
#                                          make run
#                                          make release

CXX      ?= g++
CC       ?= gcc
BUILD    ?= build
MODE     ?= release

TP       := engine/third_party
INCLUDES := -Iengine/src -I$(TP)/glad/include -I$(TP)/glfw-3.4/include -I$(TP)/glm -I$(TP)/stb \
            -I$(TP)/nanosvg -I$(TP)/json -I$(TP)/miniaudio
GLFW_INC := -I$(TP)/glfw-3.4/include -I$(TP)/xroot/usr/include

ifeq ($(MODE),debug)
  OPT := -O0 -g -DDEBUG
else
  OPT := -O2 -g1 -DNDEBUG
endif

CXXFLAGS := -std=c++20 $(OPT) -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers $(INCLUDES) -MMD -MP
CFLAGS   := $(OPT) -MMD -MP
LDLIBS   := -ldl -lpthread -lm -lX11

GLFW_SRC := context.c init.c input.c monitor.c platform.c vulkan.c window.c egl_context.c osmesa_context.c \
            null_init.c null_monitor.c null_window.c null_joystick.c posix_module.c posix_time.c posix_thread.c \
            posix_poll.c x11_init.c x11_monitor.c x11_window.c xkb_unicode.c glx_context.c linux_joystick.c
GLFW_OBJ := $(patsubst %.c,$(BUILD)/glfw/%.o,$(GLFW_SRC))

SRC      := $(shell find engine/src -name '*.cpp')
OBJ      := $(patsubst engine/src/%.cpp,$(BUILD)/obj/%.o,$(SRC))
GLAD_OBJ := $(BUILD)/glad/gl.o

TARGET   := $(BUILD)/operator

all: $(TARGET)

$(TARGET): $(OBJ) $(GLAD_OBJ) $(GLFW_OBJ)
	$(CXX) -o $@ $^ $(LDLIBS)
	@echo "Zbudowano $@"

$(BUILD)/obj/%.o: engine/src/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD)/glad/gl.o: $(TP)/glad/src/gl.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -I$(TP)/glad/include -c $< -o $@

$(BUILD)/glfw/%.o: $(TP)/glfw-3.4/src/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -D_GLFW_X11 -D_DEFAULT_SOURCE $(GLFW_INC) -c $< -o $@

run: $(TARGET)
	./$(TARGET)

clean:
	rm -rf $(BUILD)/obj $(TARGET)

.PHONY: all run clean

-include $(OBJ:.o=.d) $(GLFW_OBJ:.o=.d)

# miniaudio: duży nagłówek z ostrzeżeniami – kompilujemy bez nich
$(BUILD)/obj/core/audio.o: CXXFLAGS += -w
