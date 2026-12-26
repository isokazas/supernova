#include "nitrofs.h"
#include "ata_pio.h"

#define SECTOR_SIZE 512u
#define NITROFS_BASE_LBA 101u
#define NITROFS_DIRECTORY_LBA (NITROFS_BASE_LBA + 1u)
#define NITROFS_DATA_LBA (NITROFS_BASE_LBA + 2u)
#define NITROFS_SLOT_SECTORS (NITROFS_MAX_FILE_SIZE / SECTOR_SIZE)
#define NITROFS_VERSION 1u

typedef struct __attribute__((packed)) {
    char name[NITROFS_NAME_MAX + 1];
    uint32_t size;
    uint8_t used;
    uint8_t reserved[3];
} nitrofs_entry_t;

typedef struct __attribute__((packed)) {
    uint8_t magic[8];
    uint32_t version;
    uint32_t max_files;
    uint32_t slot_sectors;
    uint32_t directory_lba;
    uint32_t data_lba;
    uint8_t reserved[SECTOR_SIZE - 28];
} nitrofs_superblock_t;

typedef char entry_size_must_be_32[(sizeof(nitrofs_entry_t) == 32) ? 1 : -1];
typedef char directory_must_be_one_sector[
    (sizeof(nitrofs_entry_t) * NITROFS_MAX_FILES == SECTOR_SIZE) ? 1 : -1];
typedef char superblock_must_be_one_sector[
    (sizeof(nitrofs_superblock_t) == SECTOR_SIZE) ? 1 : -1];

static const uint8_t fs_magic[8] = {'N', 'I', 'T', 'R', 'O', 'F', 'S', '1'};
static nitrofs_entry_t directory[NITROFS_MAX_FILES];
static int mounted;

static void zero_bytes(void *destination, size_t count) {
    uint8_t *bytes = (uint8_t *)destination;
    for (size_t i = 0; i < count; ++i) bytes[i] = 0;
}

static void copy_bytes(void *destination, const void *source, size_t count) {
    uint8_t *out = (uint8_t *)destination;
    const uint8_t *in = (const uint8_t *)source;
    for (size_t i = 0; i < count; ++i) out[i] = in[i];
}

static int bytes_equal(const uint8_t *left, const uint8_t *right, size_t count) {
    for (size_t i = 0; i < count; ++i) {
        if (left[i] != right[i]) return 0;
    }
    return 1;
}

static int names_equal(const char *left, const char *right) {
    size_t i = 0;
    while (i <= NITROFS_NAME_MAX && left[i] == right[i]) {
        if (!left[i]) return 1;
        ++i;
    }
    return 0;
}

static int all_zero(const uint8_t *bytes, size_t count) {
    for (size_t i = 0; i < count; ++i) {
        if (bytes[i]) return 0;
    }
    return 1;
}

static int valid_name(const char *name, size_t *length) {
    if (!name) return 0;
    size_t n = 0;
    while (n <= NITROFS_NAME_MAX && name[n]) ++n;
    if (!n || n > NITROFS_NAME_MAX) return 0;
    if ((n == 1 && name[0] == '.') ||
        (n == 2 && name[0] == '.' && name[1] == '.')) {
        return 0;
    }
    for (size_t i = 0; i < n; ++i) {
        char c = name[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.')) {
            return 0;
        }
    }
    *length = n;
    return 1;
}

static int find_entry(const char *name) {
    for (int i = 0; i < NITROFS_MAX_FILES; ++i) {
        if (directory[i].used && names_equal(directory[i].name, name)) {
            return i;
        }
    }
    return -1;
}

static int write_directory(void) {
    if (!ata_write_sector(NITROFS_DIRECTORY_LBA, (const uint8_t *)directory)) {
        mounted = 0;
        return NITROFS_ERR_IO;
    }
    return NITROFS_OK;
}

static int valid_directory(void) {
    for (int i = 0; i < NITROFS_MAX_FILES; ++i) {
        nitrofs_entry_t *entry = &directory[i];
        if (!entry->used) {
            if (!all_zero((const uint8_t *)entry, sizeof(*entry))) return 0;
            continue;
        }
        size_t length;
        if (entry->used != 1 || entry->size > NITROFS_MAX_FILE_SIZE ||
            !valid_name(entry->name, &length) ||
            entry->name[length] != '\0') {
            return 0;
        }
        for (int j = 0; j < i; ++j) {
            if (directory[j].used &&
                bytes_equal((const uint8_t *)directory[j].name,
                            (const uint8_t *)entry->name,
                            NITROFS_NAME_MAX + 1)) {
                return 0;
            }
        }
    }
    return 1;
}

int nitrofs_init(void) {
    mounted = 0;
    nitrofs_superblock_t superblock;
    if (!ata_read_sector(NITROFS_BASE_LBA, (uint8_t *)&superblock) ||
        !ata_read_sector(NITROFS_DIRECTORY_LBA, (uint8_t *)directory)) {
        return NITROFS_ERR_IO;
    }

    if (bytes_equal(superblock.magic, fs_magic, sizeof(fs_magic))) {
        if (superblock.version != NITROFS_VERSION ||
            superblock.max_files != NITROFS_MAX_FILES ||
            superblock.slot_sectors != NITROFS_SLOT_SECTORS ||
            superblock.directory_lba != NITROFS_DIRECTORY_LBA ||
            superblock.data_lba != NITROFS_DATA_LBA ||
            !valid_directory()) {
            return NITROFS_ERR_CORRUPT;
        }
        mounted = 1;
        return NITROFS_OK;
    }

    if (!all_zero((const uint8_t *)&superblock, sizeof(superblock)) ||
        !all_zero((const uint8_t *)directory, sizeof(directory))) {
        return NITROFS_ERR_CORRUPT;
    }

    zero_bytes(&superblock, sizeof(superblock));
    copy_bytes(superblock.magic, fs_magic, sizeof(fs_magic));
    superblock.version = NITROFS_VERSION;
    superblock.max_files = NITROFS_MAX_FILES;
    superblock.slot_sectors = NITROFS_SLOT_SECTORS;
    superblock.directory_lba = NITROFS_DIRECTORY_LBA;
    superblock.data_lba = NITROFS_DATA_LBA;
    if (!ata_write_sector(NITROFS_DIRECTORY_LBA, (const uint8_t *)directory) ||
        !ata_write_sector(NITROFS_BASE_LBA, (const uint8_t *)&superblock)) {
        return NITROFS_ERR_IO;
    }
    mounted = 1;
    return NITROFS_OK;
}

static int write_contents(size_t slot, const uint8_t *contents, uint32_t size) {
    uint8_t sector[SECTOR_SIZE];
    uint32_t remaining = size;
    uint32_t offset = 0;
    uint32_t sectors = (size + SECTOR_SIZE - 1) / SECTOR_SIZE;
    uint32_t first_lba = NITROFS_DATA_LBA + (uint32_t)slot * NITROFS_SLOT_SECTORS;

    for (uint32_t i = 0; i < sectors; ++i) {
        zero_bytes(sector, sizeof(sector));
        uint32_t count = remaining < SECTOR_SIZE ? remaining : SECTOR_SIZE;
        copy_bytes(sector, contents + offset, count);
        if (!ata_write_sector(first_lba + i, sector)) return NITROFS_ERR_IO;
        offset += count;
        remaining -= count;
    }
    return NITROFS_OK;
}

int nitrofs_create(const char *name, const void *contents, uint32_t size) {
    if (!mounted) return NITROFS_ERR_IO;
    size_t name_length;
    if (!valid_name(name, &name_length) || (size && !contents))
        return NITROFS_ERR_INVALID;
    if (size > NITROFS_MAX_FILE_SIZE) return NITROFS_ERR_TOO_LARGE;
    if (find_entry(name) >= 0) return NITROFS_ERR_EXISTS;

    int slot = -1;
    for (int i = 0; i < NITROFS_MAX_FILES; ++i) {
        if (!directory[i].used) { slot = i; break; }
    }
    if (slot < 0) return NITROFS_ERR_FULL;

    int result = write_contents((size_t)slot, (const uint8_t *)contents, size);
    if (result != NITROFS_OK) return result;
    nitrofs_entry_t *entry = &directory[slot];
    zero_bytes(entry, sizeof(*entry));
    copy_bytes(entry->name, name, name_length);
    entry->size = size;
    entry->used = 1;
    return write_directory();
}

int nitrofs_delete(const char *name) {
    if (!mounted) return NITROFS_ERR_IO;
    size_t name_length;
    if (!valid_name(name, &name_length)) return NITROFS_ERR_INVALID;
    (void)name_length;
    int slot = find_entry(name);
    if (slot < 0) return NITROFS_ERR_NOT_FOUND;
    zero_bytes(&directory[slot], sizeof(directory[slot]));
    return write_directory();
}

int nitrofs_read(const char *name, void *buffer, size_t capacity,
                 uint32_t *bytes_read) {
    if (bytes_read) *bytes_read = 0;
    if (!mounted) return NITROFS_ERR_IO;
    size_t name_length;
    if (!valid_name(name, &name_length) || !bytes_read)
        return NITROFS_ERR_INVALID;
    (void)name_length;
    int slot = find_entry(name);
    if (slot < 0) return NITROFS_ERR_NOT_FOUND;
    uint32_t size = directory[slot].size;
    if (capacity < size) return NITROFS_ERR_BUFFER_SMALL;
    if (size && !buffer) return NITROFS_ERR_INVALID;

    uint8_t sector[SECTOR_SIZE];
    uint8_t *output = (uint8_t *)buffer;
    uint32_t remaining = size;
    uint32_t offset = 0;
    uint32_t sectors = (size + SECTOR_SIZE - 1) / SECTOR_SIZE;
    uint32_t first_lba = NITROFS_DATA_LBA + (uint32_t)slot * NITROFS_SLOT_SECTORS;
    for (uint32_t i = 0; i < sectors; ++i) {
        if (!ata_read_sector(first_lba + i, sector)) return NITROFS_ERR_IO;
        uint32_t count = remaining < SECTOR_SIZE ? remaining : SECTOR_SIZE;
        copy_bytes(output + offset, sector, count);
        offset += count;
        remaining -= count;
    }
    *bytes_read = size;
    return NITROFS_OK;
}

size_t nitrofs_file_count(void) {
    if (!mounted) return 0;
    size_t count = 0;
    for (int i = 0; i < NITROFS_MAX_FILES; ++i)
        if (directory[i].used) ++count;
    return count;
}

int nitrofs_get_file(size_t index, char *name, size_t name_capacity,
                     uint32_t *size) {
    if (!mounted) return NITROFS_ERR_IO;
    if (!name || !name_capacity) return NITROFS_ERR_INVALID;
    for (int i = 0; i < NITROFS_MAX_FILES; ++i) {
        if (!directory[i].used) continue;
        if (index--) continue;
        size_t length = 0;
        while (length < NITROFS_NAME_MAX && directory[i].name[length]) ++length;
        if (name_capacity <= length) return NITROFS_ERR_BUFFER_SMALL;
        copy_bytes(name, directory[i].name, length);
        name[length] = '\0';
        if (size) *size = directory[i].size;
        return NITROFS_OK;
    }
    return NITROFS_ERR_NOT_FOUND;
}

const char *nitrofs_result_string(int result) {
    switch (result) {
        case NITROFS_OK: return "success";
        case NITROFS_ERR_IO: return "disk I/O error";
        case NITROFS_ERR_CORRUPT: return "filesystem is corrupt or unsupported";
        case NITROFS_ERR_INVALID: return "invalid name or data";
        case NITROFS_ERR_EXISTS: return "file already exists";
        case NITROFS_ERR_NOT_FOUND: return "file not found";
        case NITROFS_ERR_FULL: return "directory is full";
        case NITROFS_ERR_TOO_LARGE: return "file exceeds 4096 bytes";
        case NITROFS_ERR_BUFFER_SMALL: return "buffer too small";
        default: return "unknown filesystem error";
    }
}
