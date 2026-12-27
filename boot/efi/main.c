#include <efi.h>
#include <efilib.h>
#include "live.h"

extern UINT8 payload[], payload_end[];
EFI_STATUS install(EFI_HANDLE image);

typedef struct {
    UINT64 base, length;
    UINT32 type, attributes;
} __attribute__((packed)) Range;

static BOOLEAN supported(EFI_GRAPHICS_OUTPUT_MODE_INFORMATION *m) {
    return m->PixelFormat <= PixelBlueGreenRedReserved8BitPerColor &&
           m->HorizontalResolution >= 1024 && m->HorizontalResolution <= 1920 &&
           m->VerticalResolution >= 720 && m->VerticalResolution <= 1080 &&
           m->PixelsPerScanLine >= m->HorizontalResolution &&
           m->PixelsPerScanLine <= 4096;
}

static EFI_STATUS graphics(void) {
    EFI_GUID guid = EFI_GRAPHICS_OUTPUT_PROTOCOL_GUID;
    EFI_GRAPHICS_OUTPUT_PROTOCOL *gop;
    EFI_STATUS status = BS->LocateProtocol(&guid, NULL, (void **)&gop);
    if (EFI_ERROR(status)) return status;
    UINT32 best = 0, selected = 0;
    for (UINT32 i = 0; i < gop->Mode->MaxMode; i++) {
        EFI_GRAPHICS_OUTPUT_MODE_INFORMATION *mode;
        UINTN size;
        if (EFI_ERROR(gop->QueryMode(gop, i, &size, &mode))) continue;
        UINT32 area = mode->HorizontalResolution * mode->VerticalResolution;
        if (supported(mode) && area > best) {
            best = area;
            selected = i;
        }
        FreePool(mode);
    }
    if (!best) return EFI_UNSUPPORTED;
    if (selected != gop->Mode->Mode) {
        status = gop->SetMode(gop, selected);
        if (EFI_ERROR(status)) return status;
    }
    EFI_GRAPHICS_OUTPUT_MODE_INFORMATION *m = gop->Mode->Info;
    EFI_PHYSICAL_ADDRESS base = gop->Mode->FrameBufferBase;
    if (!supported(m) || !base ||
        gop->Mode->FrameBufferSize < m->PixelsPerScanLine * 4UL * m->VerticalResolution)
        return EFI_UNSUPPORTED;
    LIVE_INFO->signature = LIVE_SIGNATURE;
    LIVE_INFO->rgb = m->PixelFormat == PixelRedGreenBlueReserved8BitPerColor;
    LIVE_INFO->framebuffer = base;
    // Mirror the legacy mode block for the common desktop code.
    UINT8 *vbe = (UINT8 *)0x6100;
    SetMem(vbe, 256, 0);
    *(UINT16 *)(vbe + 16) = m->PixelsPerScanLine * 4;
    *(UINT16 *)(vbe + 18) = m->HorizontalResolution;
    *(UINT16 *)(vbe + 20) = m->VerticalResolution;
    vbe[25] = 32;
    *(UINT32 *)(vbe + 40) = (UINT32)base;
    return EFI_SUCCESS;
}

static EFI_STATUS reserve(UINTN start, UINTN bytes, EFI_MEMORY_TYPE type) {
    EFI_PHYSICAL_ADDRESS address = start;
    EFI_STATUS status = BS->AllocatePages(AllocateAddress, type, bytes / 4096, &address);
    if (EFI_ERROR(status)) Print(L"Memory unavailable at %x\r\n", start);
    return status;
}

static EFI_STATUS launch(EFI_HANDLE image) {
    static UINT8 map[128 * 1024] __attribute__((aligned(8)));
    EFI_STATUS status;
    for (int attempt = 0; attempt < 3; attempt++) {
        UINTN size = sizeof(map), key, stride;
        UINT32 version;
        status = BS->GetMemoryMap(&size, (void *)map, &key, &stride, &version);
        if (EFI_ERROR(status)) return status;
        Range *ranges = (Range *)0x5002;
        UINT16 count = 0;
        for (UINTN i = 0; i < size; i += stride) {
            EFI_MEMORY_DESCRIPTOR *d = (void *)(map + i);
            if (d->Type != EfiConventionalMemory || d->PhysicalStart >= 0x100000000ULL)
                continue;
            if (count >= (4096 - 2) / sizeof(Range)) return EFI_OUT_OF_RESOURCES;
            ranges[count++] = (Range){d->PhysicalStart, d->NumberOfPages * 4096, 1, 1};
        }
        if (!count) return EFI_OUT_OF_RESOURCES;
        *(UINT16 *)0x5000 = count;
        status = BS->ExitBootServices(image, key);
        if (status == EFI_INVALID_PARAMETER) continue;
        if (EFI_ERROR(status)) return status;
        __asm__ volatile("cli; cld; jmp *%0" :: "r"(0x10000UL) : "memory");
        __builtin_unreachable();
    }
    return EFI_ABORTED;
}

static void import_text(EFI_HANDLE image) {
    EFI_GUID guid = EFI_LOADED_IMAGE_PROTOCOL_GUID;
    EFI_LOADED_IMAGE *loaded;
    LIVE_INFO->import_size = 0;
    if (EFI_ERROR(BS->HandleProtocol(image, &guid, (void **)&loaded))) return;
    EFI_FILE_HANDLE root = LibOpenRoot(loaded->DeviceHandle);
    if (!root) return;
    EFI_FILE_HANDLE source;
    if (!EFI_ERROR(root->Open(root, &source, L"ATAKIN.TXT", EFI_FILE_MODE_READ, 0))) {
        EFI_FILE_INFO *info = LibFileInfo(source);
        if (info && !(info->Attribute & EFI_FILE_DIRECTORY) && info->FileSize <= LIVE_IMPORT_LIMIT) {
            UINTN size = info->FileSize;
            if (!EFI_ERROR(source->Read(source, &size, LIVE_IMPORT)) && size == info->FileSize)
                LIVE_INFO->import_size = size;
        }
        if (info) FreePool(info);
        source->Close(source);
    }
    root->Close(root);
}

EFI_STATUS efi_main(EFI_HANDLE image, EFI_SYSTEM_TABLE *table) {
    InitializeLib(image, table);
    ST->ConOut->ClearScreen(ST->ConOut);
    Print(L"Atak OS A2  /  x86_64 UEFI\r\n\r\n"
          L"Enter   Start desktop (RAM only, changes are lost on reboot)\r\n"
          L"N       Start with dedicated QEMU AtakFS v1 NVMe disk\r\n"
          L"I       Install boot files on a prepared ATAKDEST volume\r\n"
          L"Esc     Return to firmware\r\n\r\nStarting in 6 seconds...\r\n");
    EFI_INPUT_KEY key;
    BOOLEAN persistent = FALSE;
    if (WaitForSingleEvent(ST->ConIn->WaitForKey, 60000000) == EFI_SUCCESS &&
        ST->ConIn->ReadKeyStroke(ST->ConIn, &key) == EFI_SUCCESS) {
        if (key.ScanCode == SCAN_ESC) return EFI_ABORTED;
        persistent = key.UnicodeChar == 'n' || key.UnicodeChar == 'N';
        if (key.UnicodeChar == 'i' || key.UnicodeChar == 'I') {
            EFI_STATUS result = install(image);
            Print(L"Install: %r. Press any key to return.\r\n", result);
            WaitForSingleEvent(ST->ConIn->WaitForKey, 0);
            ST->ConIn->ReadKeyStroke(ST->ConIn, &key);
            return result;
        }
    }
    EFI_STATUS status;
    EFI_PHYSICAL_ADDRESS surfaces = 0x3fffffff;
    status = reserve(0x5000, 8192, EfiLoaderData);
    if (!EFI_ERROR(status)) status = reserve(0x10000, 0x7f000, EfiLoaderCode);
    if (!EFI_ERROR(status)) status = reserve(0x100000, 0x200000, EfiLoaderData);
    if (!EFI_ERROR(status)) status = BS->AllocatePages(AllocateMaxAddress, EfiLoaderData,
        (4 * LIVE_SURFACE_SIZE + LIVE_DISK_SIZE) / 4096, &surfaces);
    if (!EFI_ERROR(status)) status = graphics();
    if (EFI_ERROR(status)) {
        Print(L"Cannot start Atak: %r\r\n", status);
        BS->Stall(5000000);
        return status;
    }
    LIVE_INFO->surfaces = surfaces;
    LIVE_INFO->persistent = persistent;
    SetMem((void *)surfaces, 4 * LIVE_SURFACE_SIZE + LIVE_DISK_SIZE, 0);
    CopyMem((void *)LIVE_DISK_BASE, payload, payload_end - payload);
    import_text(image);
    CopyMem((void *)0x10000, payload + 18 * 512, 0x7f000);
    return launch(image);
}
