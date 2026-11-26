export DEVELOPER_DIR := /Applications/Xcode_27.1.app/Contents/Developer
LEGACY_SDK ?= $(HOME)/Developer/SDKs/iPhoneOS10.3.sdk
COMMON := -std=c11 -Wall -Wextra -Wshadow -Wstrict-prototypes -Iinclude -O2
DEVICE := -arch armv7 -marm -miphoneos-version-min=10.0 -isysroot "$(LEGACY_SDK)" -Wl,-segalign,4000
SOURCES := src/main.c src/battery.c src/output.c src/assertions.c src/power_sources.c
BIN := build/ipadcharge

SDK_FRAMEWORKS := $(LEGACY_SDK)/System/Library/Frameworks
CF_STUB := build/CoreFoundation.tbd
IO_STUB := build/IOKit.tbd

.PHONY: all clean inspect test
all: $(BIN)

$(BIN): $(SOURCES) src/registry.c include/battery.h include/assertions.h Makefile $(CF_STUB) $(IO_STUB) build/libSystem.tbd | build
	xcrun --sdk iphoneos clang $(COMMON) $(DEVICE) $(SOURCES) src/registry.c $(CF_STUB) $(IO_STUB) -Lbuild -o $@

build/libSystem.tbd: $(LEGACY_SDK)/usr/lib/libSystem.tbd | build
	xcrun tapi archive --extract armv7 "$<" -o $@

$(CF_STUB): $(SDK_FRAMEWORKS)/CoreFoundation.framework/CoreFoundation.tbd | build
	xcrun tapi archive --extract armv7 "$<" -o $@

$(IO_STUB): $(SDK_FRAMEWORKS)/IOKit.framework/IOKit.tbd | build
	xcrun tapi archive --extract armv7 "$<" -o $@

build:
	mkdir -p $@

inspect: $(BIN)
	file $(BIN)
	xcrun otool -hv -l -L $(BIN)
	xcrun nm -nm $(BIN)
	xcrun otool -tvV -p _main $(BIN) | head -20

build/fixture-cli: $(SOURCES) tests/fixture_reader.c include/battery.h include/assertions.h Makefile | build
	xcrun --sdk macosx clang $(COMMON) $(SOURCES) tests/fixture_reader.c -Wl,-export_dynamic -framework CoreFoundation -o $@

test: build/fixture-cli
	python3 -m unittest discover -s tests -v

clean:
	$(RM) -r build

# Opt-in build only. Deployment and execution require separate approval.
build/lifecycle: experiments/lifecycle.c Makefile $(CF_STUB) build/libSystem.tbd | build
	xcrun --sdk iphoneos clang $(COMMON) $(DEVICE) experiments/lifecycle.c $(CF_STUB) -Lbuild -o $@

# One-shot supervised trial, with its own fixed type and deadline.
build/feasibility: experiments/lifecycle.c Makefile $(CF_STUB) build/libSystem.tbd | build
	xcrun --sdk iphoneos clang $(COMMON) $(DEVICE) -DIPADCHARGE_FEASIBILITY $< $(CF_STUB) -Lbuild -o $@

SDKDIR := $(LEGACY_SDK)/System/Library/Frameworks
build/CoreGraphics.tbd build/UIKit.tbd build/Foundation.tbd: | build
	xcrun tapi archive --extract armv7 "$(SDKDIR)/$(@F:.tbd=).framework/$(@F)" -o $@
build/libobjc.tbd: | build
	xcrun tapi archive --extract armv7 "$(LEGACY_SDK)/usr/lib/libobjc.tbd" -o $@

MANAGEMENT := controller/legacy.c controller/shared.c src/registry.c src/battery.c src/power_sources.c
MAN_LIBS := $(CF_STUB) $(IO_STUB) -Lbuild
build/ipadcharged: controller/main.c $(MANAGEMENT) controller/shared.h $(CF_STUB) $(IO_STUB) build/libSystem.tbd
	xcrun --sdk iphoneos clang $(COMMON) $(DEVICE) controller/main.c $(MANAGEMENT) $(MAN_LIBS) -o $@
build/gui/iPadCharge: app/Main.m $(MANAGEMENT) controller/shared.h $(CF_STUB) $(IO_STUB) build/Foundation.tbd build/UIKit.tbd build/CoreGraphics.tbd build/libobjc.tbd build/libSystem.tbd
	@mkdir -p build/gui build/frameworks/Foundation.framework
	@ln -sf ../../Foundation.tbd build/frameworks/Foundation.framework/Foundation.tbd
	xcrun --sdk iphoneos clang $(COMMON) $(DEVICE) -Wl,-F,build/frameworks -fobjc-arc -fblocks -Icontroller app/Main.m $(MANAGEMENT) build/UIKit.tbd build/Foundation.tbd build/CoreGraphics.tbd build/libobjc.tbd $(MAN_LIBS) -o $@

build/ipadchargectl: controller/cli.c controller/shared.c controller/shared.h controller/legacy.c build/libSystem.tbd
	xcrun --sdk iphoneos clang $(COMMON) $(DEVICE) controller/cli.c controller/shared.c controller/legacy.c -Lbuild -o $@

.PHONY: package
package: $(BIN) build/ipadcharged build/ipadchargectl build/gui/iPadCharge
	python3 packaging/bundle.py
