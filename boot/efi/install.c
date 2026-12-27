#include <efi.h>
#include <efilib.h>

#define BOOT_FILE L"\\EFI\\BOOT\\BOOTX64.EFI"
#define CREATE (EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE | EFI_FILE_MODE_CREATE)

static EFI_STATUS find_target(EFI_HANDLE source, EFI_FILE_HANDLE *target) {
    EFI_GUID guid = EFI_SIMPLE_FILE_SYSTEM_PROTOCOL_GUID;
    EFI_HANDLE *handles;
    UINTN count;
    EFI_STATUS status = LibLocateHandle(ByProtocol, &guid, NULL, &count, &handles);
    if (EFI_ERROR(status)) return status;
    status = EFI_NOT_FOUND;
    for (UINTN i = 0; i < count; i++) {
        if (handles[i] == source) continue;
        EFI_FILE_HANDLE root = LibOpenRoot(handles[i]);
        if (!root) continue;
        EFI_FILE_SYSTEM_INFO *info = LibFileSystemInfo(root);
        BOOLEAN matches = info && !info->ReadOnly && !StrCmp(info->VolumeLabel, L"ATAKDEST");
        if (info) FreePool(info);
        if (!matches) {
            root->Close(root);
            continue;
        }
        if (*target) {
            root->Close(root);
            Print(L"Multiple ATAKDEST volumes. Disconnect all but one.\r\n");
            status = EFI_ABORTED;
            break;
        }
        *target = root;
        EFI_DEVICE_PATH *path = DevicePathFromHandle(handles[i]);
        CHAR16 *name = path ? DevicePathToStr(path) : NULL;
        if (name) {
            Print(L"Target: %s\r\n", name);
            FreePool(name);
        }
        status = EFI_SUCCESS;
    }
    FreePool(handles);
    return status;
}

static EFI_STATUS copy_loader(EFI_FILE_HANDLE root, EFI_FILE_HANDLE source) {
    EFI_FILE_HANDLE existing, directory, dest;
    EFI_STATUS status = root->Open(root, &existing, L"EFI", EFI_FILE_MODE_READ, 0);
    if (status == EFI_SUCCESS) {
        existing->Close(existing);
        Print(L"Refusing to modify an existing EFI directory.\r\n");
        return EFI_ACCESS_DENIED;
    }
    if (status != EFI_NOT_FOUND) return status;
    EFI_FILE_SYSTEM_INFO *info = LibFileSystemInfo(root);
    EFI_FILE_INFO *file = LibFileInfo(source);
    if (!info || !file || !file->FileSize || file->FileSize > 32 * 1024 * 1024 ||
        info->FreeSpace < file->FileSize + 1024 * 1024) {
        if (info) FreePool(info);
        if (file) FreePool(file);
        return EFI_VOLUME_FULL;
    }
    UINTN size = file->FileSize;
    Print(L"ATAKDEST  %ld MiB\r\n", info->VolumeSize >> 20);
    FreePool(info);
    FreePool(file);
    Print(L"Create " BOOT_FILE L" on ATAKDEST?\r\n"
          L"Only boot files persist. Press Y to install, any other key to cancel.\r\n");
    EFI_INPUT_KEY key;
    if (WaitForSingleEvent(ST->ConIn->WaitForKey, 0) != EFI_SUCCESS ||
        ST->ConIn->ReadKeyStroke(ST->ConIn, &key) != EFI_SUCCESS ||
        (key.UnicodeChar != 'y' && key.UnicodeChar != 'Y')) return EFI_ABORTED;

    UINT8 *data = AllocatePool(size);
    if (!data) return EFI_OUT_OF_RESOURCES;
    UINTN n = size;
    status = source->Read(source, &n, data);
    if (EFI_ERROR(status) || n != size) {
        status = EFI_DEVICE_ERROR;
        goto done;
    }
    status = root->Open(root, &directory, L"EFI", CREATE, EFI_FILE_DIRECTORY);
    if (EFI_ERROR(status)) goto done;
    directory->Close(directory);
    status = root->Open(root, &directory, L"EFI\\BOOT", CREATE, EFI_FILE_DIRECTORY);
    if (EFI_ERROR(status)) goto done;
    directory->Close(directory);
    status = root->Open(root, &dest, BOOT_FILE, CREATE, 0);
    if (EFI_ERROR(status)) goto done;
    status = dest->Write(dest, &n, data);
    if (EFI_ERROR(status) || n != size || EFI_ERROR(dest->Flush(dest)) ||
        EFI_ERROR(dest->SetPosition(dest, 0))) {
        status = EFI_DEVICE_ERROR;
    } else {
        UINT8 check[1024];
        for (UINTN off = 0; off < size; off += n) {
            UINTN want = size - off < sizeof(check) ? size - off : sizeof(check);
            n = want;
            status = dest->Read(dest, &n, check);
            if (EFI_ERROR(status) || n != want || CompareMem(check, data + off, n)) {
                status = EFI_DEVICE_ERROR;
                break;
            }
        }
    }
    if (EFI_ERROR(status)) dest->Delete(dest);
    else status = dest->Close(dest);
done:
    FreePool(data);
    return status;
}

EFI_STATUS install(EFI_HANDLE image) {
    EFI_GUID guid = EFI_LOADED_IMAGE_PROTOCOL_GUID;
    EFI_LOADED_IMAGE *loaded;
    EFI_STATUS status = BS->HandleProtocol(image, &guid, (void **)&loaded);
    if (EFI_ERROR(status)) return status;
    EFI_FILE_HANDLE target = NULL;
    status = find_target(loaded->DeviceHandle, &target);
    if (status == EFI_SUCCESS) {
        EFI_FILE_HANDLE root = LibOpenRoot(loaded->DeviceHandle);
        if (root) {
            EFI_FILE_HANDLE source;
            status = root->Open(root, &source, BOOT_FILE, EFI_FILE_MODE_READ, 0);
            if (!EFI_ERROR(status)) {
                status = copy_loader(target, source);
                source->Close(source);
            }
            root->Close(root);
        } else status = EFI_DEVICE_ERROR;
    } else if (status == EFI_NOT_FOUND) {
        Print(L"Prepare a separate writable FAT32 EFI partition labelled ATAKDEST.\r\n");
    }
    if (target) target->Close(target);
    return status;
}
