#include "board_sd_diag.h"
#include "diag_tone.h"
#include <esp_heap_caps.h>
#include "sdmmc_cmd.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

enum {OK, CREATE, ALLOC, HOST, SLOT, CARD, SIZE, READ, DEINIT};
static unsigned fail_at,calls,did_read,did_cleanup;
static void (*worker)(void *);
void *heap_caps_malloc(size_t n,unsigned flags)
{
    assert(n==512 && flags==(MALLOC_CAP_DMA|MALLOC_CAP_INTERNAL));
    ++calls;
    return fail_at==ALLOC?NULL:malloc(n);
}
void heap_caps_free(void *p) { free(p); }
void fake_diag_log(const char *tag,const char *fmt,...) { (void)tag;(void)fmt; }
const char *esp_err_to_name(esp_err_t err) { (void)err;return "failure"; }
esp_err_t fake_sd_host_init(void) { return fail_at==HOST?ESP_FAIL:ESP_OK; }
esp_err_t sdmmc_host_init_slot(int slot,const sdmmc_slot_config_t *s)
{
    assert(slot==1 && s->clk==38 && s->cmd==40 && s->d0==39 && s->d1==41 &&
           s->d2==48 && s->d3==47 && s->width==4 && s->cd==-1 && s->wp==-1);
    return fail_at==SLOT?ESP_FAIL:ESP_OK;
}
esp_err_t sdmmc_card_init(const sdmmc_host_t *h,sdmmc_card_t *c)
{
    assert(h->slot==1 && h->command_timeout_ms<=1000);
    c->csd.sector_size=fail_at==SIZE?1024:512;
    return fail_at==CARD?ESP_FAIL:ESP_OK;
}
esp_err_t sdmmc_read_sectors(sdmmc_card_t *c,void *b,size_t lba,size_t n)
{
    assert(c->csd.sector_size==512 && b && lba==0 && n==1);
    ++did_read;
    return fail_at==READ?ESP_FAIL:ESP_OK;
}
esp_err_t sdmmc_host_deinit(void) { ++did_cleanup;return fail_at==DEINIT?ESP_FAIL:ESP_OK; }
int xTaskCreate(void (*fn)(void *),const char *name,unsigned stack,void *ctx,
                unsigned priority,void *task)
{
    assert(name && stack>=4096 && !ctx && priority>0 && !task && !worker);
    if(fail_at==CREATE)return 0;
    worker=fn;return 1;
}
void vTaskDelete(void *p) { assert(!p); }
int main(void)
{
    assert(medve_sd_diag_state()==MEDVE_SD_IDLE && !calls && !worker);
    for(fail_at=OK;fail_at<=DEINIT;++fail_at) {
        const unsigned read_before=did_read, cleanup_before=did_cleanup;
        assert(medve_sd_diag_start()==(fail_at!=CREATE));
        if(fail_at!=CREATE) {
            assert(medve_sd_diag_state()==MEDVE_SD_BUSY && worker && !medve_sd_diag_start());
            worker(NULL);worker=NULL;
        }
        assert(medve_sd_diag_state()==(fail_at==OK?MEDVE_SD_READ_OK:MEDVE_SD_NO_DATA));
        assert(did_read==read_before+(fail_at==OK||fail_at>=READ));
        assert(did_cleanup==cleanup_before+(fail_at==OK||fail_at>=SLOT));
    }
    assert(MEDVE_DIAG_TONE_FRAMES==12800);
    assert(!medve_diag_tone(0) && !medve_diag_tone(12799) && !medve_diag_tone(12800));
    unsigned up=0;
    int16_t prev=0;
    for(unsigned n=0;n<MEDVE_DIAG_TONE_FRAMES;++n) {
        int16_t sample=medve_diag_tone(n);
        assert(sample>=-2700 && sample<=2700);
        if(n>=160 && n<12439)assert(sample==medve_diag_tone(n+200));
        if(sample>0 && prev<=0)++up;
        prev=sample;
    }
    assert(up==704);
    puts("Board diagnostics: 880 Hz / 800 ms, bounded PCM; SD LBA0 read-only and 8 failure paths");
    return 0;
}
