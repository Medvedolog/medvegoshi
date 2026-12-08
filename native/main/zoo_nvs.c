#include "zoo_nvs.h"
#include "sdkconfig.h"

#if CONFIG_MEDVE_NATIVE_FRESH_FILESYSTEM
#include "fresh_layout.h"
#include "nvs.h"
#include "nvs_flash.h"

#include <string.h>

static const char name_space[]="medve_zoo";
static bool ready;

static bool setup(void)
{
    if (!medve_exact_fresh_table()) return false;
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

