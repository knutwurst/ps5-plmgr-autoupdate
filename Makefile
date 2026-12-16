SRCS := src/main.c src/au.c src/json.c src/http.c src/platform_ps5.c
BIN  := ps5-plmgr-autoupdate.elf

ifdef PS5_PAYLOAD_SDK
    include $(PS5_PAYLOAD_SDK)/toolchain/prospero.mk
    CFLAGS := -g -O2 -Wall -Werror -Isrc
endif

all: $(BIN)

$(BIN): $(SRCS) $(wildcard src/*.h)
	$(if $(PS5_PAYLOAD_SDK),,$(error PS5_PAYLOAD_SDK is undefined))
	$(CC) $(CFLAGS) -o $@ $(SRCS)

# host side, no SDK needed
HOSTCC ?= cc
HOSTFLAGS := -g -O1 -Wall -Wextra -Werror -Isrc -fsanitize=address,undefined \
             -fno-sanitize-recover=undefined

build/test_unit: tests/test_unit.c src/au.c src/json.c
	mkdir -p build
	$(HOSTCC) $(HOSTFLAGS) -o $@ $^

# the whole program against a mock Payload Manager (tests/mock_pm.py)
build/host_main: src/main.c src/au.c src/json.c src/http.c src/platform_host.c
	mkdir -p build
	$(HOSTCC) $(HOSTFLAGS) -DAU_PM_PORT=18084 -DAU_START_DELAY_S=0 \
	  -DAU_RETRY_S=0 -DAU_BUSY_WAIT_S=0 -DAU_DATA_DIR='"build/data"' -o $@ $^

test: build/test_unit build/host_main
	build/test_unit
	python3 tests/run_mock.py

clean:
	rm -rf $(BIN) build

.PHONY: all test clean
