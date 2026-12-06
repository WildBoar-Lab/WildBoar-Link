#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define EXT_PATH(path) "/ext/" path
#define RECORD_STORAGE "storage"
typedef enum { FSE_OK, FSE_EXIST, FSE_NOT_EXIST, FSE_NOT_READY } FS_Error;
typedef enum { FSAM_READ, FSAM_WRITE } FS_AccessMode;
typedef enum { FSOM_OPEN_EXISTING, FSOM_CREATE_ALWAYS, FSOM_CREATE_NEW } FS_OpenMode;
typedef struct Storage Storage;
typedef struct File File;
FS_Error storage_common_mkdir(Storage*, const char*);
FS_Error storage_common_remove(Storage*, const char*);
File* storage_file_alloc(Storage*);
void storage_file_free(File*);
bool storage_file_open(File*, const char*, FS_AccessMode, FS_OpenMode);
bool storage_file_close(File*);
uint64_t storage_file_size(File*);
size_t storage_file_read(File*, void*, size_t);
size_t storage_file_write(File*, const void*, size_t);
bool storage_file_sync(File*);
FS_Error storage_file_get_error(File*);
