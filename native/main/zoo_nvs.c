#include "zoo_nvs.h"
#include "sdkconfig.h"

#if CONFIG_MEDVE_NATIVE_FRESH_FILESYSTEM
#include "esp_partition.h"
#include "nvs.h"
#include "nvs_flash.h"

#include <string.h>

static const char name_space[]="medve_zoo";
static bool ready;

/* Compare all six descriptors, in any enumeration order. The shared mount
 * guard checks only the OTA_0/OTA_1/userdata tuple; Zoo also needs unambiguous
 * NVS and no legacy factory/VFS or other unexpected descriptors. */
static bool exact_fresh_table(void)
{
    static const struct {
        const char *label;
        uint32_t address, size;
        esp_partition_type_t type;
        esp_partition_subtype_t subtype;
    } wanted[]={
        {"nvs",      0x9000, 0x6000, ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_NVS},
        {"otadata",  0xf000, 0x2000, ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_OTA},
        {"phy_init", 0x11000,0x1000, ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_PHY},
        {"ota_0",    0x20000,0x300000,ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_0},
        {"ota_1",    0x320000,0x300000,ESP_PARTITION_TYPE_APP,ESP_PARTITION_SUBTYPE_APP_OTA_1},
        {"userdata", 0x620000,0x9E0000,ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_LITTLEFS},
    };
    const size_t count=sizeof wanted/sizeof wanted[0];
    unsigned seen=0;
    esp_partition_iterator_t it=esp_partition_find(ESP_PARTITION_TYPE_ANY,
                                                    ESP_PARTITION_SUBTYPE_ANY,NULL);
    while (it) {
        const esp_partition_t *p=esp_partition_get(it);
        size_t i=0;
        if (p && !p->encrypted && !p->readonly) {
            for (;i<count;++i)
                if (p->type==wanted[i].type && p->subtype==wanted[i].subtype &&
                    p->address==wanted[i].address && p->size==wanted[i].size &&
                    !strcmp(p->label,wanted[i].label)) break;
        } else {
            i=count;
        }
        if (i==count || (seen & (1u<<i))) {
            esp_partition_iterator_release(it);
            return false;
        }
        seen |= 1u<<i;
        it=esp_partition_next(it);
    }
    return seen==(1u<<count)-1u;
}

static bool setup(void)
{
    if (!exact_fresh_table()) return false;
    if (ready) return true;
    /* Never try to erase/reinitialize after a no-free-pages or init error. */
    if (nvs_flash_init()!=ESP_OK) return false;
    ready=true;
    return true;
}

static medve_zoo_save_status_t load(const char *id, medve_zoo_care_t *state, medve_zoo_life_t *life, uint64_t *epoch)
{
    nvs_handle_t handle;
    esp_err_t err=nvs_open(name_space,NVS_READONLY,&handle);
    if (err==ESP_ERR_NVS_NOT_FOUND) return MEDVE_ZOO_SAVE_EMPTY;
    if (err!=ESP_OK) return MEDVE_ZOO_SAVE_UNAVAILABLE;
    uint8_t bytes[MEDVE_ZOO_TIMED_WIRE_BYTES];
    size_t size=sizeof bytes;
    err=nvs_get_blob(handle,id,bytes,&size);
    nvs_close(handle);
    if (err==ESP_ERR_NVS_NOT_FOUND) return MEDVE_ZOO_SAVE_EMPTY;
    if (err!=ESP_OK || !medve_zoo_timed_decode(id,bytes,size,state,life,epoch))
        return MEDVE_ZOO_SAVE_INVALID;
    return MEDVE_ZOO_SAVE_VALID;
}

medve_zoo_save_status_t medve_zoo_nvs_load_status(const char *id,
                                                  medve_zoo_care_t *state, medve_zoo_life_t *life, uint64_t *epoch)
{
    if (!state || !life || !epoch || !medve_zoo_save_actor_supported(id) || !setup())
        return MEDVE_ZOO_SAVE_UNAVAILABLE;
    return load(id,state,life,epoch);
}

bool medve_zoo_nvs_save(const char *id,const medve_zoo_care_t *state, const medve_zoo_life_t *life, uint64_t epoch)
{
    uint8_t bytes[MEDVE_ZOO_TIMED_WIRE_BYTES];
    const size_t size=medve_zoo_timed_encode(id,state,life,epoch,bytes,sizeof bytes);
    if (!size || !setup()) return false;
    medve_zoo_care_t old;
    medve_zoo_life_t old_life;
    uint64_t old_epoch;
    const medve_zoo_save_status_t prior=load(id,&old,&old_life,&old_epoch);
    if (prior!=MEDVE_ZOO_SAVE_VALID && prior!=MEDVE_ZOO_SAVE_EMPTY) return false;
    nvs_handle_t handle;
    if (nvs_open(name_space,NVS_READWRITE,&handle)!=ESP_OK) return false;
    esp_err_t err=nvs_set_blob(handle,id,bytes,size);
    if (err==ESP_OK) err=nvs_commit(handle);
    nvs_close(handle);
    return err==ESP_OK;
}
#else
medve_zoo_save_status_t medve_zoo_nvs_load_status(const char *id,
                                                  medve_zoo_care_t *state, medve_zoo_life_t *life, uint64_t *epoch)
{
    (void)id; (void)state; (void)life; (void)epoch;
    return MEDVE_ZOO_SAVE_UNAVAILABLE;
}

bool medve_zoo_nvs_save(const char *id,const medve_zoo_care_t *state, const medve_zoo_life_t *life, uint64_t epoch)
{
    (void)id; (void)state; (void)life; (void)epoch;
    return false;
}
#endif

