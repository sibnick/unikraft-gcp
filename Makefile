# SPDX-License-Identifier: BSD-3-Clause
# Unikraft on Google Cloud Platform build and validation harness

.PHONY: all prepare build test test-host test-sanitize format-check license-check lint clean teardown

CC ?= cc
CLANG_FORMAT ?= clang-format
HOST_CFLAGS ?= -Wall -Wextra -Werror -std=c11 -D_POSIX_C_SOURCE=200809L

# The legacy driver and sample sources predate a repository style file.
# Keep this check focused on the new host-test sources instead of
# rewriting those files in a separate formatting sweep.
FORMAT_SRCS = tests/test_tfb_http.c tests/test_respq.c tests/tfb_http.h tests/tfb_respq.h
LICENSE_SRCS = $(shell find drivers samples tests -type f \( -name '*.c' -o -name '*.h' \) -not -path '*/build/*' -not -path '*/.unikraft/*' | sort)
LICENSE_BAD = $(shell grep -L "SPDX-License-Identifier: BSD-3-Clause" $(LICENSE_SRCS) 2>/dev/null)

all: build

prepare:
	@./scripts/prepare-unikraft.sh

build: prepare test-host
	@$(MAKE) -C samples/helloworld defconfig
	@$(MAKE) -C samples/helloworld -j$$(nproc)
	@$(MAKE) -C samples/networkload defconfig
	@$(MAKE) -C samples/networkload -j$$(nproc)
	@$(MAKE) -C samples/httpreply defconfig
	@$(MAKE) -C samples/httpreply -j$$(nproc)
	@$(MAKE) -C samples/low-latency-hft defconfig
	@$(MAKE) -C samples/low-latency-hft -j$$(nproc)
	@$(MAKE) -C samples/gate-rss defconfig
	@$(MAKE) -C samples/gate-rss -j$$(nproc)
	@$(MAKE) -C samples/httpreply-mc defconfig
	@$(MAKE) -C samples/httpreply-mc -j$$(nproc)

test-host:
	@$(CC) $(HOST_CFLAGS) -Idrivers/gve/include tests/test_gve.c -o /tmp/test_gve
	@/tmp/test_gve
	@rm -f /tmp/test_gve
	@$(CC) $(HOST_CFLAGS) -Isamples/common tests/test_http_close.c -o /tmp/test_http_close
	@/tmp/test_http_close
	@rm -f /tmp/test_http_close
	@$(CC) $(HOST_CFLAGS) -Itests tests/test_tfb_http.c -o /tmp/test_tfb_http
	@/tmp/test_tfb_http
	@rm -f /tmp/test_tfb_http
	@$(CC) $(HOST_CFLAGS) -Itests tests/test_respq.c -o /tmp/test_respq -pthread
	@/tmp/test_respq
	@rm -f /tmp/test_respq
	@bash tests/test_evidence_store.sh
	@bash tests/test_gate_logic.sh
	@bash tests/test_ab_report.sh

test-sanitize: HOST_CFLAGS += -O0 -g -fno-omit-frame-pointer -fsanitize=address,undefined
test-sanitize: test-host

format-check:
	@$(CLANG_FORMAT) --dry-run --Werror $(FORMAT_SRCS)

license-check:
	@if [ -n "$(LICENSE_BAD)" ]; then \
		echo "license-check: missing or wrong SPDX header:"; \
		for f in $(LICENSE_BAD); do echo "  $$f"; done; \
		exit 1; \
	fi
	@echo "license-check: $(words $(LICENSE_SRCS)) files carry BSD-3-Clause"

lint:
	@# Run from scripts/ so ShellCheck resolves the source= directives.
	@# Older hosts without ShellCheck skip instead of failing the build.
	@command -v shellcheck >/dev/null || { echo "lint: shellcheck not installed, skipping"; exit 0; }
	@cd scripts && shellcheck -x *.sh lib/*.sh && echo "lint: shellcheck clean"

test: build
	@# timeout 60 stops a unikernel that never powers off. Without it
	@# make test hangs forever. Ticket 4347c2a8e6 N6.
	@timeout 60 qemu-system-x86_64 -kernel samples/helloworld/build/helloworld_qemu-x86_64 -device virtio-net-pci -nographic

clean:
	@$(MAKE) -C samples/helloworld clean
	@rm -rf samples/helloworld/build
	@$(MAKE) -C samples/networkload clean
	@rm -rf samples/networkload/build
	@$(MAKE) -C samples/httpreply clean
	@rm -rf samples/httpreply/build
	@$(MAKE) -C samples/low-latency-hft clean
	@rm -rf samples/low-latency-hft/build
	@rm -rf samples/low-latency-hft/bin
	@$(MAKE) -C samples/gate-rss clean
	@rm -rf samples/gate-rss/build
	@$(MAKE) -C samples/httpreply-mc clean
	@rm -rf samples/httpreply-mc/build

teardown:
	@# The run id is mandatory. A teardown with no run id deletes
	@# every ukg- resource in the project. Set UKG_TEARDOWN_ALL=1
	@# to allow that sweep. Ticket f3df948f2c.
	@if [ -z "$(RUN)" ] && [ "$${UKG_TEARDOWN_ALL:-0}" != "1" ]; then \
		echo "[ERROR] Missing run id." ; \
		echo "[ERROR] Usage: make teardown RUN=<run-id>" ; \
		echo "[ERROR] Example: make teardown RUN=ukg-1026-213005-4242" ; \
		echo "[ERROR] To sweep every ukg- resource on purpose, run:" ; \
		echo "[ERROR] UKG_TEARDOWN_ALL=1 make teardown" ; \
		exit 2 ; \
	fi
	@./scripts/gcp_teardown.sh $(RUN)
