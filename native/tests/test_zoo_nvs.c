/* Host tests link the real codec and NVS wrapper, using fake IDF plumbing.
 * Commit failure below is a simulated return code, not a power-loss model. */
#include "zoo_nvs.h"
#include "esp_partition.h"
#include "nvs.h"
#include <assert.h>
#include <math.h>
#include <errno.h>
#include <sys/stat.h>
#include <stdio.h>
#include <string.h>

static const char *const actors[]={
    "capi","elefante","pato","polvo","calopsita","cachorro","gato",
    "et","sapinho","girafa","bjorni","fennec"
};
enum { ACTORS=sizeof actors/sizeof actors[0], EXTRA_BYTES=20 };
typedef struct {
    unsigned char bytes[MEDVE_ZOO_TIMED_WIRE_BYTES+EXTRA_BYTES];
    size_t size;
} record_t;
static record_t records[ACTORS+1];
static record_t staged;
static int staged_slot=-1;
static bool ns_exists, read_error, commit_failure, init_error;
static unsigned init_calls, write_calls, read_calls;
static unsigned partition_count=6;
static bool mounted=true, brain_present, brain_error;
bool medve_storage_is_mounted(void) { return mounted; }
/* No actual host paths are inspected or created by this fixture. */
int stat(const char *path,struct stat *out)
{
    assert(!strncmp(path,"/data/zoo-brains-native-v1/",26));
    if (brain_present) { memset(out,0,sizeof *out);return 0; }
    errno=brain_error?EIO:ENOENT;
    return -1;
}

/* Deliberately shuffled: only exact descriptors matter, not table order. */
static esp_partition_t parts[]={
    {"ota_1",0x320000,0x300000,0,0x11,false,false},
    {"nvs",0x9000,0x6000,1,2,false,false},
    {"userdata",0x620000,0x9E0000,1,0x83,false,false},
    {"ota_0",0x20000,0x300000,0,0x10,false,false},
    {"otadata",0xf000,0x2000,1,0,false,false},
    {"phy_init",0x11000,0x1000,1,1,false,false},
    {"vfs",0x200000,0xe00000,1,0x81,false,false},
};

esp_partition_iterator_t esp_partition_find(esp_partition_type_t type,
                                             esp_partition_subtype_t subtype,
                                             const char *label)
{
    assert(type==ESP_PARTITION_TYPE_ANY && subtype==ESP_PARTITION_SUBTYPE_ANY && !label);
    return partition_count ? 1 : 0;
}
const esp_partition_t *esp_partition_get(esp_partition_iterator_t it)
{ assert(it && it<=partition_count); return &parts[it-1]; }
esp_partition_iterator_t esp_partition_next(esp_partition_iterator_t it)
{ assert(it && it<=partition_count); return it<partition_count ? it+1 : 0; }
void esp_partition_iterator_release(esp_partition_iterator_t it)
{ assert(it && it<=partition_count); }

esp_err_t nvs_flash_init(void)
{ ++init_calls; return init_error ? -10 : ESP_OK; }

static int slot_for(const char *id)
{
    if (!strcmp(id,"surprise_v1")) return ACTORS;
    for (unsigned i=0;i<ACTORS;++i) if (!strcmp(id,actors[i])) return (int)i;
    assert(false);
    return -1;
}

esp_err_t nvs_open(const char *name,int mode,nvs_handle_t *out)
{
    assert(!strcmp(name,"medve_zoo"));
    assert(mode==NVS_READONLY || mode==NVS_READWRITE);
    if (mode==NVS_READONLY && !ns_exists) return ESP_ERR_NVS_NOT_FOUND;
    if (mode==NVS_READWRITE) ns_exists=true;
    *out=1+mode;
    return ESP_OK;
}

esp_err_t nvs_get_blob(nvs_handle_t h,const char *key,void *dst,size_t *size)
{
    assert(h==1);
    ++read_calls;
    if (read_error) return -50;
    const record_t *rec=&records[slot_for(key)];
    if (!rec->size) return ESP_ERR_NVS_NOT_FOUND;
    if (*size<rec->size) { *size=rec->size; return ESP_ERR_NVS_INVALID_LENGTH; }
    memcpy(dst,rec->bytes,rec->size);
    *size=rec->size;
    return ESP_OK;
}

esp_err_t nvs_set_blob(nvs_handle_t h,const char *key,const void *src,size_t size)
{
    assert(h==2 && staged_slot<0);
    staged_slot=slot_for(key);
    assert(staged_slot==ACTORS?(size>0 && size<=MEDVE_ZOO_SURPRISE_ID_BYTES):
           size==MEDVE_ZOO_TIMED_WIRE_BYTES);
    staged.size=size;
    memcpy(staged.bytes,src,size);
    ++write_calls;
    return ESP_OK;
}

esp_err_t nvs_commit(nvs_handle_t h)
{
    assert(h==2 && staged_slot>=0);
    if (commit_failure) return -51;
    records[staged_slot]=staged;
    return ESP_OK;
}
void nvs_close(nvs_handle_t h)
{
    assert(h==1 || h==2);
    if (h==2) staged_slot=-1;
}

static void same(const medve_zoo_care_t *a,const medve_zoo_care_t *b)
{
    assert(a->satiety==b->satiety && a->happiness==b->happiness &&
           a->energy==b->energy && a->health==b->health &&
           a->waste==b->waste && a->sick==b->sick && a->asleep==b->asleep &&
           a->nap==b->nap);
}

int main(void)
{
    medve_zoo_care_t pet={.satiety=12.25,.happiness=99.5,.energy=0.15,.health=67.1,
                          .waste=2,.sick=true,.asleep=true,.nap=true};
    const medve_zoo_care_t original=pet;
    medve_zoo_care_t out={0};
    const medve_zoo_care_t sentinel=out;
    unsigned char blob[MEDVE_ZOO_CARE_WIRE_BYTES];
    assert(medve_zoo_save_encode("capi",&pet,blob,sizeof blob)==sizeof blob);
    assert(!memcmp(blob,"MGZ1",4) && !memcmp(blob+8,"capi\0\0\0\0\0\0\0",12));
    assert(!medve_zoo_save_decode("fennec",blob,sizeof blob,&out));
    assert(!medve_zoo_save_decode("capi",blob,sizeof blob-1,&out));
    same(&out,&sentinel);
    for (size_t i=0;i<sizeof blob;++i)
        for (unsigned bit=1;bit<256;bit<<=1) {
            blob[i]^=(unsigned char)bit;
            assert(!medve_zoo_save_decode("capi",blob,sizeof blob,&out));
            same(&out,&sentinel);
            blob[i]^=(unsigned char)bit;
        }
    assert(medve_zoo_save_decode("capi",blob,sizeof blob,&out));
    same(&out,&pet);
    pet.energy=NAN;
    assert(!medve_zoo_save_encode("capi",&pet,blob,sizeof blob));
    pet=original;

    medve_zoo_life_t life={.age_minutes=1234.125,.adult_days=21};
    medve_zoo_life_t read_life={0};
    const uint64_t stamp=UINT64_C(1796716800);
    uint64_t read_epoch=0;
    uint8_t both[MEDVE_ZOO_RESIDENT_WIRE_BYTES];
    assert(medve_zoo_resident_encode("capi",&pet,&life,both,sizeof both)==sizeof both);
    for (size_t j=0;j<sizeof both;++j) for (unsigned bit=1;bit<256;bit<<=1) {
        both[j]^=(uint8_t)bit;
        assert(!medve_zoo_resident_decode("capi",both,sizeof both,&out,&read_life));
        assert(!read_life.adult_days);
        both[j]^=(uint8_t)bit;
    }
    assert(medve_zoo_resident_decode("capi",both,sizeof both,&out,&read_life));
    assert(read_life.age_minutes==life.age_minutes && read_life.adult_days==21 && !read_life.departed);
    assert(medve_zoo_save_encode("capi",&pet,blob,sizeof blob)==sizeof blob);
    assert(medve_zoo_resident_decode("capi",blob,sizeof blob,&out,&read_life));
    assert(medve_zoo_life_stage(&read_life)==MEDVE_ZOO_LIFE_ADULT);same(&out,&pet);
    uint8_t timed[MEDVE_ZOO_TIMED_WIRE_BYTES];
    assert(medve_zoo_timed_encode("capi",&pet,&life,stamp,timed,sizeof timed)==sizeof timed);
    for (size_t j=0;j<sizeof timed;++j) for (unsigned bit=1;bit<256;bit<<=1) {
        timed[j]^=(uint8_t)bit;
        assert(!medve_zoo_timed_decode("capi",timed,sizeof timed,&out,&read_life,&read_epoch));
        assert(read_epoch==0);
        timed[j]^=(uint8_t)bit;
    }
    assert(!medve_zoo_timed_decode("fennec",timed,sizeof timed,&out,&read_life,&read_epoch));
    assert(medve_zoo_timed_decode("capi",timed,sizeof timed,&out,&read_life,&read_epoch));
    assert(read_epoch==stamp && read_life.age_minutes==life.age_minutes);
    assert(medve_zoo_timed_decode("capi",both,sizeof both,&out,&read_life,&read_epoch));
    assert(read_epoch==0);
    assert(!medve_zoo_nvs_save("pip",&pet,&life,stamp) && !medve_zoo_nvs_save("ryska",&pet,&life,stamp));
    assert(!medve_zoo_nvs_save("../capi",&pet,&life,stamp));
    partition_count=7; /* extra VFS is not an allowed layout */
    assert(!medve_zoo_nvs_save("capi",&pet,&life,stamp));
    partition_count=5; /* missing PHY descriptor */
    assert(!medve_zoo_nvs_save("capi",&pet,&life,stamp));
    partition_count=6;
    parts[1].address++;
    assert(!medve_zoo_nvs_save("capi",&pet,&life,stamp));
    parts[1].address--;
    parts[1].readonly=true;
    assert(!medve_zoo_nvs_save("capi",&pet,&life,stamp));
    parts[1].readonly=false;
    assert(init_calls==0 && write_calls==0 && read_calls==0);
    init_error=true;
    assert(!medve_zoo_nvs_save("capi",&pet,&life,stamp) && init_calls==1 && write_calls==0);
    init_error=false;

    char reserved[MEDVE_ZOO_SURPRISE_ID_BYTES];
    assert(medve_zoo_surprise_load(reserved)==MEDVE_ZOO_SAVE_EMPTY);
    mounted=false;
    assert(!medve_zoo_surprise_reserve("fennec"));
    mounted=true;
    brain_present=true;
    assert(!medve_zoo_surprise_slot_empty("fennec"));
    brain_present=false;brain_error=true;
    assert(!medve_zoo_surprise_reserve("fennec"));
    brain_error=false;
    commit_failure=true;
    assert(!medve_zoo_surprise_reserve("fennec"));
    assert(medve_zoo_surprise_load(reserved)==MEDVE_ZOO_SAVE_EMPTY);
    commit_failure=false;
    assert(medve_zoo_surprise_reserve("fennec"));
    assert(!medve_zoo_surprise_reserve("capi"));
    assert(medve_zoo_surprise_load(reserved)==MEDVE_ZOO_SAVE_VALID && !strcmp(reserved,"fennec"));
    assert(!medve_zoo_surprise_finish("fennec")); /* no durable hatch yet */
    assert(!medve_zoo_surprise_finish("capi"));
    const medve_zoo_life_t juvenile={.age_minutes=1440,.adult_days=21};
    assert(medve_zoo_nvs_save("fennec",&pet,&juvenile,0));
    commit_failure=true;
    assert(!medve_zoo_surprise_finish("fennec"));
    assert(medve_zoo_surprise_load(reserved)==MEDVE_ZOO_SAVE_VALID);
    commit_failure=false;
    assert(medve_zoo_surprise_finish("fennec") && medve_zoo_surprise_finish("fennec"));
    assert(medve_zoo_surprise_load(reserved)==MEDVE_ZOO_SAVE_EMPTY);
    assert(!medve_zoo_surprise_reserve("fennec")); /* no overwrite */
    records[ACTORS]=(record_t){.bytes={'p','i','p',0},.size=4};
    assert(medve_zoo_surprise_load(reserved)==MEDVE_ZOO_SAVE_INVALID);
    assert(!medve_zoo_surprise_reserve("capi"));
    records[ACTORS]=(record_t){0};
    records[slot_for("fennec")]=(record_t){0};

    for (unsigned i=0;i<ACTORS;++i) {
        assert(medve_zoo_nvs_load_status(actors[i],&out,&read_life,&read_epoch)==MEDVE_ZOO_SAVE_EMPTY);
        pet.satiety=10.25+i; life.age_minutes=1234.125+i;
        assert(medve_zoo_nvs_save(actors[i],&pet,&life,stamp));
    }
    for (unsigned i=0;i<ACTORS;++i) {
        assert(medve_zoo_nvs_load_status(actors[i],&out,&read_life,&read_epoch)==MEDVE_ZOO_SAVE_VALID);
        pet.satiety=10.25+i;
        same(&out,&pet);
        assert(read_epoch==stamp);
        assert(read_life.age_minutes==1234.125+i && read_life.adult_days==21);
    }
    const unsigned before=write_calls;
    const record_t second=records[1];
    records[1]=records[0]; /* valid CRC but wrong actor tag */
    assert(medve_zoo_nvs_load_status(actors[1],&out,&read_life,&read_epoch)==MEDVE_ZOO_SAVE_INVALID);
    assert(!medve_zoo_nvs_save(actors[1],&pet,&life,stamp) && write_calls==before);
    records[1]=second;
    records[1].size++;
    assert(!medve_zoo_nvs_save(actors[1],&pet,&life,stamp) && write_calls==before);
    records[1]=second;
    read_error=true;
    assert(!medve_zoo_nvs_save(actors[1],&pet,&life,stamp) && write_calls==before);
    read_error=false;
    commit_failure=true;
    assert(!medve_zoo_nvs_save(actors[1],&pet,&life,stamp));
    commit_failure=false;
    parts[1].encrypted=true;
    assert(medve_zoo_nvs_load_status(actors[0],&out,&read_life,&read_epoch)==MEDVE_ZOO_SAVE_UNAVAILABLE);
    puts("Zoo MGZ1/MGZ2/MGZ3: 12 isolated atomic keys; legacy adoption, CRC and owner checks passed");
    return 0;
}

