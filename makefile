# plain "make" builds the desktop / pi game
.DEFAULT_GOAL := stewie

UNAME := $(shell uname -n)
ifeq ($(UNAME),raspberrypi)
LDFLAGS += -pthread -lpigpio -lrt
CFLAGS += -DRASPBERRY -O3
else
ADD_OBJS = linux/portable.o
LDFLAGS += -pthread
CFLAGS+=-ggdb -Wall -Wfatal-errors -Wno-unused-variable -Wno-unused-function 
SANITIZERS=-fsanitize=address -fno-omit-frame-pointer -Wno-format-security
#SANITIZERS+=-fsanitize=leak 
#SANITIZERS+=-fsanitize=memory 
SANITIZERS+=-fsanitize=undefined 
CFLAGS+=$(SANITIZERS)
LDFLAGS+=$(SANITIZERS)
endif

src = $(wildcard *.c)
obj = $(src:.c=.o) $(ADD_OBJS)

# -MMD writes a .d per object listing the headers it used, so a header
# change rebuilds what includes it
%.o: %.c
	$(CC) $(CFLAGS) -MMD -MP -I. -o $@ -c $<

stewie: $(obj)
	$(CC) -o $@ $^ $(LDFLAGS)

.PHONY: clean
clean:
	rm -f $(obj) $(obj:.o=.d) stewie




# pico build lives in build/ (cmake); these just delegate to it
BUILD_DIR ?= build

.PHONY: pico flash
pico:
	cmake --build $(BUILD_DIR)

flash:
	cmake --build $(BUILD_DIR) --target flash

# header dependencies from -MMD, last so none of their rules become the default
-include $(obj:.o=.d)
