#include <assert.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "crc32_ansi.h"
#include "kvstore_logkvs.h"
#include "pico/stdlib.h"
#include "utils.h"
#if !PICO_ON_DEVICE
#include "blockdevice/heap.h"
#include "blockdevice_fault.h"
#endif

static const char *key1        = "key1";
static const char *key1_value1 = "value1";
static const char *key2        = "name_of_key2";
static const char *key2_value1 = "value3";
static const char *key2_value2 = "value2 of key 2";
static const char *key2_value3 = "Val1 value of key 2            ";
static const char *key3        = "This_is_the_name_of_key3";
static const char *key3_value1 = "Data value of key 3 is the following";

static const uint32_t magic = 0x4C534B33;

static void setup(blockdevice_t *device) {
    size_t length = device->size(device);
    device->erase(device, 0, length);
}

static void cleanup(blockdevice_t *device) {
    size_t length = device->size(device);
    device->erase(device, 0, length);
}

static void test_basic_crud(kvs_t *kvs) {
    int result;
    char value[256] = {0};
    size_t value_size = 0;

    test_printf("create");
    result = kvs->set(kvs, key1, key1_value1, strlen(key1_value1), 0);
    assert(result == KVSTORE_SUCCESS);
    printf(COLOR_GREEN("ok\n"));

    test_printf("read");
    result = kvs->get(kvs, key1, value, sizeof(value), &value_size, 0);
    assert(result == KVSTORE_SUCCESS);
    assert(strlen(key1_value1) == value_size);
    assert(memcmp(key1_value1, value, value_size) == 0);
    printf(COLOR_GREEN("ok\n"));

    test_printf("update");
    result = kvs->set(kvs, key2, key2_value1, strlen(key2_value1), 0);
    assert(result == KVSTORE_SUCCESS);
    result = kvs->get(kvs, key2, value, sizeof(value), &value_size, 0);
    assert(result == KVSTORE_SUCCESS);
    assert(strlen(key2_value1) == value_size);
    assert(memcmp(key2_value1, value, value_size) == 0);
    printf(COLOR_GREEN("ok\n"));

    test_printf("delete");
    result = kvs->delete(kvs, key2);
    assert(result == KVSTORE_SUCCESS);
    result = kvs->get(kvs, key2, value, sizeof(value), &value_size, 0);
    assert(result == KVSTORE_ERROR_ITEM_NOT_FOUND);
    printf(COLOR_GREEN("ok\n"));
}

static void test_garbage_collection(kvs_t *kvs) {
    kvs_logkvs_context_t *context = kvs->context;

    test_printf("garbage collection");

    int result;

    assert(context->active_bank == 0);
    assert(context->bank_version == 1);
    while (true) {
        result = kvs->set(kvs, key3, key3_value1, strlen(key3_value1), 0);
        assert(result == KVSTORE_SUCCESS);
        if (context->active_bank != 0) {
            break;
        }
    }
    assert(context->active_bank == 1);
    assert(context->bank_version == 2);
    while (true) {
        result = kvs->set(kvs, key3, key3_value1, strlen(key3_value1), 0);
        assert(result == KVSTORE_SUCCESS);
        if (context->active_bank != 1) {
            break;
        }
    }
    assert(context->active_bank == 0);
    assert(context->bank_version == 3);

    printf(COLOR_GREEN("ok\n"));
}

static void test_various_size_key(kvs_t *kvs) {
    int result;
    char key[256] = {0};
    const char value[] = "value";
    char buffer[4096];
    size_t value_size;

    test_printf("1-byte key");
    result = kvs->set(kvs, "1", value, strlen(value), 0);
    assert(result == KVSTORE_SUCCESS);
    result = kvs->get(kvs, "1", buffer, sizeof(buffer), &value_size, 0);
    assert(result == KVSTORE_SUCCESS);
    result = kvs->delete(kvs, "1");
    assert(result == KVSTORE_SUCCESS);
    printf(COLOR_GREEN("ok\n"));

    test_printf("128-byte key");
    for (size_t i = 0; i < 128; i++)
        key[i] = 'a' + (i % 26);
    key[128] = '\0';
    result = kvs->set(kvs, key, value, strlen(value), 0);
    assert(result == KVSTORE_SUCCESS);
    result = kvs->get(kvs, key, buffer, sizeof(buffer), &value_size, 0);
    assert(result == KVSTORE_SUCCESS);
    result = kvs->delete(kvs, key);
    assert(result == KVSTORE_SUCCESS);
    printf(COLOR_GREEN("ok\n"));

    test_printf(">128-byte key");
    for (size_t i = 0; i < 129; i++)
        key[i] = 'a' + (i % 26);
    key[129] = '\0';
    result = kvs->set(kvs, key, value, strlen(value), 0);
    assert(result == KVSTORE_ERROR_INVALID_ARGUMENT);
    result = kvs->get(kvs, key, buffer, sizeof(buffer), &value_size, 0);
    assert(result == KVSTORE_ERROR_INVALID_ARGUMENT);
    result = kvs->delete(kvs, key);
    assert(result == KVSTORE_ERROR_INVALID_ARGUMENT);
    printf(COLOR_GREEN("ok\n"));
}

static void test_various_size_value(kvs_t *kvs) {
    int result;
    char key[] = "various-value";
    char value[4*1024];
    char buffer[4*1024];
    for (size_t size = 1; size < 4096; size *= 2) {
        test_printf("%u-byte value", size);

        for (size_t i = 0; i < size; i++)
            value[i] = 'a' + (i % 26);

        result = kvs->set(kvs, key, value, size, 0);
        assert(result == KVSTORE_SUCCESS);
        size_t value_size = 0;
        result = kvs->get(kvs, key, buffer, sizeof(buffer), &value_size, 0);
        assert(result == KVSTORE_SUCCESS);
        assert(value_size == size);
        assert(memcmp(value, buffer, size) == 0);
        result = kvs->delete(kvs, key);
        assert(result == KVSTORE_SUCCESS);

        printf(COLOR_GREEN("ok\n"));
    }
}

static void test_various_size_value_garbage_collection(kvs_t *kvs) {
    kvs_logkvs_context_t *context = kvs->context;

    int result;

    char key[] = "key";
    char value[4096];
    char buffer[4096];
    for (size_t size = 1; size <= sizeof(value); size *= 2) {
        test_printf("%u byte value garbage collection", size);

        for (size_t i = 0; i < size; i++)
            value[i] = 'a' + (i % 26);

        uint32_t last_bank = context->active_bank;
        while (true) {
            result = kvs->set(kvs, key, value, size, 0);
            assert(result == KVSTORE_SUCCESS);
            if (context->active_bank != last_bank) {
                break;
            }
        }
        size_t buf_size;
        result = kvs->get(kvs, key, buffer, sizeof(buffer), &buf_size, 0);
        assert(result == KVSTORE_SUCCESS);
        assert(size == buf_size);
        assert(memcmp(value, buffer, size) == 0);

        printf(COLOR_GREEN("ok\n"));
    }
}

static int keep_device(blockdevice_t *device) {
    (void)device;
    return BD_ERROR_OK;
}

/*
 * A reboot: a new store on the same storage. Freeing a store deinits its
 * device, which drops a heap device's storage, so the store runs on a copy
 * of the device whose deinit keeps it.
 */
static kvs_t *reboot(kvs_t *kvs, blockdevice_t *view) {
    if (kvs)
        kvs_logkvs_free(kvs);
    kvs = kvs_logkvs_create(view);
    assert(kvs != NULL);
    return kvs;
}

static void assert_value(kvs_t *kvs, const char *key, const void *expected, size_t expected_size) {
    char buffer[64];
    size_t size = 0;
    int result = kvs->get(kvs, key, buffer, sizeof(buffer), &size, 0);
    assert(result == KVSTORE_SUCCESS);
    assert(size == expected_size);
    assert(memcmp(buffer, expected, size) == 0);
}

static void test_reboot_after_every_set(blockdevice_t *device) {
    test_printf("reboot after every set, 4 GCs");
    setup(device);
    blockdevice_t view = *device;
    view.deinit = keep_device;

    kvs_t *kvs = reboot(NULL, &view);
    kvs_logkvs_context_t *context = kvs->context;
    const char constant[] = "set once";
    assert(kvs->set(kvs, "constant", constant, sizeof(constant), 0) == KVSTORE_SUCCESS);

    // Values of 1..37 bytes end the log at every distance from the bank end,
    // also closer than a record header.
    char value[37];
    int collections = 0;
    for (uint32_t i = 0; collections < 4; i++) {
        size_t size = 1 + i % sizeof(value);
        memset(value, 'a' + i % 26, size);
        uint8_t bank = context->active_bank;
        assert(kvs->set(kvs, "counter", value, size, 0) == KVSTORE_SUCCESS);
        if (bank != context->active_bank) {
            uint32_t head;
            device->read(device, &head, context->bank_params[bank].address, sizeof(head));
            assert(head == 0);
            collections++;
        }

        kvs = reboot(kvs, &view);
        context = kvs->context;
        assert_value(kvs, "counter", value, size);
        assert_value(kvs, "constant", constant, sizeof(constant));
    }
    kvs_logkvs_free(kvs);
    printf(COLOR_GREEN("ok\n"));
}

/*
 * Power lost before GC zeroed the master record of the bank it moved from.
 * Both banks are valid, and the stale one has the shorter log: the version
 * must decide.
 */
static void test_torn_invalidation(blockdevice_t *device) {
    test_printf("GC invalidation torn by a power loss");
    setup(device);
    blockdevice_t view = *device;
    view.deinit = keep_device;

    kvs_t *kvs = reboot(NULL, &view);
    kvs_logkvs_context_t *context = kvs->context;
    size_t unit = device->erase_size;
    uint8_t *head = malloc(unit);
    const char constant[] = "set once";
    assert(kvs->set(kvs, "constant", constant, sizeof(constant), 0) == KVSTORE_SUCCESS);
    uint32_t i = 0;
    do {
        i++;
        assert(kvs->set(kvs, "counter", &i, sizeof(i), 0) == KVSTORE_SUCCESS);
        if (context->active_bank == 0 && context->free_space_offset < 2 * unit) {
            device->read(device, head, 0, unit);
        }
    } while (context->active_bank == 0);
    // The zeroing of its master record never happened
    device->erase(device, 0, unit);
    device->program(device, head, 0, unit);
    free(head);

    kvs = reboot(kvs, &view);
    context = kvs->context;
    assert(context->active_bank == 1);
    assert_value(kvs, "counter", &i, sizeof(i));
    assert_value(kvs, "constant", constant, sizeof(constant));
    kvs_logkvs_free(kvs);
    printf(COLOR_GREEN("ok\n"));
}

// Programs as NOR flash does: a program only clears bits.
static blockdevice_t *nor_device;
static int nor_program(blockdevice_t *device, const void *buffer, bd_size_t addr, bd_size_t size) {
    (void)device;
    uint8_t *merged = malloc(size);
    nor_device->read(nor_device, merged, addr, size);
    for (bd_size_t k = 0; k < size; k++) {
        merged[k] &= ((const uint8_t *)buffer)[k];
    }
    int ret = nor_device->program(nor_device, merged, addr, size);
    free(merged);
    return ret;
}

/*
 * Power lost between the two page programs of a header that crosses a page:
 * the first 17 bytes are written, the data size keeps its 0xFF upper bytes.
 */
static void test_torn_header(blockdevice_t *device) {
    test_printf("header torn across a page");
    setup(device);
    blockdevice_t view = *device;
    view.deinit = keep_device;
    nor_device = device;
    view.program = nor_program;

    kvs_t *kvs = reboot(NULL, &view);
    kvs_logkvs_context_t *context = kvs->context;
    uint32_t i = 0;
    for (; i < 10; i++) {
        assert(kvs->set(kvs, "counter", &i, sizeof(i), 0) == KVSTORE_SUCCESS);
    }
    i--;
    bd_size_t end = context->bank_params[context->active_bank].address + context->free_space_offset;
    kvs_logkvs_free(kvs);
    const uint32_t header[] = {magic, 24, 0, 4, 0xFFFFFF04};
    device->program(device, header, end, 17);

    kvs = reboot(NULL, &view);
    assert_value(kvs, "counter", &i, sizeof(i));
    // The first set lands on the torn bytes
    i++;
    assert(kvs->set(kvs, "counter", &i, sizeof(i), 0) == KVSTORE_SUCCESS);
    assert_value(kvs, "counter", &i, sizeof(i));
    kvs = reboot(kvs, &view);
    assert_value(kvs, "counter", &i, sizeof(i));
    kvs_logkvs_free(kvs);
    printf(COLOR_GREEN("ok\n"));
}

static bd_size_t odd_device_size;

static bd_size_t odd_size(blockdevice_t *device) {
    (void)device;
    return odd_device_size;
}

static void test_bank_size(blockdevice_t *device) {
    test_printf("banks take half of a device of any size");
    setup(device);
    // Not a power of two in erase units, unlike the test device
    bd_size_t erase_size = device->erase_size;
    odd_device_size = device->size(device) - 3 * erase_size;
    blockdevice_t view = *device;
    view.deinit = keep_device;
    view.size = odd_size;

    kvs_t *kvs = kvs_logkvs_create(&view);
    assert(kvs != NULL);
    kvs_logkvs_context_t *context = kvs->context;
    bd_size_t half = odd_device_size / 2 / erase_size * erase_size;
    assert(context->bank_params[0].size == half);
    assert(context->bank_params[1].address == half);
    assert(context->bank_params[1].size == half);
    kvs_logkvs_free(kvs);
    printf(COLOR_GREEN("ok\n"));
}

// Programs one record in the format of older code, which had another magic.
static bd_size_t program_older_record(blockdevice_t *device, bd_size_t offset, const char *key,
                                      const void *data, uint32_t data_size) {
    struct {
        uint32_t magic;
        uint16_t header_size;
        uint16_t revision;
        uint32_t flags;
        uint16_t key_size;
        uint32_t data_size;
        uint32_t crc;
    } header = {0x4C534B56, sizeof(header), 0, 0, strlen(key), data_size, 0};
    assert(sizeof(header) == 24);
    uint32_t crc = crc32_ansi_update_block(CRC32_ANSI_INIT, &header, sizeof(header) - sizeof(crc));
    crc = crc32_ansi_update_block(crc, key, header.key_size);
    header.crc = crc32_ansi_update_block(crc, data, data_size);
    device->program(device, &header, offset, sizeof(header));
    device->program(device, key, offset + sizeof(header), header.key_size);
    device->program(device, data, offset + sizeof(header) + header.key_size, data_size);
    return offset + sizeof(header) + header.key_size + data_size;
}

/*
 * Banks of older code are moved to the current layout, and stay readable
 * after a reboot.
 */
static void test_older_format_migrated(blockdevice_t *device) {
    test_printf("older format migrated");
    setup(device);
    blockdevice_t view = *device;
    view.deinit = keep_device;

    const uint16_t master[2] = {1, 0};
    const uint32_t old = 77;
    bd_size_t offset = program_older_record(device, 0, "LSKV", master, sizeof(master));
    program_older_record(device, offset, "counter", &old, sizeof(old));

    kvs_t *kvs = reboot(NULL, &view);
    assert(kvs != NULL);
    assert_value(kvs, "counter", &old, sizeof(old));
    const uint32_t i = 5;
    assert(kvs->set(kvs, "counter", &i, sizeof(i), 0) == KVSTORE_SUCCESS);
    kvs = reboot(kvs, &view);
    assert_value(kvs, "counter", &i, sizeof(i));
    kvs_logkvs_free(kvs);
    printf(COLOR_GREEN("ok\n"));
}

#if !PICO_ON_DEVICE
#define TEST_DEVICE_SIZE (1004 * 1024)
#define TEST_ERASE_SIZE 4096
#define LEGACY_BANK_SIZE (256 * 1024)
#define NEW_BANK_SIZE (500 * 1024)

static const uint32_t legacy_test_magic = 0x4C534B56;

typedef struct {
    uint16_t version;
    uint16_t kvstore_revision;
} test_master_record_t;

typedef struct {
    blockdevice_t *heap;
    blockdevice_t view;
} test_device_t;

static void test_device_open(test_device_t *device, size_t size, size_t erase_size) {
    device->heap = blockdevice_heap_create(size);
    assert(device->heap != NULL);
    device->view = *device->heap;
    device->view.erase_size = erase_size;
    device->view.deinit = keep_device;
    int ret = device->view.erase(&device->view, 0, size);
    assert(ret == 0);
}

static void test_device_close(test_device_t *device) {
    blockdevice_heap_free(device->heap);
}

static uint32_t program_record(blockdevice_t *device, uint32_t address, const char *key,
                               const void *value, size_t value_size, uint16_t revision,
                               uint32_t flags) {
    record_header_t header = {0};
    header.magic = legacy_test_magic;
    header.header_size = sizeof(record_header_t);
    header.revision = revision;
    header.flags = flags;
    header.key_size = strlen(key);
    header.data_size = value_size;
    header.crc = crc32_ansi_update_block(CRC32_ANSI_INIT, &header,
                                         sizeof(record_header_t) - sizeof(header.crc));
    header.crc = crc32_ansi_update_block(header.crc, key, header.key_size);
    if (value_size)
        header.crc = crc32_ansi_update_block(header.crc, value, value_size);

    size_t record_size = sizeof(record_header_t) + header.key_size + value_size;
    uint8_t *buffer = malloc(record_size);
    assert(buffer != NULL);
    memcpy(buffer, &header, sizeof(record_header_t));
    memcpy(buffer + sizeof(record_header_t), key, header.key_size);
    if (value_size)
        memcpy(buffer + sizeof(record_header_t) + header.key_size, value, value_size);
    int ret = device->program(device, buffer, address, record_size);
    free(buffer);
    assert(ret == 0);
    return address + record_size;
}

static uint32_t program_legacy_master(blockdevice_t *device, uint32_t address, uint16_t version) {
    test_master_record_t master = {.version = version, .kvstore_revision = 0};
    return program_record(device, address, "LSKV", &master, sizeof(master), 0, 0);
}

static uint32_t program_legacy_value(blockdevice_t *device, uint32_t address, const char *key,
                                     const char *value) {
    return program_record(device, address, key, value, strlen(value), 0, 0);
}

static void assert_text(kvs_t *kvs, const char *key, const char *expected) {
    char buffer[128];
    size_t size = 0;
    int ret = kvs->get(kvs, key, buffer, sizeof(buffer), &size, 0);
    assert(ret == KVSTORE_SUCCESS);
    assert(size == strlen(expected));
    assert(memcmp(buffer, expected, size) == 0);
}

static void assert_missing(kvs_t *kvs, const char *key) {
    char buffer[16];
    size_t size = 0;
    int ret = kvs->get(kvs, key, buffer, sizeof(buffer), &size, 0);
    assert(ret == KVSTORE_ERROR_ITEM_NOT_FOUND);
}

static void test_bank_layout(void) {
    test_printf("bank layout");

    test_device_t device;
    test_device_open(&device, TEST_DEVICE_SIZE, TEST_ERASE_SIZE);

    kvs_t *kvs = kvs_logkvs_create(&device.view);
    assert(kvs != NULL);
    kvs_logkvs_context_t *context = kvs->context;
    assert(context->bank_params[0].address == 0);
    assert(context->bank_params[0].size == NEW_BANK_SIZE);
    assert(context->bank_params[1].address == NEW_BANK_SIZE);
    assert(context->bank_params[1].size == NEW_BANK_SIZE);
    assert(context->size == NEW_BANK_SIZE);

    int ret = kvs->set(kvs, "layout", "persisted", strlen("persisted"), 0);
    assert(ret == KVSTORE_SUCCESS);
    kvs_logkvs_free(kvs);

    kvs = kvs_logkvs_create(&device.view);
    assert(kvs != NULL);
    context = kvs->context;
    assert(context->bank_params[0].size == NEW_BANK_SIZE);
    assert(context->bank_params[1].address == NEW_BANK_SIZE);
    assert(context->num_keys == 1);
    assert_text(kvs, "layout", "persisted");
    kvs_logkvs_free(kvs);
    test_device_close(&device);

    printf(COLOR_GREEN("ok\n"));
}

static void test_read_record_key_check(void) {
    test_printf("read_record key check");

    test_device_t device;
    test_device_open(&device, TEST_DEVICE_SIZE, TEST_ERASE_SIZE);

    uint32_t offset = program_legacy_master(&device.view, 0, 1);
    program_legacy_value(&device.view, offset, "counter", "1");

    test_master_record_t fake_master = {.version = 5, .kvstore_revision = 0};
    program_record(&device.view, LEGACY_BANK_SIZE, "L", &fake_master, sizeof(fake_master), 0, 0);

    kvs_t *kvs = kvs_logkvs_create(&device.view);
    assert(kvs != NULL);
    kvs_logkvs_context_t *context = kvs->context;
    assert(context->active_bank == 1);
    assert(context->bank_version == 2);
    assert_text(kvs, "counter", "1");
    assert_missing(kvs, "L");
    kvs_logkvs_free(kvs);
    test_device_close(&device);

    printf(COLOR_GREEN("ok\n"));
}

static void test_migration_legacy_bank1(void) {
    test_printf("migration from legacy bank 1");

    test_device_t device;
    test_device_open(&device, TEST_DEVICE_SIZE, TEST_ERASE_SIZE);

    uint32_t offset = program_legacy_master(&device.view, 0, 1);
    program_legacy_value(&device.view, offset, "stale", "old-bank0");

    offset = program_legacy_master(&device.view, LEGACY_BANK_SIZE, 2);
    const size_t filler_size = 249794;
    uint8_t *filler = malloc(filler_size);
    assert(filler != NULL);
    for (size_t i = 0; i < filler_size; i++)
        filler[i] = (uint8_t)(i * 31 + 7);
    offset = program_record(&device.view, offset, "filler", filler, filler_size, 0, 0);
    assert(offset == NEW_BANK_SIZE);
    offset = program_legacy_value(&device.view, offset, "tail", "bank1");
    program_legacy_value(&device.view, offset, "setting", "from-bank1");

    kvs_t *kvs = kvs_logkvs_create(&device.view);
    assert(kvs != NULL);
    kvs_logkvs_context_t *context = kvs->context;
    assert(context->active_bank == 0);
    assert(context->bank_version == 3);
    assert(context->num_keys == 3);
    assert_text(kvs, "tail", "bank1");
    assert_text(kvs, "setting", "from-bank1");
    assert_missing(kvs, "stale");

    uint8_t *buffer = malloc(filler_size);
    assert(buffer != NULL);
    size_t size = 0;
    int ret = kvs->get(kvs, "filler", buffer, filler_size, &size, 0);
    assert(ret == KVSTORE_SUCCESS);
    assert(size == filler_size);
    assert(memcmp(buffer, filler, filler_size) == 0);
    free(buffer);
    free(filler);
    kvs_logkvs_free(kvs);

    kvs = kvs_logkvs_create(&device.view);
    assert(kvs != NULL);
    assert_text(kvs, "tail", "bank1");
    assert_text(kvs, "setting", "from-bank1");
    assert_missing(kvs, "stale");
    kvs_logkvs_free(kvs);
    test_device_close(&device);

    printf(COLOR_GREEN("ok\n"));
}

static void test_migration_legacy_bank0(void) {
    test_printf("migration from legacy bank 0");

    test_device_t device;
    test_device_open(&device, TEST_DEVICE_SIZE, TEST_ERASE_SIZE);

    uint32_t offset = program_legacy_master(&device.view, 0, 5);
    offset = program_legacy_value(&device.view, offset, "setting", "from-bank0");
    program_legacy_value(&device.view, offset, "number", "123");

    offset = program_legacy_master(&device.view, LEGACY_BANK_SIZE, 4);
    program_legacy_value(&device.view, offset, "stale", "old-bank1");

    kvs_t *kvs = kvs_logkvs_create(&device.view);
    assert(kvs != NULL);
    kvs_logkvs_context_t *context = kvs->context;
    assert(context->active_bank == 1);
    assert(context->bank_version == 6);
    assert(context->num_keys == 2);
    assert_text(kvs, "setting", "from-bank0");
    assert_text(kvs, "number", "123");
    assert_missing(kvs, "stale");
    kvs_logkvs_free(kvs);

    kvs = kvs_logkvs_create(&device.view);
    assert(kvs != NULL);
    context = kvs->context;
    assert(context->active_bank == 1);
    assert_text(kvs, "setting", "from-bank0");
    assert_text(kvs, "number", "123");
    assert_missing(kvs, "stale");
    kvs_logkvs_free(kvs);
    test_device_close(&device);

    printf(COLOR_GREEN("ok\n"));
}

static void write_interrupted_fixture(blockdevice_t *device, uint8_t source) {
    int ret = device->erase(device, 0, device->size(device));
    assert(ret == 0);

    uint16_t version0 = (source == 0) ? 5 : 1;
    uint16_t version1 = (source == 1) ? 2 : 4;
    uint8_t filler[3000];
    for (size_t i = 0; i < sizeof(filler); i++)
        filler[i] = (uint8_t)(i * 7 + 1);

    uint32_t offset = program_legacy_master(device, 0, version0);
    if (source == 0) {
        offset = program_legacy_value(device, offset, "setting", "from-bank0");
        offset = program_record(device, offset, "filler", filler, sizeof(filler), 0, 0);
        program_legacy_value(device, offset, "counter", "42");
    } else {
        program_legacy_value(device, offset, "stale", "old-bank0");
    }

    offset = program_legacy_master(device, LEGACY_BANK_SIZE, version1);
    if (source == 1) {
        offset = program_legacy_value(device, offset, "setting", "from-bank1");
        offset = program_record(device, offset, "filler", filler, sizeof(filler), 0, 0);
        program_legacy_value(device, offset, "counter", "42");
    } else {
        program_legacy_value(device, offset, "stale", "old-bank1");
    }
}

static void assert_interrupted_fixture_values(kvs_t *kvs, uint8_t source) {
    if (source == 0)
        assert_text(kvs, "setting", "from-bank0");
    else
        assert_text(kvs, "setting", "from-bank1");
    assert_text(kvs, "counter", "42");
    assert_missing(kvs, "stale");

    uint8_t filler[3000];
    for (size_t i = 0; i < sizeof(filler); i++)
        filler[i] = (uint8_t)(i * 7 + 1);
    uint8_t buffer[3000];
    size_t size = 0;
    int ret = kvs->get(kvs, "filler", buffer, sizeof(buffer), &size, 0);
    assert(ret == KVSTORE_SUCCESS);
    assert(size == sizeof(filler));
    assert(memcmp(buffer, filler, sizeof(filler)) == 0);
}

static void test_migration_interrupted(uint8_t source) {
    test_printf("migration interrupted (bank %u)", source);

    test_device_t device;
    test_device_open(&device, TEST_DEVICE_SIZE, TEST_ERASE_SIZE);

    write_interrupted_fixture(&device.view, source);
    blockdevice_t *fault = blockdevice_fault_create(&device.view);
    assert(fault != NULL);
    kvs_t *kvs = kvs_logkvs_create(fault);
    assert(kvs != NULL);
    assert_interrupted_fixture_values(kvs, source);
    uint32_t program_count = blockdevice_fault_program_count(fault);
    assert(program_count > 2);
    kvs_logkvs_free(kvs);
    blockdevice_fault_free(fault);

    for (uint32_t fault_at = 1; fault_at <= program_count; fault_at++) {
        write_interrupted_fixture(&device.view, source);
        fault = blockdevice_fault_create(&device.view);
        assert(fault != NULL);
        blockdevice_fault_set_fault_from(fault, fault_at);
        kvs = kvs_logkvs_create(fault);
        if (kvs != NULL) {
            assert_interrupted_fixture_values(kvs, source);
            kvs_logkvs_free(kvs);
        }
        blockdevice_fault_free(fault);

        fault = blockdevice_fault_create(&device.view);
        assert(fault != NULL);
        kvs = kvs_logkvs_create(fault);
        assert(kvs != NULL);
        assert_interrupted_fixture_values(kvs, source);
        kvs_logkvs_free(kvs);
        blockdevice_fault_free(fault);
    }

    test_device_close(&device);
    printf(COLOR_GREEN("ok\n"));
}

static void test_same_geometry_compatibility(void) {
    test_printf("legacy data with same geometry");

    test_device_t device;
    size_t size = 128 * 1024;
    test_device_open(&device, size, 512);

    uint32_t offset = program_legacy_master(&device.view, 0, 1);
    offset = program_legacy_value(&device.view, offset, "legacy", "value");
    program_legacy_value(&device.view, offset, "other", "kept");

    kvs_t *kvs = kvs_logkvs_create(&device.view);
    assert(kvs != NULL);
    kvs_logkvs_context_t *context = kvs->context;
    assert(context->bank_params[0].size == 64 * 1024);
    assert_text(kvs, "legacy", "value");
    assert_text(kvs, "other", "kept");

    int ret = kvs->set(kvs, "new", "record", strlen("record"), 0);
    assert(ret == KVSTORE_SUCCESS);
    uint8_t filler[512];
    memset(filler, 0x5A, sizeof(filler));
    uint8_t active = context->active_bank;
    while (context->active_bank == active) {
        ret = kvs->set(kvs, "filler", filler, sizeof(filler), 0);
        assert(ret == KVSTORE_SUCCESS);
    }
    assert_text(kvs, "legacy", "value");
    assert_text(kvs, "new", "record");
    kvs_logkvs_free(kvs);

    kvs = kvs_logkvs_create(&device.view);
    assert(kvs != NULL);
    assert_text(kvs, "legacy", "value");
    assert_text(kvs, "new", "record");
    assert_text(kvs, "other", "kept");
    kvs_logkvs_free(kvs);
    test_device_close(&device);

    printf(COLOR_GREEN("ok\n"));
}

static void test_nvm_layout_tests(void) {
    test_bank_layout();
    test_read_record_key_check();
    test_migration_legacy_bank1();
    test_migration_legacy_bank0();
    test_migration_interrupted(1);
    test_migration_interrupted(0);
    test_same_geometry_compatibility();
}
#endif

void test_kvstore_logkvs(void) {
#if PICO_ON_DEVICE
    printf("Log Key-Value Store, Flash memory:\n");
#else
    printf("Log Key-Value Store, Heap memory:\n");
#endif

    blockdevice_t *device = blockdevice_test_create();
    setup(device);

    kvs_t *kvs = kvs_logkvs_create(device);
    assert(kvs != NULL);

    test_basic_crud(kvs);
    test_garbage_collection(kvs);
    test_various_size_key(kvs);
    test_various_size_value(kvs);
    test_various_size_value_garbage_collection(kvs);

    cleanup(device);
    kvs_logkvs_free(kvs);
    blockdevice_test_free(device);

    device = blockdevice_test_create();
    test_bank_size(device);
    test_reboot_after_every_set(device);
    test_torn_invalidation(device);
    test_torn_header(device);
    test_older_format_migrated(device);
    cleanup(device);
    blockdevice_test_free(device);
#if !PICO_ON_DEVICE
    printf("Log Key-Value Store, Layout and Migration:\n");
    test_nvm_layout_tests();
#endif
}
