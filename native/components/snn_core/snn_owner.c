/* Production pure-C complete Companion neural state owner.
 * One contiguous allocation (PSRAM on ESP32-S3), 8-byte aligned slices.
 * SOURCE birth blueprint supplies the actual seed-derived CSR, noise,
 * and unlearned weights. CAPB learned state can be applied only after
 * validated blueprint reconstruction with matching seed.
 */
#include "snn_owner.h"
#include <limits.h>
#include <string.h>

enum {
    NN_IN=MEDVE_SNN_N_IN, NN_HID=MEDVE_SNN_N_HID,
    NN_EXC=MEDVE_SNN_N_EXC, NN_OUT=MEDVE_SNN_ACTIONS,
    NN_CLOCK=MEDVE_SNN_CLOCK_BINS*MEDVE_SNN_ACTIONS,
    NN_IH=MEDVE_SNN_N_IN*MEDVE_SNN_N_HID,
    NN_HO=MEDVE_SNN_N_EXC*MEDVE_SNN_ACTIONS,
    NN_ELIG=MEDVE_SNN_N_EXC*MEDVE_SNN_ACTIONS,
    NN_MARKS=MEDVE_SNN_ACTIONS*MEDVE_SNN_N_EXC
};
struct medve_snn_owner {
    uint32_t seed;
    size_t bytes;
    bool restored;
    medve_snn_free_fn release;
    void *user;
    medve_snn_runtime_t net;
    medve_snn_learning_t learn;
    medve_snn_clock_t clock;
    medve_snn_encoder_t encoder;
    medve_snn_cerebro_t cerebro;
};

static size_t align8(size_t bytes)
{
    return (bytes+7u)&~(size_t)7u;
}
static size_t layout(medve_snn_owner_t *o,size_t edges)
{
    uint8_t *base=(uint8_t *)o;
    size_t off=align8(sizeof(medve_snn_owner_t));
#define TAKE(field,type,amount) do { \
    if(o) o->field=(type *)(base+off); \
    off+=align8(sizeof(type)*(amount)); \
}while(0)
    TAKE(net.weights_ih,int16_t,NN_IH);
    TAKE(net.weights_ho,int16_t,NN_HO);
    TAKE(net.hh_rows,uint16_t,NN_HID+1);
    TAKE(net.hh_cols,uint16_t,edges);
    TAKE(net.hh_weights,int16_t,edges);
    TAKE(net.voltage_h,int32_t,NN_HID);
    TAKE(net.voltage_o,int32_t,NN_OUT);
    TAKE(net.refractory_h,uint8_t,NN_HID);
    TAKE(net.refractory_o,uint8_t,NN_OUT);
    TAKE(net.threshold_h,int32_t,NN_HID);
    TAKE(net.count_h,uint16_t,NN_HID);
    TAKE(net.count_o,uint16_t,NN_OUT);
    TAKE(net.last_input,int32_t,NN_IN);
    TAKE(net.last_hidden,int32_t,NN_HID);
    TAKE(net.last_output,int32_t,NN_OUT);
    TAKE(net.direct,int16_t,NN_OUT);
    TAKE(net.noise,int16_t,1024);
    TAKE(net.current_h,int32_t,NN_HID);
    TAKE(net.current_o,int32_t,NN_OUT);
    TAKE(net.spikes_h,uint16_t,NN_HID);
    TAKE(net.spikes_o,uint16_t,NN_OUT);
    TAKE(net.prior_output_mask,uint8_t,NN_OUT);
    TAKE(learn.weight_ih_birth,int16_t,NN_IH);
    TAKE(learn.weight_ho_birth,int16_t,NN_HO);
    TAKE(learn.target_sum_h,int32_t,NN_HID);
    TAKE(learn.output_floor,int16_t,NN_OUT);
    TAKE(learn.eligibility,int32_t,NN_ELIG);
    TAKE(learn.active_columns,uint8_t,NN_OUT);
    TAKE(learn.marked_h,uint8_t,NN_MARKS);
    TAKE(learn.marked_actions,uint8_t,NN_OUT);
    TAKE(clock.weights,int16_t,NN_CLOCK);
#undef TAKE
    return off;
}
size_t medve_snn_owner_bytes_for_edges(size_t edges)
{
    return edges<=MEDVE_SNN_BIRTH_MAX_EDGES?layout(NULL,edges):0;
}
static void copy_i16(int16_t *out,const uint8_t *wire,size_t count)
{
    for(size_t i=0;i<count;++i)
        out[i]=medve_snn_birth_i16(wire+i*2u);
}
static void copy_u16(uint16_t *out,const uint8_t *wire,size_t count)
{
    for(size_t i=0;i<count;++i)
        out[i]=medve_snn_birth_u16(wire+i*2u);
}
static uint32_t read32(const uint8_t *src)
{
    return (uint32_t)src[0]|((uint32_t)src[1]<<8)|
           ((uint32_t)src[2]<<16)|((uint32_t)src[3]<<24);
}
static int32_t signed32(const uint8_t *src)
{
    uint32_t n=read32(src);
    return n<=INT32_MAX?(int32_t)n:
           (int32_t)((int64_t)n-INT64_C(4294967296));
}
static void copy_i32(int32_t *out,const uint8_t *wire,size_t count)
{
    for(size_t i=0;i<count;++i)out[i]=signed32(wire+i*4u);
}
static void copy_u32(uint32_t *out,const uint8_t *wire,size_t count)
{
    for(size_t i=0;i<count;++i)out[i]=read32(wire+i*4u);
}
static bool born(medve_snn_owner_t *o,
                 const medve_snn_birth_view_t *birth)
{
    medve_snn_runtime_t *r=&o->net;
    medve_snn_learning_t *l=&o->learn;
    r->outputs=NN_OUT;
    r->hh_edges=birth->edges;
    copy_i16(r->weights_ih,birth->birth_ih,NN_IH);
    copy_i16(r->weights_ho,birth->birth_ho,NN_HO);
    copy_u16((uint16_t *)r->hh_rows,birth->csr_rows,NN_HID+1);
    copy_u16((uint16_t *)r->hh_cols,birth->csr_cols,birth->edges);
    copy_i16((int16_t *)r->hh_weights,birth->csr_weights,birth->edges);
    copy_i16(r->noise,birth->noise,1024);

    for(size_t h=0;h<NN_HID;++h){
        r->threshold_h[h]=1000;
        r->last_hidden[h]=-MEDVE_SNN_TRACE_WINDOW;
    }
    for(size_t i=0;i<NN_IN;++i)
        r->last_input[i]=-MEDVE_SNN_TRACE_WINDOW;
    for(size_t a=0;a<NN_OUT;++a)
        r->last_output[a]=-MEDVE_SNN_TRACE_WINDOW;

    copy_i16((int16_t *)l->weight_ih_birth,birth->birth_ih,NN_IH);
    copy_i16((int16_t *)l->weight_ho_birth,birth->birth_ho,NN_HO);
    for(size_t h=0;h<NN_HID;++h){
        int32_t sum=0;
        for(size_t i=0;i<NN_IN;++i)
            sum+=(int32_t)r->weights_ih[i*NN_HID+h];
        ((int32_t *)l->target_sum_h)[h]=sum;
    }
    /* Original Python Aprendizado pisos: SOCIAL(5), FISIO(1). */
    for(size_t a=0;a<NN_OUT;++a){
        medve_snn_action_info_t info;
        if(!medve_snn_action_info(a,&info))return false;
        ((int16_t *)l->output_floor)[a]=
            (info.category==1 || info.category==5)?5:0;
    }
    l->net=r;
    medve_snn_encoder_init(&o->encoder);
    if(!medve_snn_clock_init(&o->clock,NN_OUT,o->clock.weights) ||
       !medve_snn_runtime_validate(r) ||
       !medve_snn_learning_valid(l) ||
       !medve_snn_cerebro_init(&o->cerebro,r,l,&o->encoder,&o->clock))
        return false;
    return true;
}
medve_snn_owner_t *medve_snn_owner_create(
    const uint8_t *birth_blueprint,size_t birth_bytes,
    medve_snn_alloc_fn allocate,medve_snn_free_fn release,void *user)
{
    medve_snn_birth_view_t birth;
    if(!allocate||!release||
       !medve_snn_birth_decode(birth_blueprint,birth_bytes,&birth))
        return NULL;
    const size_t size=medve_snn_owner_bytes_for_edges(birth.edges);
    /* Hard ceiling prevents corrupted blueprints from overcommitting
       PSRAM even when a caller swaps in a different model version. */
    if(size==0||size>1024u*1024u)return NULL;
    medve_snn_owner_t *o=allocate(size,user);
    if(!o)return NULL;
    memset(o,0,size);
    o->seed=birth.seed;
    o->bytes=size;
    o->release=release;
    o->user=user;
    if(layout(o,birth.edges)!=size||!born(o,&birth)){
        release(o,user);
        return NULL;
    }
    return o;
}
void medve_snn_owner_destroy(medve_snn_owner_t *o)
{
    if(!o)return;
    const medve_snn_free_fn release=o->release;
    void *user=o->user;
    /* No further touching the pointer after the allocator release. */
    if(release)release(o,user);
}
uint32_t medve_snn_owner_seed(const medve_snn_owner_t *o)
{
    return o?o->seed:0;
}
size_t medve_snn_owner_used_bytes(const medve_snn_owner_t *o)
{
    return o?o->bytes:0;
}
medve_snn_cerebro_t *medve_snn_owner_cerebro(medve_snn_owner_t *o)
{
    return o?&o->cerebro:NULL;
}
bool medve_snn_owner_restore(medve_snn_owner_t *o,
                             const uint8_t *saved,size_t length,
                             bool same_birth_topology_verified)
{
    medve_brain_view_t v;
    if(!same_birth_topology_verified||
       !o||o->restored||o->net.tick!=0||
       o->cerebro.age_seconds!=0 ||
       o->cerebro.executed_neural_ticks!=0 ||
       !medve_brain_decode(saved,length,&v) ||
       v.header.seed!=o->seed)return false;

    copy_i16(o->net.weights_ih,v.blocks[MEDVE_BRAIN_IH],NN_IH);
    copy_i16(o->net.weights_ho,v.blocks[MEDVE_BRAIN_HO],NN_HO);
    copy_i32(o->net.threshold_h,v.blocks[MEDVE_BRAIN_THRESHOLDS],NN_HID);
    copy_i16(o->clock.weights,v.blocks[MEDVE_BRAIN_CLOCK],NN_CLOCK);
    copy_i16(o->cerebro.drives.values,v.blocks[MEDVE_BRAIN_DRIVES],7);
    copy_u16(o->cerebro.rewards.recent,v.blocks[MEDVE_BRAIN_REWARD],NN_OUT);
    copy_u32(o->cerebro.today,v.blocks[MEDVE_BRAIN_TODAY],NN_OUT);
    copy_u32(o->cerebro.yesterday,v.blocks[MEDVE_BRAIN_YESTERDAY],NN_OUT);

    /* Exactly the fields restored in companion/placa.py::_ler().
       Original Python keeps a new Rede.t=0, while separately
       restoring ticks_rodados (decision ticks) from the CAPB header. */
    o->cerebro.age_seconds=v.header.age_seconds;
    o->cerebro.executed_neural_ticks=v.header.ticks;
    o->cerebro.drives.sleeping=v.header.sleeping;
    o->cerebro.drives.affection_ever_60=v.header.affection_ever_60;
    o->restored=true;
    return true;
}
static void write16(uint8_t *dst,uint16_t number)
{
    dst[0]=(uint8_t)number;
    dst[1]=(uint8_t)(number>>8);
}
static void write32(uint8_t *dst,uint32_t number)
{
    dst[0]=(uint8_t)number;
    dst[1]=(uint8_t)(number>>8);
    dst[2]=(uint8_t)(number>>16);
    dst[3]=(uint8_t)(number>>24);
}
static uint8_t *write_i16(uint8_t *dst,const int16_t *source,size_t count)
{
    for(size_t i=0;i<count;++i)write16(dst+i*2u,(uint16_t)source[i]);
    return dst+count*2u;
}
static uint8_t *write_u16(uint8_t *dst,const uint16_t *source,size_t count)
{
    for(size_t i=0;i<count;++i)write16(dst+i*2u,source[i]);
    return dst+count*2u;
}
static uint8_t *write_i32(uint8_t *dst,const int32_t *source,size_t count)
{
    for(size_t i=0;i<count;++i)write32(dst+i*4u,(uint32_t)source[i]);
    return dst+count*4u;
}
static uint8_t *write_u32(uint8_t *dst,const uint32_t *source,size_t count)
{
    for(size_t i=0;i<count;++i)write32(dst+i*4u,source[i]);
    return dst+count*4u;
}
size_t medve_snn_owner_snapshot(const medve_snn_owner_t *o,
                                 uint32_t saved_second,
                                 uint8_t *dest,size_t cap)
{
    if(!o||!dest||cap<MEDVE_BRAIN_WIRE_BYTES)return 0;
    memcpy(dest,"CAPB",4);
    write16(dest+4,1);
    write32(dest+6,o->seed);
    write32(dest+10,o->cerebro.age_seconds);
    write32(dest+14,saved_second);
    write32(dest+18,o->cerebro.executed_neural_ticks);
    dest[22]=o->cerebro.drives.sleeping?1:0;
    dest[23]=o->cerebro.drives.affection_ever_60?1:0;
    uint8_t *p=dest+MEDVE_BRAIN_HEADER_BYTES;
#define WRITE_SECTION(width,count,fn,field) do { \
    write32(p,(uint32_t)((width)*(count))); p+=4; \
    p=fn(p,field,count); \
}while(0)
    WRITE_SECTION(2,NN_IH,write_i16,o->net.weights_ih);
    WRITE_SECTION(2,NN_HO,write_i16,o->net.weights_ho);
    WRITE_SECTION(4,NN_HID,write_i32,o->net.threshold_h);
    WRITE_SECTION(2,NN_CLOCK,write_i16,o->clock.weights);
    WRITE_SECTION(2,7,write_i16,o->cerebro.drives.values);
    WRITE_SECTION(2,NN_OUT,write_u16,o->cerebro.rewards.recent);
    WRITE_SECTION(4,NN_OUT,write_u32,o->cerebro.today);
    WRITE_SECTION(4,NN_OUT,write_u32,o->cerebro.yesterday);
#undef WRITE_SECTION
    const size_t used=(size_t)(p-dest);
    if(used+4u!=MEDVE_BRAIN_WIRE_BYTES)return 0;
    write32(p,medve_brain_crc32(dest,used));
    medve_brain_view_t check;
    return medve_brain_decode(dest,used+4u,&check)?used+4u:0;
}
