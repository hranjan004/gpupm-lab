CC ?= cc
CPPFLAGS += -Iinclude -Iuserspace
CFLAGS ?= -O2 -g
CFLAGS += -std=c11 -Wall -Wextra -Werror -Wpedantic
LDLIBS += -pthread
COMMON = core/pm_model.c userspace/emulator.c
.PHONY: all test sanitize clean module guest image
all: build/pmctl build/test_model
build:
	mkdir -p $@
build/pmctl: userspace/pmctl.c $(COMMON) include/pm_model.h userspace/emulator.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) userspace/pmctl.c $(COMMON) $(LDLIBS) -o $@
build/test_model: tests/test_model.c $(COMMON) include/pm_model.h userspace/emulator.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) tests/test_model.c $(COMMON) $(LDLIBS) -o $@
test: all
	./build/test_model
	./tests/cli-test.sh
	./build/pmctl --emulate stress 8 40
	./build/pmctl --emulate bench 100
sanitize:
	$(MAKE) clean
	$(MAKE) CFLAGS='-O1 -g -std=c11 -Wall -Wextra -Werror -Wpedantic -fsanitize=address,undefined -fno-omit-frame-pointer' test
module:
	$(MAKE) -C $(KDIR) M=$(CURDIR)/kernel W=1 modules
image:
	docker build --platform linux/arm64 -t gpupm-lab-builder:bookworm .
guest:
	docker run --rm --platform linux/arm64 -v "$(CURDIR):/src" gpupm-lab-builder:bookworm
clean:
	rm -rf build

ifeq ($(shell uname -s),Darwin)
SHARED_EXT = dylib
SHARED_FLAG = -dynamiclib
else
SHARED_EXT = so
SHARED_FLAG = -shared
endif
.PHONY: dashboard dashboard-test fpga fpga-test
build/libgpupm.$(SHARED_EXT): userspace/bridge.c $(COMMON) include/pm_model.h userspace/emulator.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -fPIC $(SHARED_FLAG) $(LDFLAGS) userspace/bridge.c $(COMMON) $(LDLIBS) -o $@
dashboard: build/libgpupm.$(SHARED_EXT)
	python3 dashboard/server.py
dashboard-test: build/libgpupm.$(SHARED_EXT)
	python3 -m unittest discover -s dashboard -p 'test_*.py' -v
fpga:
	$(MAKE) -C fpga
fpga-test:
	$(MAKE) -C fpga test
