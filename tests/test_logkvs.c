#include <assert.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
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
            // GC invalidated the bank it moved from.
            char magic[4];
            device->read(device, magic, context->bank_params[bank].address, sizeof(magic));
            assert(memcmp(magic, "VKSL", sizeof(magic)) != 0);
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

// The other bank is invalidated by zeroing its master record, not by an
// erase: the records after it are still there.
static bool zeroed_not_erased(blockdevice_t *device, kvs_t *kvs) {
    kvs_logkvs_context_t *context = kvs->context;
    uint8_t head[64];
    device->read(device, head, context->bank_params[1 - context->active_bank].address,
                 sizeof(head));
    for (uint32_t k = 0; k < context->master_record_size; k++) {
        if (head[k] != 0) {
            return false;
        }
    }
    return head[context->master_record_size] != 0xFF;
}

/*
 * Older code left the bank GC moved from valid and restarted the bank
 * version from 0 at every boot, so the stale bank may carry the same or a
 * higher version than the bank GC moved to.
 */
static void test_stale_bank_from_older_code(blockdevice_t *device, int collections_before,
                                            uint16_t restart_version) {
    test_printf("stale bank %d, GC version restarted at %u", collections_before % 2,
                restart_version);
    setup(device);
    blockdevice_t view = *device;
    view.deinit = keep_device;

    kvs_t *kvs = reboot(NULL, &view);
    kvs_logkvs_context_t *context = kvs->context;
    context->revision = 0;
    uint8_t *unit = malloc(device->erase_size);
    const char constant[] = "set once";
    assert(kvs->set(kvs, "constant", constant, sizeof(constant), 0) == KVSTORE_SUCCESS);

    // The bank to leave carries version collections_before + 1.
    uint32_t i = 0;
    for (int collections = 0; collections < collections_before; i++) {
        uint8_t bank = context->active_bank;
        assert(kvs->set(kvs, "counter", &i, sizeof(i), 0) == KVSTORE_SUCCESS);
        collections += bank != context->active_bank;
    }
    // The next GC as older code ran it: the version restarted, the old bank kept.
    uint8_t stale = context->active_bank;
    bd_size_t stale_address = context->bank_params[stale].address;
    do {
        device->read(device, unit, stale_address, device->erase_size);
        context->bank_version = restart_version;
        i++;
        assert(kvs->set(kvs, "counter", &i, sizeof(i), 0) == KVSTORE_SUCCESS);
    } while (context->active_bank == stale);
    device->erase(device, stale_address, device->erase_size);
    device->program(device, unit, stale_address, device->erase_size);
    free(unit);

    kvs = reboot(kvs, &view);
    assert_value(kvs, "counter", &i, sizeof(i));
    assert_value(kvs, "constant", constant, sizeof(constant));
    assert(zeroed_not_erased(device, kvs));

    // Later boots agree.
    kvs = reboot(kvs, &view);
    assert_value(kvs, "counter", &i, sizeof(i));
    kvs_logkvs_free(kvs);
    printf(COLOR_GREEN("ok\n"));
}

/*
 * Power lost before GC zeroed the master record of the bank it moved from.
 * Both banks are valid and of this revision, and the stale one has the shorter
 * log: the version must decide.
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

/*
 * The first GC of this code after older code: the bank it moves to carries
 * this revision, the one it leaves does not, and invalidating that is torn.
 */
static void test_torn_first_gc(blockdevice_t *device) {
    test_printf("first GC after older code, invalidation torn");
    setup(device);
    blockdevice_t view = *device;
    view.deinit = keep_device;

    kvs_t *kvs = reboot(NULL, &view);
    kvs_logkvs_context_t *context = kvs->context;
    context->revision = 0;
    // Two GCs, so that older code leaves its data in bank 0
    uint32_t i = 0;
    for (int collections = 0; collections < 2; i++) {
        uint8_t bank = context->active_bank;
        assert(kvs->set(kvs, "counter", &i, sizeof(i), 0) == KVSTORE_SUCCESS);
        collections += bank != context->active_bank;
    }

    kvs = reboot(kvs, &view);
    context = kvs->context;
    size_t unit = device->erase_size;
    bd_size_t old = context->bank_params[0].address;
    uint8_t *head = malloc(unit);
    do {
        device->read(device, head, old, unit);
        i++;
        assert(kvs->set(kvs, "counter", &i, sizeof(i), 0) == KVSTORE_SUCCESS);
    } while (context->active_bank == 0);
    // The zeroing of its master record never happened
    device->erase(device, old, unit);
    device->program(device, head, old, unit);
    free(head);

    kvs = reboot(kvs, &view);
    assert_value(kvs, "counter", &i, sizeof(i));
    kvs_logkvs_free(kvs);
    printf(COLOR_GREEN("ok\n"));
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

    kvs_t *kvs = reboot(NULL, &view);
    kvs_logkvs_context_t *context = kvs->context;
    uint32_t i = 0;
    for (; i < 10; i++) {
        assert(kvs->set(kvs, "counter", &i, sizeof(i), 0) == KVSTORE_SUCCESS);
    }
    i--;
    bd_size_t end = context->bank_params[context->active_bank].address + context->free_space_offset;
    kvs_logkvs_free(kvs);
    const uint32_t header[] = {0x4C534B56, 24, 0, 4, 0xFFFFFF04};
    device->program(device, header, end, 17);

    kvs = reboot(NULL, &view);
    assert_value(kvs, "counter", &i, sizeof(i));
    kvs_logkvs_free(kvs);
    printf(COLOR_GREEN("ok\n"));
}

/*
 * Older code run again over a bank of this revision: its GC restarts the
 * version and leaves this bank valid. Back on this code, its bank is newer.
 */
static void test_older_code_in_between(blockdevice_t *device) {
    test_printf("older code run in between");
    setup(device);
    blockdevice_t view = *device;
    view.deinit = keep_device;

    kvs_t *kvs = reboot(NULL, &view);
    kvs_logkvs_context_t *context = kvs->context;
    uint32_t i = 0;
    for (int collections = 0; collections < 2; i++) {
        uint8_t bank = context->active_bank;
        assert(kvs->set(kvs, "counter", &i, sizeof(i), 0) == KVSTORE_SUCCESS);
        collections += bank != context->active_bank;
    }

    kvs = reboot(kvs, &view);
    context = kvs->context;
    context->revision = 0;
    context->bank_version = 0;
    size_t unit = device->erase_size;
    uint8_t current = context->active_bank;
    bd_size_t address = context->bank_params[current].address;
    uint8_t *head = malloc(unit);
    do {
        device->read(device, head, address, unit);
        i++;
        assert(kvs->set(kvs, "counter", &i, sizeof(i), 0) == KVSTORE_SUCCESS);
    } while (context->active_bank == current);
    // Older code left this bank valid
    device->erase(device, address, unit);
    device->program(device, head, address, unit);
    free(head);
    for (int k = 0; k < 5; k++) {
        i++;
        assert(kvs->set(kvs, "counter", &i, sizeof(i), 0) == KVSTORE_SUCCESS);
    }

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
    test_reboot_after_every_set(device);
    test_torn_invalidation(device);
    test_torn_first_gc(device);
    test_torn_header(device);
    test_older_code_in_between(device);
    // Restarted at 0 the bank moved to gets version 1: lower than the stale
    // bank's 2 or 3. Restarted one below the stale version it gets the same.
    for (int collections = 1; collections <= 2; collections++) {
        test_stale_bank_from_older_code(device, collections, 0);
        test_stale_bank_from_older_code(device, collections, collections);
    }
    cleanup(device);
    blockdevice_test_free(device);
}
