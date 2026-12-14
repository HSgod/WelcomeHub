PS5_HOST ?= ps5
PS5_PORT ?= 9021

ifdef PS5_PAYLOAD_SDK
    include $(PS5_PAYLOAD_SDK)/toolchain/prospero.mk
else
    $(error PS5_PAYLOAD_SDK is undefined)
endif

PAYLOAD_VERSION ?= v2.0.0
ELF := WelcomeHubActivator-$(PAYLOAD_VERSION).elf
SQLITE_DIR := ../third_party/sqlite
SOURCES := main.c wh_db.c $(SQLITE_DIR)/sqlite3.c
HEADERS := wh_db.h $(SQLITE_DIR)/sqlite3.h
CPPFLAGS := -I$(SQLITE_DIR) -DWELCOMEHUB_PAYLOAD_VERSION=\"$(PAYLOAD_VERSION)\"
CFLAGS := -Wall -Werror -Os
LDLIBS :=

.PHONY: all clean test

all: $(ELF)

$(ELF): $(SOURCES) $(HEADERS)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $(SOURCES) $(LDLIBS)

clean:
	rm -f $(ELF)

test: $(ELF)
	$(PS5_DEPLOY) -h $(PS5_HOST) -p $(PS5_PORT) $^
