#include "esp_partition.h"
#include "esp_littlefs.h"
#include "native_storage.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static esp_partition_t parts[] = {
    {"nvs", 0x9000, 0x6000, 1, 2, false, false},
    {"otadata", 0xf000, 0x2000, 1, 0, false, false},
    {"phy_init", 0x11000, 0x1000, 1, 1, false, false},
    {"ota_0", 0x20000, 0x300000, 0, 0x10, false, false},
    {"ota_1", 0x320000, 0x300000, 0, 0x11, false, false},
    {"userdata", 0x620000, 0x9E0000, 1, 0x83, false, false},
};
static size_t read_bytes;
static unsigned mounts, formats, yields;
static int scenario;

const esp_partition_t *esp_partition_get(esp_partition_iterator_t i) { return &parts[i-1]; }
esp_partition_iterator_t esp_partition_next(esp_partition_iterator_t i) { return i == 6 ? 0 : i+1; }
void esp_partition_iterator_release(esp_partition_iterator_t i) { (void)i; }
esp_partition_iterator_t esp_partition_find(esp_partition_type_t t,
                                            esp_partition_subtype_t s, const char *label)
{
    assert(t == 0xff && s == 0xff && !label);
    return 1;
}
const esp_partition_t *esp_partition_find_first(esp_partition_type_t t,
                                  esp_partition_subtype_t s, const char *label)
{
    for (size_t i = 0; i < 6; ++i)
        if (parts[i].type == t && parts[i].subtype == s && !strcmp(parts[i].label,label))
            return &parts[i];
    return NULL;
}
int esp_partition_read(const esp_partition_t *p, size_t offset, void *data, size_t n)
{
    assert(p == &parts[5] && offset == read_bytes && offset + n <= p->size);
    read_bytes += n;
    memset(data, 0xff, n);
    if (scenario == 'R') return -1;
    if (scenario == 'D' && read_bytes == p->size) ((unsigned char *)data)[n-1] = 0x33;
    return ESP_OK;
}
void vTaskDelay(int ticks) { assert(ticks == 1); ++yields; }
esp_err_t esp_littlefs_info(const char *label, size_t *total, size_t *used)
{
    assert(!strcmp(label, "userdata"));
    *total = parts[5].size;
    *used = 0;
    return ESP_OK;
}
esp_err_t esp_vfs_littlefs_register(const esp_vfs_littlefs_conf_t *cfg)
{
    assert(!strcmp(cfg->partition_label,"userdata") && !cfg->dont_mount);
    if (cfg->format_if_mount_failed) {
        ++formats;
        assert(read_bytes == parts[5].size && yields > 0);
        return scenario == 'P' ? -1 : ESP_OK;
    }
    ++mounts;
    return scenario == 'M' ? ESP_OK : -1;
}
int main(int argc, char **argv)
{
    assert(argc == 2);
    scenario = argv[1][0];
    if (scenario == 'L') parts[1].address += 0x1000;
    if (scenario == 'W') parts[5].readonly = true;
    bool ok = medve_storage_boot_oneclick();
    assert(ok == (scenario == 'B' || scenario == 'M'));
    assert(ok == medve_storage_is_mounted());
    assert(formats == (unsigned)(scenario == 'B' || scenario == 'P'));
    if (scenario == 'L' || scenario == 'W') assert(!mounts && !read_bytes);
    else assert(mounts == 1);
    if (scenario == 'M') assert(!read_bytes);
    if (scenario == 'D') assert(read_bytes == parts[5].size);
    if (scenario == 'R') assert(read_bytes == 1024);
    if (ok) {
        assert(medve_storage_boot_oneclick());
        assert(mounts == 1 && formats == (unsigned)(scenario == 'B'));
    }
    printf("one-click storage scenario %c OK\n", scenario);
    return 0;
}
