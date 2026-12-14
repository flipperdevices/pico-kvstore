#include <assert.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "crc32_ansi.h"
#include "kvstore_logkvs.h"
#include "pico/stdlib.h"
#include "utils.h"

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
 * Banks of older code are not read: their age cannot be told, so the store
 * starts empty, and stays so after a reboot.
 */
static void test_older_format_ignored(blockdevice_t *device) {
    test_printf("older format ignored");
    setup(device);
    blockdevice_t view = *device;
    view.deinit = keep_device;

    const uint16_t master[2] = {1, 0};
    const uint32_t old = 77;
    bd_size_t offset = program_older_record(device, 0, "LSKV", master, sizeof(master));
    program_older_record(device, offset, "counter", &old, sizeof(old));

    kvs_t *kvs = reboot(NULL, &view);
    uint32_t value = 0;
    size_t size = 0;
    assert(kvs->get(kvs, "counter", &value, sizeof(value), &size, 0) ==
           KVSTORE_ERROR_ITEM_NOT_FOUND);
    const uint32_t i = 5;
    assert(kvs->set(kvs, "counter", &i, sizeof(i), 0) == KVSTORE_SUCCESS);
    kvs = reboot(kvs, &view);
    assert_value(kvs, "counter", &i, sizeof(i));
    kvs_logkvs_free(kvs);
    printf(COLOR_GREEN("ok\n"));
}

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
    test_older_format_ignored(device);
    cleanup(device);
    blockdevice_test_free(device);
}
