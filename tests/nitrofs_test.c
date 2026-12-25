#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "nitrofs.h"

#define TEST_SECTORS 512
#define TEST_SECTOR_SIZE 512

static uint8_t disk[TEST_SECTORS][TEST_SECTOR_SIZE];

int ata_read_sector(uint32_t lba, uint8_t *buffer) {
    if (lba >= TEST_SECTORS || !buffer) return 0;
    memcpy(buffer, disk[lba], TEST_SECTOR_SIZE);
    return 1;
}

int ata_write_sector(uint32_t lba, const uint8_t *buffer) {
    if (lba >= TEST_SECTORS || !buffer) return 0;
    memcpy(disk[lba], buffer, TEST_SECTOR_SIZE);
    return 1;
}

static void test_format_and_persistence(void) {
    static const char contents[] = "NitroFS survives reboot";
    char output[NITROFS_MAX_FILE_SIZE];
    uint32_t bytes_read = 0;
    char name[NITROFS_NAME_MAX + 1];
    uint32_t size = 0;

    assert(nitrofs_init() == NITROFS_OK);
    assert(nitrofs_file_count() == 0);
    assert(nitrofs_create("hello.txt", contents, sizeof(contents) - 1) == NITROFS_OK);
    assert(nitrofs_create("hello.txt", contents, sizeof(contents) - 1) == NITROFS_ERR_EXISTS);
    assert(nitrofs_create("../bad", contents, sizeof(contents) - 1) == NITROFS_ERR_INVALID);
    assert(nitrofs_create("large", contents, NITROFS_MAX_FILE_SIZE + 1) == NITROFS_ERR_TOO_LARGE);

    assert(nitrofs_init() == NITROFS_OK);
    assert(nitrofs_file_count() == 1);
    assert(nitrofs_get_file(0, name, sizeof(name), &size) == NITROFS_OK);
    assert(strcmp(name, "hello.txt") == 0);
    assert(size == sizeof(contents) - 1);
    assert(nitrofs_read(name, output, sizeof(output), &bytes_read) == NITROFS_OK);
    assert(bytes_read == sizeof(contents) - 1);
    assert(memcmp(output, contents, bytes_read) == 0);
    assert(nitrofs_read(name, output, 1, &bytes_read) == NITROFS_ERR_BUFFER_SMALL);
    assert(nitrofs_read("missing", output, sizeof(output), &bytes_read) == NITROFS_ERR_NOT_FOUND);
}

static void test_corruption_is_not_formatted(void) {
    uint8_t saved_directory[TEST_SECTOR_SIZE];
    memcpy(saved_directory, disk[102], sizeof(saved_directory));
    disk[102][28] = 2;
    assert(nitrofs_init() == NITROFS_ERR_CORRUPT);
    memcpy(disk[102], saved_directory, sizeof(saved_directory));
    assert(nitrofs_init() == NITROFS_OK);
}

static void test_delete_and_empty_file(void) {
    assert(nitrofs_delete("hello.txt") == NITROFS_OK);
    assert(nitrofs_file_count() == 0);
    assert(nitrofs_delete("hello.txt") == NITROFS_ERR_NOT_FOUND);
    assert(nitrofs_create("empty", 0, 0) == NITROFS_OK);
    char short_name[1];
    assert(nitrofs_get_file(0, short_name, sizeof(short_name), 0) ==
           NITROFS_ERR_BUFFER_SMALL);

    char file_name[8];
    for (int i = 0; i < NITROFS_MAX_FILES - 1; ++i) {
        snprintf(file_name, sizeof(file_name), "f%d", i);
        assert(nitrofs_create(file_name, 0, 0) == NITROFS_OK);
    }
    assert(nitrofs_file_count() == NITROFS_MAX_FILES);
    assert(nitrofs_create("overflow", 0, 0) == NITROFS_ERR_FULL);
    assert(nitrofs_delete("f0") == NITROFS_OK);
    assert(nitrofs_create("overflow", 0, 0) == NITROFS_OK);

    uint32_t bytes_read = 99;
    assert(nitrofs_read("empty", 0, 0, &bytes_read) == NITROFS_OK);
    assert(bytes_read == 0);
}

int main(void) {
    test_format_and_persistence();
    test_corruption_is_not_formatted();
    test_delete_and_empty_file();
    puts("NitroFS tests passed");
    return 0;
}
