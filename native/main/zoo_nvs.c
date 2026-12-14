#include "zoo_nvs.h"
#include "sdkconfig.h"

#if CONFIG_MEDVE_NATIVE_FRESH_FILESYSTEM
#include "fresh_layout.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "native_storage.h"
#include <errno.h>
#include <stdio.h>
#include <sys/stat.h>

#include <string.h>

static const char name_space[]="medve_zoo";
static const char surprise_key[]="surprise_v1";
#ifndef MEDVE_ZOO_BRAIN_ROOT
#define MEDVE_ZOO_BRAIN_ROOT "/data/zoo-brains-native-v1"
#endif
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

medve_zoo_save_status_t medve_zoo_surprise_load(char out[MEDVE_ZOO_SURPRISE_ID_BYTES])
{
    if (!out || !setup()) return MEDVE_ZOO_SAVE_UNAVAILABLE;
    out[0]=0;
    nvs_handle_t handle;
    esp_err_t err=nvs_open(name_space,NVS_READONLY,&handle);
    if (err==ESP_ERR_NVS_NOT_FOUND) return MEDVE_ZOO_SAVE_EMPTY;
    if (err!=ESP_OK) return MEDVE_ZOO_SAVE_UNAVAILABLE;
    char id[MEDVE_ZOO_SURPRISE_ID_BYTES]={0};
    size_t size=sizeof id;
    err=nvs_get_blob(handle,surprise_key,id,&size);
    nvs_close(handle);
    if (err==ESP_ERR_NVS_NOT_FOUND || (err==ESP_OK && size==1 && !id[0]))
        return MEDVE_ZOO_SAVE_EMPTY;
    if (err!=ESP_OK || size<2 || size>sizeof id ||
        memchr(id,0,size)!=id+size-1 || !medve_zoo_save_actor_supported(id))
        return MEDVE_ZOO_SAVE_INVALID;
    memcpy(out,id,size);
    return MEDVE_ZOO_SAVE_VALID;
}
bool medve_zoo_surprise_slot_empty(const char *id)
{
    medve_zoo_care_t care;
    medve_zoo_life_t life;
    uint64_t epoch;
    if (medve_zoo_nvs_load_status(id,&care,&life,&epoch)!=MEDVE_ZOO_SAVE_EMPTY ||
        !medve_storage_is_mounted()) return false;
    /* Any existing brain directory (including a partial checkpoint) is
     * deliberately treated as occupied; never restore, delete, or create it. */
    char path[sizeof MEDVE_ZOO_BRAIN_ROOT+MEDVE_ZOO_SURPRISE_ID_BYTES];
    const int n=snprintf(path,sizeof path,"%s/%s",MEDVE_ZOO_BRAIN_ROOT,id);
    if (n<0 || (size_t)n>=sizeof path) return false;
    struct stat st;
    return stat(path,&st)!=0 && errno==ENOENT;
}
static bool surprise_write(const char *value)
{
    nvs_handle_t handle;
    if (nvs_open(name_space,NVS_READWRITE,&handle)!=ESP_OK) return false;
    esp_err_t err=nvs_set_blob(handle,surprise_key,value,strlen(value)+1);
    if (err==ESP_OK) err=nvs_commit(handle);
    nvs_close(handle);
    return err==ESP_OK;
}
bool medve_zoo_surprise_reserve(const char *id)
{
    char prior[MEDVE_ZOO_SURPRISE_ID_BYTES];
    return medve_zoo_surprise_load(prior)==MEDVE_ZOO_SAVE_EMPTY &&
           medve_zoo_surprise_slot_empty(id) && surprise_write(id);
}
bool medve_zoo_surprise_finish(const char *id)
{
    char prior[MEDVE_ZOO_SURPRISE_ID_BYTES];
    medve_zoo_care_t care;
    medve_zoo_life_t life;
    uint64_t epoch;
    if (!id || medve_zoo_nvs_load_status(id,&care,&life,&epoch)!=MEDVE_ZOO_SAVE_VALID ||
        medve_zoo_life_stage(&life)!=MEDVE_ZOO_LIFE_JUVENILE) return false;
    const medve_zoo_save_status_t marker=medve_zoo_surprise_load(prior);
    /* A commit error can be ambiguous. A cleared marker plus a valid
     * juvenile is already the successful end state. */
    return marker==MEDVE_ZOO_SAVE_EMPTY ||
           (marker==MEDVE_ZOO_SAVE_VALID && !strcmp(prior,id) && surprise_write(""));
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

medve_zoo_save_status_t medve_zoo_surprise_load(char out[MEDVE_ZOO_SURPRISE_ID_BYTES])
{ if(out)out[0]=0; return MEDVE_ZOO_SAVE_UNAVAILABLE; }
bool medve_zoo_surprise_slot_empty(const char *id) { (void)id; return false; }
bool medve_zoo_surprise_reserve(const char *id) { (void)id; return false; }
bool medve_zoo_surprise_finish(const char *id) { (void)id; return false; }
#endif
