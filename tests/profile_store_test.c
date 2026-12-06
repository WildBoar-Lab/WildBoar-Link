#include "profile_store.h"
#include "profile_storage.h"
#include "saved_storage.h"
#include "../flipper/network/wifi_storage.h"
#include <assert.h>
#include <furi.h>
#include <storage/storage.h>

typedef struct {
    uint8_t bytes[4096];
    size_t size;
    bool exists, unreadable;
} Slot;

struct File { Slot* slot; FS_Error error; };
struct Storage { bool mounted; };
static Storage sd = {true};
static Slot slots[7];
static File stream;
static bool tear;
static Slot* failed_remove;

static Slot* locate(const char* path) {
    if(strstr(path, "/journal_")) return &slots[4];
    if(strstr(path, "/wifi_")) return &slots[5 + (path[strlen(path) - 1] == 'b')];
    const unsigned offset = strstr(path, "/saved.") ? 2 : 0;
    return &slots[offset + (path[strlen(path) - 1] == 'b')];
}

void* furi_record_open(const char* name) {
    assert(!strcmp(name, RECORD_STORAGE));
    return &sd;
}
void furi_record_close(const char* name) { assert(!strcmp(name, RECORD_STORAGE)); }
FS_Error storage_common_mkdir(Storage* storage, const char* path) {
    assert(path && storage == &sd);
    return sd.mounted ? FSE_OK : FSE_NOT_READY;
}
FS_Error storage_common_remove(Storage* storage, const char* path) {
    assert(storage == &sd);
    Slot* slot = locate(path);
    if(!storage->mounted || slot == failed_remove) return FSE_NOT_READY;
    if(!slot->exists) return FSE_NOT_EXIST;
    slot->exists = false;
    slot->size = 0;
    return FSE_OK;
}
File* storage_file_alloc(Storage* storage) {
    assert(storage == &sd);
    return &stream;
}
void storage_file_free(File* file) { assert(!file->slot); }
bool storage_file_open(File* file, const char* path, FS_AccessMode mode, FS_OpenMode open) {
    file->error = FSE_OK;
    if(!sd.mounted) {
        file->error = FSE_NOT_READY;
        return false;
    }
    Slot* slot = locate(path);
    if(mode == FSAM_READ && slot->unreadable) {
        file->error = FSE_NOT_READY;
        return false;
    }
    if(mode == FSAM_READ && !slot->exists) {
        file->error = FSE_NOT_EXIST;
        return false;
    }
    if(open == FSOM_CREATE_NEW && slot->exists) {
        file->error = FSE_EXIST;
        return false;
    }
    if(open == FSOM_CREATE_ALWAYS || open == FSOM_CREATE_NEW) {
        slot->size = 0;
        slot->exists = true;
    }
    file->slot = slot;
    return true;
}
bool storage_file_close(File* file) { file->slot = NULL; return true; }
uint64_t storage_file_size(File* file) { return file->slot->size; }
size_t storage_file_read(File* file, void* out, size_t size) {
    assert(size == file->slot->size);
    memcpy(out, file->slot->bytes, size);
    return size;
}
size_t storage_file_write(File* file, const void* data, size_t size) {
    if(tear) size /= 2;
    memcpy(file->slot->bytes, data, size);
    file->slot->size = size;
    return size;
}
bool storage_file_sync(File* file) { return file->slot != NULL; }
FS_Error storage_file_get_error(File* file) { return file->error; }

static ServerProfile tcp_profile(uint8_t last) {
    return (ServerProfile){
        .endpoint = {192, 0, 2, last, 187, 1},
        .kind = WBLP_DIAG_TCP,
        .status = WBLP_DIAG_OK,
        .elapsed_ms = 14,
        .checked_at = 1735689600
    };
}

static void test_saved_data(void) {
    SavedData data, decoded;
    uint8_t slot;
    assert(saved_storage_load(&data, &slot) == SlotMissing && !data.journal_count);
    assert(data.journal_enabled && data.next_id == 1 && saved_log_capacity(&data) == 24);
    for(unsigned i = 0; i < 29; ++i) {
        const SavedLog e = {.timestamp = 1735689600u, .kind = SavedLogDns, .status = 2};
        saved_log_add(&data, e);
    }
    assert(data.journal_count == 24 && saved_log_at(&data, 0)->id == 6 && data.next_id == 30);
    saved_log_limit(&data, 0);
    assert(data.journal_count == 8 && saved_log_at(&data, 0)->id == 22);
    assert(saved_log_remove(&data, 6) && saved_log_at(&data, 6)->id == 29);
    saved_log_clear(&data);
    const SavedLog result = {.kind = SavedLogHttps, .status = 2, .value = 204, .elapsed = 30};
    saved_log_add(&data, result);
    assert(saved_log_at(&data, 0)->id == 30);
    data.journal_enabled = false;
    saved_log_add(&data, result);
    assert(data.journal_count == 1);
    const SavedFavorite ble = {.radio = SavedBle, .address_type = 1, .address = {1, 2, 3},
                               .length = 3, .label = "Tag"};
    assert(saved_favorite_add(&data, &ble) && saved_favorite_add(&data, &ble) && data.favorite_count == 1);
    assert(saved_storage_write(&data, &slot) && slot == 0);
    data.feedback = 3;
    tear = true;
    assert(!saved_storage_write(&data, &slot) && slot == 0);
    assert(saved_storage_load(&decoded, &slot) == SlotReadOk && slot == 0 && !decoded.feedback);
    assert(decoded.favorite_count == 1 && saved_log_at(&decoded, 0)->value == 204);
    tear = false;
    assert(saved_storage_write(&data, &slot) && slot == 1);
    assert(saved_storage_load(&decoded, &slot) == SlotReadOk && decoded.feedback == 3);
    assert(saved_storage_export(&decoded, 1735689600u) && slots[4].exists);
    assert(strstr((const char*)slots[4].bytes, "1,30,,HTTPS,2,204,30"));
    assert(saved_favorite_remove(&decoded, 0) && !decoded.favorite_count);
    uint8_t bytes[SavedFileMax];
    const size_t n = saved_data_encode(&decoded, bytes);
    for(size_t i = 0; i < n; ++i) assert(!saved_data_decode(&decoded, bytes, i));
    slots[3].unreadable = true;
    assert(saved_storage_load(&decoded, &slot) == SlotReadOk && slot == SlotReadOnly);
    assert(!saved_storage_write(&decoded, &slot));
    slots[3].unreadable = false;
    slots[3].bytes[4] = SavedFormat + 1;
    assert(saved_storage_load(&decoded, &slot) == SlotReadOk && slot == SlotReadOnly);
    assert(!saved_storage_write(&decoded, &slot) && slots[3].bytes[4] == SavedFormat + 1);
    slots[2].bytes[4] = SavedFormat + 1;
    assert(saved_storage_load(&decoded, &slot) == SlotUnavailable);
    slots[2].bytes[0] ^= 1;
    slots[3].bytes[0] ^= 1;
    assert(saved_storage_load(&decoded, &slot) == SlotDamaged);
}

static void test_wifi_password(void) {
    uint8_t request[] = {0x12, 2, 3, 4, 5, 6, WBLP_WIFI_AUTH_WPA2, 1, 8,
                         'A', 'p', 'a', 's', 's', 'w', 'o', 'r', 'd'};
    uint8_t password[WBLP_NET_PASSWORD_MAX], length = 0;
    assert(wifi_storage_save(request, sizeof(request)));
    assert(wifi_storage_load(request, request[6], request + 9, 1, password, &length));
    assert(length == 8 && !memcmp(password, "password", 8));
    assert(!wifi_storage_load(request, WBLP_WIFI_AUTH_WPA3, request + 9, 1, password, &length));
    assert(!wifi_storage_load(request, request[6], (const uint8_t*)"B", 1, password, &length));
    request[10] = 'P';
    tear = true;
    assert(!wifi_storage_save(request, sizeof(request)));
    tear = false;
    assert(wifi_storage_load(request, request[6], request + 9, 1, password, &length));
    assert(!memcmp(password, "password", 8));
    assert(wifi_storage_save(request, sizeof(request)));
    assert(wifi_storage_load(request, request[6], request + 9, 1, password, &length));
    assert(!memcmp(password, "Password", 8));
    slots[6].bytes[4] = 2;
    assert(wifi_storage_load(request, request[6], request + 9, 1, password, &length));
    assert(!memcmp(password, "Password", 8));
    request[10] = 'X';
    assert(!wifi_storage_save(request, sizeof(request)));
    assert(!wifi_storage_forget(request, request[6], request + 9, 1));
    assert(slots[5].exists && slots[6].exists);
    slots[6].bytes[4] = 1;
    assert(!wifi_storage_forget(request, request[6], (const uint8_t*)"B", 1));
    failed_remove = &slots[6];
    assert(!wifi_storage_forget(request, request[6], request + 9, 1));
    assert(slots[5].exists && slots[6].exists);
    failed_remove = &slots[5];
    assert(!wifi_storage_forget(request, request[6], request + 9, 1));
    assert(slots[5].exists && !slots[6].exists);
    assert(wifi_storage_load(request, request[6], request + 9, 1, password, &length));
    assert(!memcmp(password, "Password", 8));
    failed_remove = NULL;
    assert(wifi_storage_forget(request, request[6], request + 9, 1));
    assert(!slots[5].exists && !slots[6].exists);
    assert(!wifi_storage_load(request, request[6], request + 9, 1, password, &length));
    assert(wifi_storage_forget(request, request[6], request + 9, 1));
    sd.mounted = false;
    assert(!wifi_storage_forget(request, request[6], request + 9, 1));
    sd.mounted = true;

}

int main(void) {
    test_wifi_password();
    test_saved_data();
    ProfileStore store, loaded;
    uint8_t slot, selected;
    assert(profile_storage_load(&store, &slot) == ProfilesEmpty && !store.count);
    ServerProfile entry = tcp_profile(1);
    assert(profile_put(&store, &entry, &selected) && !selected);
    assert(profile_storage_save(&store, &slot) && slot == 0 && store.generation == 1);
    entry.elapsed_ms = 45;
    assert(profile_put(&store, &entry, &selected) && store.count == 1);
    tear = true;
    assert(!profile_storage_save(&store, &slot) && slot == 0 && store.generation == 1);
    assert(profile_storage_load(&loaded, &slot) == ProfilesLoaded && slot == 0);
    assert(loaded.entries[0].elapsed_ms == 14);
    tear = false;
    assert(profile_storage_save(&store, &slot) && slot == 1 && store.generation == 2);
    assert(profile_storage_load(&loaded, &slot) == ProfilesLoaded && slot == 1);
    assert(loaded.entries[0].elapsed_ms == 45);
    slots[1].unreadable = true;
    assert(profile_storage_load(&loaded, &slot) == ProfilesLoaded && slot == SlotReadOnly);
    assert(!profile_storage_save(&loaded, &slot));
    slots[1].unreadable = false;
    slots[1].bytes[12] ^= 1;
    assert(profile_storage_load(&loaded, &slot) == ProfilesLoaded && slot == 0);
    slots[1].bytes[4] = ProfileVersion + 1;
    assert(profile_storage_load(&loaded, &slot) == ProfilesLoaded && slot == SlotReadOnly);
    assert(!profile_storage_save(&loaded, &slot) && slots[1].bytes[4] == ProfileVersion + 1);
    slots[0].bytes[4] = ProfileVersion + 1;
    assert(profile_storage_load(&loaded, &slot) == ProfilesUnavailable);
    slots[0].bytes[0] ^= 1;
    slots[1].bytes[0] ^= 1;
    assert(profile_storage_load(&loaded, &slot) == ProfilesBroken);
    sd.mounted = false;
    assert(profile_storage_load(&loaded, &slot) == ProfilesUnavailable);
    sd.mounted = true;

    memset(&store, 0, sizeof(store));
    for(uint8_t i = 0; i < ProfileLimit; ++i) {
        entry = tcp_profile(i + 1);
        assert(profile_put(&store, &entry, &selected));
    }
    entry = tcp_profile(99);
    assert(!profile_put(&store, &entry, &selected));
    assert(profile_remove(&store, 4) && store.entries[4].endpoint[3] == 6);
    assert(!profile_remove(&store, ProfileLimit));
    entry.kind = WBLP_DIAG_HTTPS;
    assert(!profile_valid(&entry));
    entry.host_length = 6;
    memcpy(entry.host, "L.ABCD", entry.host_length);
    entry.http_status = 200;
    assert(profile_put(&store, &entry, &selected));
    memcpy(entry.host, "l.abcd", entry.host_length);
    entry.endpoint[3] = 100;
    assert(profile_put(&store, &entry, &selected) && store.count == ProfileLimit);
    assert(store.entries[selected].endpoint[3] == 100);
    assert(profile_newer(0, UINT32_MAX) && !profile_newer(UINT32_MAX, 0));
    uint8_t packed[ProfileFileMax];
    const size_t size = profile_encode(&store, packed);
    assert(size == ProfileFileMax && profile_decode(&loaded, packed, size));
    for(size_t n = 0; n < size; ++n) assert(!profile_decode(&loaded, packed, n));
}
