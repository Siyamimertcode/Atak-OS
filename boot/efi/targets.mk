EFI_DIR := obj/efi
EFI_PREFIX ?= $(if $(wildcard obj/efi/local/usr/include/efi/efi.h),obj/efi/local/usr,/usr)
EFI_LIB := $(EFI_PREFIX)/lib
EFI_INC := $(EFI_PREFIX)/include/efi
EFI_FLAGS := -I$(EFI_INC) -I$(EFI_INC)/x86_64 -Ikernel/core -DGNU_EFI_USE_MS_ABI \
             -fpic -ffreestanding -fshort-wchar -fno-stack-protector -mno-red-zone \
             -maccumulate-outgoing-args -Wall -Wextra -Werror -Os
EFI_IMAGE := $(EFI_DIR)/Atak-OS-A2-UEFI.img

.PHONY: uefi test-uefi test-journal test-storage
test-journal:
	@mkdir -p $(OBJ_DIR)
	$(CC) -std=c11 -Wall -Wextra -Werror -Ikernel/core -Ikernel/fs -Ikernel/drivers/storage \
		tests/journal.c kernel/fs/journal.c -o $(OBJ_DIR)/journal-test
	./$(OBJ_DIR)/journal-test
	PYTHONPATH=tools python3 -m unittest discover -s tests -p test_atakfs.py

test-storage: test-journal uefi
	python3 tests/storage_qemu.py

$(X86_64_OBJ_DIR)/arch/x86_64/nvme.o $(X86_64_OBJ_DIR)/drivers/storage/storage.o \
$(X86_64_OBJ_DIR)/fs/journal.o $(X86_64_OBJ_DIR)/fs/fs.o \
$(I386_OBJ_DIR)/fs/journal.o $(I386_OBJ_DIR)/fs/fs.o: kernel/fs/journal.h
$(X86_64_OBJ_DIR)/drivers/storage/storage.o $(X86_64_OBJ_DIR)/drivers/display/vbe.o \
$(X86_64_OBJ_DIR)/arch/x86_64/paging.o $(X86_64_OBJ_DIR)/core/kernel.o \
$(X86_64_OBJ_DIR)/apps/desktop.o: kernel/core/live.h
uefi: $(EFI_IMAGE)

$(EFI_DIR)/%.o: boot/efi/%.c kernel/core/live.h boot/efi/targets.mk
	@mkdir -p $(@D)
	$(CC) $(EFI_FLAGS) -c $< -o $@

$(EFI_DIR)/payload.o: boot/efi/payload.asm $(X86_64_IMAGE)
	@mkdir -p $(@D)
	$(AS) -f elf64 $< -o $@

$(EFI_DIR)/BOOTX64.EFI: $(EFI_DIR)/main.o $(EFI_DIR)/install.o $(EFI_DIR)/payload.o
	$(LD) -nostdlib -znocombreloc -z noexecstack -T $(EFI_LIB)/elf_x86_64_efi.lds \
		-shared -Bsymbolic --no-undefined $(EFI_LIB)/crt0-efi-x86_64.o $^ \
		-L$(EFI_LIB) -lefi -lgnuefi -o $(EFI_DIR)/loader.so
	$(OBJCOPY) -j .text -j .sdata -j .data -j .dynamic -j .dynsym -j .rel \
		-j .rela -j .reloc --target=efi-app-x86_64 $(EFI_DIR)/loader.so $@

$(EFI_IMAGE): $(EFI_DIR)/BOOTX64.EFI tools/uefi_image.py
	python3 tools/uefi_image.py

test-uefi: uefi
	python3 tests/uefi_qemu.py
