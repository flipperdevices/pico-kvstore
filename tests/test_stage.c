#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "blockdevice_stage.h"
#include "utils.h"

static void test_read_write_cache_at_zero(void) {
    test_printf("read from the write cache at address 0");

    blockdevice_t *underlying = blockdevice_test_create();
    underlying->erase(underlying, 0, underlying->size(underlying));
    blockdevice_t *device = blockdevice_stage_create(underlying);

    // Shorter than a program unit of the underlying device: stays in the write cache
    const uint8_t data[4] = {1, 2, 3, 4};
    int res = device->program(device, data, 0, sizeof(data));
    assert(res == BD_ERROR_OK);
    uint8_t read[sizeof(data)] = {0};
    res = device->read(device, read, 0, sizeof(read));
    assert(res == BD_ERROR_OK);
    assert(memcmp(read, data, sizeof(data)) == 0);

    blockdevice_stage_free(device);
    blockdevice_test_free(underlying);
    printf(COLOR_GREEN("ok\n"));
}

void test_stage(void) {
    printf("Stage block device:\n");
    test_read_write_cache_at_zero();
}
