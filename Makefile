include mkfiles/config.mk

GRUB_CONFIG         := iso/boot/grub/grub.cfg
ISO_DIR             := $(BUILD_DIR)/iso
ISO_FILE            := $(BUILD_DIR)/opal-os.iso

KERNEL_BIN          := kernel/$(BUILD_DIR)/kernel.sys
START_BIN           := start/$(BUILD_DIR)/start.elf

QEMU_FLAGS          := -m 128 -serial stdio -no-reboot -boot order=dc
QEMU_HDDS           := $(foreach disk,$(wildcard hda.img hdb.img hdd.img),-$(basename $(disk)) $(disk))

ifeq ($(UEFI),1)
UEFI_FIRMWARE       ?= /usr/share/ovmf/OVMF.fd
override QEMU_FLAGS += -bios $(UEFI_FIRMWARE)
endif # UEFI
ifeq ($(QEMU_DISPNONE),1)
override QEMU_FLAGS += -display none
endif # QEMU_DISPNONE

ifeq ($(TEST),1)
QEMU_DEBUG_EXIT     ?= 1
endif # TEST

ifeq ($(QEMU_DEBUG_EXIT),1)
override QEMU_FLAGS += -device isa-debug-exit,iobase=0x501,iosize=0x02
endif # QEMU_DEBUG_EXIT

ifeq ($(QEMU_GDB),1)
override QEMU_FLAGS += -s -S
endif # QEMU_GDB

SUBDIRS             := kernel start libkc libkubsan

.DEFAULT_GOAL := all
.PHONY: all build FORCE iso run dbg disk-images gen clean-gen clean fullclean test clean-test
.NOTPARALLEL:

all: build

build: $(KERNEL_BIN)

iso: $(ISO_FILE)

$(KERNEL_BIN): FORCE
	$(MAKE) -C kernel build

$(START_BIN): FORCE
	$(MAKE) -C start build

$(ISO_FILE): $(KERNEL_BIN) $(START_BIN) $(GRUB_CONFIG) Makefile
	rm -rf $(ISO_DIR)
	@mkdir -p $(ISO_DIR)/boot/grub
	cp $(GRUB_CONFIG) $(ISO_DIR)/boot/grub/grub.cfg
	cp $(KERNEL_BIN) $(ISO_DIR)/boot/kernel.sys
	cp $(START_BIN) $(ISO_DIR)/boot/start.elf
	grub-mkrescue -o $@ $(ISO_DIR)

run: iso
	qemu-system-x86_64 $(QEMU_FLAGS) $(QEMU_HDDS) -cdrom $(ISO_FILE) -D qemu.log; \
	status=$$?; \
	if [ "$(QEMU_DEBUG_EXIT)" = "1" ]; then \
		if [ $$status -eq 33 ]; then exit 0; fi; \
		if [ $$status -eq 35 ]; then exit 1; fi; \
		exit 2; \
	fi; \
	exit $$status

dbg:
	$(MAKE) run QEMU_GDB=1

disk-images:
	qemu-img create -f qcow2 hda.img 32M
	qemu-img create -f qcow2 hdb.img 16M
	qemu-img create -f qcow2 hdd.img 8M

gen clean-gen:
	for dir in $(SUBDIRS); do \
		$(MAKE) -C $$dir $@ || exit 1; \
	done

clean fullclean:
	for dir in $(SUBDIRS); do \
		$(MAKE) -C $$dir $@ || exit 1; \
	done
	-rm -rf $(if $(filter clean,$@),$(BUILD_DIR),build)

test:
	$(MAKE) run TEST=1

clean-test:
	$(MAKE) clean TEST=1
