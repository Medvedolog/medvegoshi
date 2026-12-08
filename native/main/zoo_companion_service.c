#include "zoo_companion_service.h"
#include "sdkconfig.h"

#if CONFIG_MEDVE_NATIVE_ZOO_COMPANION
#include "brain_store.h"
#include "esp_heap_caps.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "native_storage.h"
#include "snn_psram.h"
#include "snn_zoo_karamelka_birth.inc"
#include <errno.h>
#include <sys/stat.h>

#define BRAIN_ROOT "/data/zoo-brains-native-v1"
enum { START, STOP, STEP, EVENT };
typedef struct {
    unsigned kind;
    uint32_t generation;
    int64_t time;
    int16_t local_minute;
    bool weekend, night;
    medve_reward_event_t event;
} command_t;
typedef struct { uint32_t generation; medve_zoo_companion_result_t result; } publication_t;
static QueueHandle_t input, output;
static bool selected, stop_pending;
static uint32_t generation;
static int64_t submitted;

/* These buffers and brains are accessed only in the worker. */
static medve_snn_owner_t *owner;
static medve_companion_t state;
static uint8_t *buffers;
static bool may_write;
static int64_t last_save;
static unsigned owned_generation;

static int64_t ms(void) { return esp_timer_get_time()/1000; }
static uint8_t bits(void *unused,unsigned n)
{
    (void)unused;
    return (uint8_t)(esp_random()&((1u<<n)-1));
}
static int16_t noise(void *unused,int32_t amplitude)
{
    (void)unused;
    const uint32_t span=(uint32_t)(2*amplitude+1), threshold=(0u-span)%span;
    uint32_t n;
    do n=esp_random(); while(n<threshold);
    return (int16_t)((int32_t)(n%span)-amplitude);
}
static bool directory(const char *p)
{
    struct stat s;
    if (mkdir(p,0700)==0) return true;
    return errno==EEXIST && !stat(p,&s) && S_ISDIR(s.st_mode);
}
static void release_owner(void)
{
    medve_snn_owner_destroy(owner);
    owner=NULL;
    heap_caps_free(buffers);
    buffers=NULL;
    may_write=false;
}
static bool open_owner(int64_t now)
{
    if (!medve_storage_fresh_layout_valid() || !medve_storage_is_mounted()) return false;
    owner=medve_native_snn_psram_create(medve_snn_zoo_karamelka_birth,sizeof medve_snn_zoo_karamelka_birth);
    if (!owner) return false;
    buffers=heap_caps_malloc(2*MEDVE_BRAIN_WIRE_BYTES,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if (!buffers || !directory(BRAIN_ROOT) || !directory(BRAIN_ROOT "/cachorro")) return false;
    const medve_brain_load_result_t mode=medve_brain_store_load(
        BRAIN_ROOT,MEDVE_BRAIN_KARAMELKA,buffers,MEDVE_BRAIN_WIRE_BYTES,
        buffers+MEDVE_BRAIN_WIRE_BYTES,MEDVE_BRAIN_WIRE_BYTES);
    if (mode==MEDVE_BRAIN_LOAD_PRIMARY || mode==MEDVE_BRAIN_LOAD_BACKUP) {
        /* Directory is dedicated to this exact bundled Native seed/topology.
         * No external MicroPython brain can be selected here. */
        if (!medve_snn_owner_restore(owner,buffers,MEDVE_BRAIN_WIRE_BYTES,true)) return false;
    } else if (mode!=MEDVE_BRAIN_LOAD_EMPTY) return false;
    may_write=mode!=MEDVE_BRAIN_LOAD_BACKUP;
    last_save=now;
    return medve_companion_init(&state,medve_snn_owner_cerebro(owner),now);
}
static bool save_owner(void)
{
    if (!may_write || !medve_storage_fresh_layout_valid() || !medve_storage_is_mounted()) return false;
    const size_t n=medve_snn_owner_snapshot(owner,0,buffers,MEDVE_BRAIN_WIRE_BYTES);
    return n && medve_brain_store_save(BRAIN_ROOT,MEDVE_BRAIN_KARAMELKA,buffers,n,
                             buffers+MEDVE_BRAIN_WIRE_BYTES,MEDVE_BRAIN_WIRE_BYTES);
}
static void publish(const command_t *cmd, bool ok, bool warned,medve_companion_cue_t cue)
{
    const publication_t p={.generation=cmd->generation,
        .result={.cue=cue,.timestamp=cmd->time,.ok=ok,.checkpoint_warning=warned}};
    xQueueOverwrite(output,&p);
}
static bool learned_since_save;
static bool save_warning;
static void worker(void *arg)
{
    (void)arg;
    const medve_snn_random_t rng={.get_bits=bits,.get_noise=noise};
    command_t cmd;
    for (;;) {
        if (xQueueReceive(input,&cmd,portMAX_DELAY)!=pdTRUE) continue;
        if (cmd.kind==START) {
            /* Queue orders STOP before NEXT START. Don't replace a live owner. */
            if (owner || !open_owner(cmd.time)) {
                if (!owned_generation) release_owner();
                publish(&cmd,false,true,(medve_companion_cue_t){0});
            } else {
                owned_generation=cmd.generation;
                learned_since_save=false;
                save_warning=!may_write;
                publish(&cmd,true,save_warning,(medve_companion_cue_t){0});
            }
            continue;
        }
        if (!owner || cmd.generation!=owned_generation) continue;
        if (cmd.kind==STOP) {
            const bool ok=!learned_since_save || save_owner();
            release_owner();
            owned_generation=0;
            publish(&cmd,ok,!ok,(medve_companion_cue_t){0});
        } else if (cmd.kind==EVENT) {
            if (medve_companion_event(&state,cmd.event,cmd.time)) learned_since_save=true;
        } else if (cmd.kind==STEP) {
            /* Don't act out a backlog left after flash or a stalled display. */
            if (ms()-cmd.time>1800 || cmd.time<state.last_touch || cmd.time<state.last_event) continue;
            medve_companion_cue_t cue;
            if (!medve_companion_step(&state,cmd.time,cmd.local_minute,cmd.weekend,cmd.night,&rng,&cue)) {
                publish(&cmd,false,true,(medve_companion_cue_t){0});
                release_owner();
                owned_generation=0;
                continue;
            }
            learned_since_save=true;
            if ((cue.started && cue.motion==MEDVE_COMP_SLEEP && cmd.time-last_save>=60000) ||
                cmd.time-last_save>=600000) {
                last_save=cmd.time;
                save_warning=!save_owner();
                if (!save_warning) learned_since_save=false;
            }
            publish(&cmd,true,save_warning,cue);
        }
    }
}

bool medve_zoo_companion_available(void)
{
    return medve_storage_is_mounted();
}
static bool ensure_task(void)
{
    if (input) return true;
    input=xQueueCreate(12,sizeof(command_t));
    output=xQueueCreate(1,sizeof(publication_t));
    if (input && output && xTaskCreate(worker,"zoo_comp",6144,NULL,2,NULL)==pdPASS) return true;
    if (input) vQueueDelete(input);
    if (output) vQueueDelete(output);
    input=NULL; output=NULL;
    return false;
}
static bool send(unsigned kind,int64_t time,int minute,bool weekend,bool night,medve_reward_event_t event)
{
    const command_t cmd={.kind=kind,.generation=generation,.time=time,.local_minute=(int16_t)minute,
        .weekend=weekend,.night=night,.event=event};
    return input && xQueueSend(input,&cmd,0)==pdTRUE;
}
void medve_zoo_companion_idle(void)
{
    if (stop_pending && send(STOP,ms(),-1,false,false,0)) stop_pending=false;
}
bool medve_zoo_companion_start(void)
{
    medve_zoo_companion_idle();
    if (selected || stop_pending || !medve_zoo_companion_available() || !ensure_task()) return false;
    if (++generation==0) ++generation;
    submitted=ms()/1000;
    selected=send(START,ms(),-1,false,false,0);
    return selected;
}
void medve_zoo_companion_stop(void)
{
    if (selected) {
        selected=false;
        stop_pending=true;
        medve_zoo_companion_idle();
    }
}
bool medve_zoo_companion_active(void) { return selected; }
bool medve_zoo_companion_event(medve_reward_event_t event,int64_t now)
{ return selected && send(EVENT,now,-1,false,false,event); }
void medve_zoo_companion_tick(int64_t now,int minute,bool weekend,bool night)
{
    medve_zoo_companion_idle();
    if (minute < 0 || minute >= 1440) { minute=-1; weekend=false; }
    if (selected && now/1000>submitted && send(STEP,now/1000*1000,minute,weekend,night,0))
        submitted=now/1000;
}
bool medve_zoo_companion_take(medve_zoo_companion_result_t *out)
{
    publication_t p;
    if (!out || !output || xQueueReceive(output,&p,0)!=pdTRUE || p.generation!=generation)
        return false;
    if (!selected) return false;
    *out=p.result;
    if (!p.result.ok) medve_zoo_companion_stop();
    return true;
}
#else
bool medve_zoo_companion_available(void) { return false; }
bool medve_zoo_companion_start(void) { return false; }
void medve_zoo_companion_stop(void) {}
void medve_zoo_companion_idle(void) {}
bool medve_zoo_companion_active(void) { return false; }
bool medve_zoo_companion_event(medve_reward_event_t event,int64_t now) { (void)event;(void)now;return false; }
void medve_zoo_companion_tick(int64_t now,int minute,bool weekend,bool night) { (void)now;(void)minute;(void)weekend;(void)night; }
bool medve_zoo_companion_take(medve_zoo_companion_result_t *out) { (void)out;return false; }
#endif
