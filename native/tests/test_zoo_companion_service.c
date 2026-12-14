/* Synchronous stand-in for FreeRTOS: production worker consumes real
 * commands and runs the original brain and on-disk CAPB store. */
#include <assert.h>
#include <setjmp.h>
#include <stdlib.h>
#include "../main/zoo_companion_service.c"

struct fake_queue { unsigned max, count, size; unsigned char rows[]; };
static jmp_buf drained;
static void (*task_fn)(void *);
static int64_t now_ms=1000;
static bool mounted=true,fail_next_layout;
int64_t esp_timer_get_time(void) { return now_ms*1000; }
uint32_t esp_random(void)
{
    static uint32_t x=UINT32_C(0xb6239382);
    x^=x<<13;x^=x>>17;x^=x<<5;return x;
}
bool medve_storage_fresh_layout_valid(void)
{
    if(fail_next_layout) { fail_next_layout=false;return false; }
    return mounted;
}
bool medve_storage_is_mounted(void) { return mounted; }
void *heap_caps_malloc(size_t n,unsigned flags)
{
    assert(flags==(MALLOC_CAP_8BIT|MALLOC_CAP_SPIRAM));
    return malloc(n);
}
void heap_caps_free(void *p) { free(p); }
static void *new_mem(size_t n,void *ctx) { (void)ctx;return malloc(n); }
static void free_mem(void *p,void *ctx) { (void)ctx;free(p); }
medve_snn_owner_t *medve_native_snn_psram_create(const uint8_t *birth,size_t n)
{ return medve_snn_owner_create(birth,n,new_mem,free_mem,NULL); }
int xTaskCreate(void (*fn)(void *),const char *name,unsigned stack,void *arg,
                unsigned priority,void *handle)
{
    (void)name;(void)stack;(void)arg;(void)priority;(void)handle;
    assert(!task_fn);task_fn=fn;return pdPASS;
}
QueueHandle_t xQueueCreate(unsigned max,unsigned size)
{
    QueueHandle_t q=calloc(1,sizeof *q+max*size);
    assert(q);q->max=max;q->size=size;return q;
}
int xQueueSend(QueueHandle_t q,const void *x,unsigned delay)
{
    assert(!delay);
    if (q->count>=q->max) return 0;
    memcpy(q->rows+q->count++*q->size,x,q->size);return pdTRUE;
}
int xQueueReceive(QueueHandle_t q,void *x,unsigned delay)
{
    if (!q->count) {
        if (delay==portMAX_DELAY) longjmp(drained,1);
        return 0;
    }
    memcpy(x,q->rows,q->size);
    memmove(q->rows,q->rows+q->size,--q->count*q->size);return pdTRUE;
}
int xQueueOverwrite(QueueHandle_t q,const void *x)
{
    assert(q->max==1);
    q->count=0;return xQueueSend(q,x,0);
}
void vQueueDelete(QueueHandle_t q) { free(q); }
static void pump(void)
{
    assert(task_fn);
    if (!setjmp(drained)) task_fn(NULL);
}
static uint8_t filebuf[MEDVE_BRAIN_WIRE_BYTES],scratch[MEDVE_BRAIN_WIRE_BYTES];
static bool saved(medve_brain_pet_t pet,uint32_t seed)
{
    if (medve_brain_store_load(BRAIN_ROOT,pet,filebuf,sizeof filebuf,scratch,sizeof scratch)
            !=MEDVE_BRAIN_LOAD_PRIMARY) return false;
    medve_brain_view_t v;
    return medve_brain_decode(filebuf,sizeof filebuf,&v) && v.header.seed==seed;
}
int main(void)
{
    medve_zoo_companion_result_t result;
    assert(!medve_zoo_companion_start("../cachorro"));
    assert(!medve_zoo_companion_start("pip"));
    assert(!medve_zoo_companion_start("ryska"));
    mounted=false;
    assert(!medve_zoo_companion_start("cachorro") && !task_fn);
    mounted=true;
    assert(medve_zoo_companion_start("cachorro"));
    pump();
    assert(medve_zoo_companion_take(&result)&&result.ok&&owner&&!result.diagnostics_valid);
    const uint32_t dog_generation=generation;
    /* Fill the FIFO; a pending STOP must block selecting another brain. */
    for (unsigned i=0;i<12;++i)
        assert(medve_zoo_companion_event(MEDVE_EVENT_CARINHO,++now_ms));
    medve_zoo_companion_stop();
    assert(stop_pending && !medve_zoo_companion_start("fennec"));
    pump();
    assert(!medve_zoo_companion_active() && owned_pet==MEDVE_BRAIN_KARAMELKA);
    now_ms=2000;
    assert(medve_zoo_companion_start("fennec"));
    pump();
    assert(owned_pet==MEDVE_BRAIN_FENNEC && owned_generation==generation);
    assert(medve_zoo_companion_take(&result)&&result.ok);
    assert(saved(MEDVE_BRAIN_KARAMELKA,53129u));
    const command_t stale={.kind=EVENT,.generation=dog_generation,.pet=MEDVE_BRAIN_KARAMELKA,
        .time=2400,.event=MEDVE_EVENT_CARINHO};
    command_t forged=stale;
    forged.generation=generation;
    assert(xQueueSend(input,&stale,0) && xQueueSend(input,&forged,0));
    pump();
    assert(!learned_since_save && state.last_event<2400);
    publish(&forged,true,false,(medve_companion_cue_t){.started=true});
    assert(!medve_zoo_companion_take(&result));
    const int64_t last_touch=state.last_touch;
    const unsigned recent_touches=state.touch_count;
    assert(medve_zoo_companion_carry(2401));
    pump();
    assert(state.touch_type==2 && state.touch_region==0 && state.last_event==2401);
    assert(state.last_touch==last_touch && state.touch_count==recent_touches && !learned_since_save);
    assert(medve_zoo_companion_event(MEDVE_EVENT_COMIDA,2500));
    now_ms=3000;
    medve_zoo_companion_tick(now_ms,-1,false,false);
    pump();
    assert(medve_zoo_companion_take(&result)&&result.ok&&result.diagnostics_valid);
    assert(result.cue.label_ru && result.cue.action==state.brain->actions.current);
    assert(result.local_minute==-1 && result.timestamp==now_ms);
    assert(result.brain_sleeping==state.brain->drives.sleeping);
    assert(!memcmp(result.drives,state.brain->drives.values,sizeof result.drives));
    now_ms=4000;
    medve_zoo_companion_tick(now_ms,375,true,false);pump();
    assert(medve_zoo_companion_take(&result)&&result.diagnostics_valid&&result.local_minute==375);
    medve_zoo_companion_stop();pump();
    assert(!owner && saved(MEDVE_BRAIN_FENNEC,53135u));
    assert(medve_zoo_companion_start("cachorro"));pump();
    assert(medve_zoo_companion_take(&result)&&result.ok);
    assert(owner && medve_snn_owner_seed(owner)==53129u);
    medve_zoo_companion_stop();pump();
    assert(!owner);
    /* The departing actor's terminal failure survives starting another
     * brain and consuming its cue. Neither an empty STOP nor B clears A. */
    now_ms=4000;
    assert(medve_zoo_companion_start("cachorro"));pump();
    assert(medve_zoo_companion_take(&result)&&result.ok);
    assert(medve_zoo_companion_event(MEDVE_EVENT_COMIDA,4500));pump();
    fail_next_layout=true;
    medve_zoo_companion_stop();
    now_ms=5000;
    assert(medve_zoo_companion_start("fennec"));pump();
    assert(medve_zoo_companion_take(&result)&&result.ok);
    assert(medve_zoo_companion_save_fault("cachorro")&&!medve_zoo_companion_save_fault("fennec"));
    assert(saved(MEDVE_BRAIN_KARAMELKA,53129u));
    medve_zoo_companion_stop();pump();
    assert(medve_zoo_companion_start("cachorro"));pump();
    medve_zoo_companion_stop();pump();
    assert(medve_zoo_companion_save_fault("cachorro"));
    now_ms=6000;assert(medve_zoo_companion_start("cachorro"));pump();
    assert(medve_zoo_companion_event(MEDVE_EVENT_CARINHO,6200));pump();
    medve_zoo_companion_stop();pump();
    assert(!medve_zoo_companion_save_fault("cachorro"));
    vQueueDelete(input);vQueueDelete(output);
    puts("Zoo production worker: full queue, stop-before-start, stale event/cue rejection, isolated saves");
    return 0;
}
