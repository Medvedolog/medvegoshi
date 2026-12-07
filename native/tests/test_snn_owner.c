/* Production native SNN birth/PSRAM ownership & original CAPB parity.
 * Executed on Linux in CI against authentic source-generated files.
 */
#include "snn_owner.h"
#include "brain_codec.h"
#include "snn_birth.h"
#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static int allocs,freed,fail_memory;
static void *fake_psram(size_t bytes,void *context)
{
    (void)context;
    if(fail_memory)return NULL;
    ++allocs;
    return malloc(bytes);
}
static void release_psram(void *value,void *context)
{
    (void)context;
    ++freed;
    free(value);
}
static uint8_t *read_all(const char *path,size_t *size)
{
    FILE *f=fopen(path,"rb");
    assert(f);
    assert(fseek(f,0,SEEK_END)==0);
    long n=ftell(f);
    assert(n>0 && n<1000000);
    assert(fseek(f,0,SEEK_SET)==0);
    uint8_t *data=malloc((size_t)n);
    assert(data);
    assert(fread(data,1,(size_t)n,f)==(size_t)n);
    assert(fclose(f)==0);
    *size=(size_t)n;
    return data;
}
static void write32(uint8_t *bytes,uint32_t number)
{
    bytes[0]=(uint8_t)number;
    bytes[1]=(uint8_t)(number>>8);
    bytes[2]=(uint8_t)(number>>16);
    bytes[3]=(uint8_t)(number>>24);
}
int main(int argc,char **argv)
{
    assert(argc==6);
    /* argv: birth seed=1, fresh CAPB, learned CAPB, other birth,
       second saved CAPB (independent pet) */
    size_t sz,initial_sz,learned_sz,other_sz,other_brain_sz;
    uint8_t *birth=read_all(argv[1],&sz);
    uint8_t *initial=read_all(argv[2],&initial_sz);
    uint8_t *learned=read_all(argv[3],&learned_sz);
    uint8_t *other=read_all(argv[4],&other_sz);
    uint8_t *other_brain=read_all(argv[5],&other_brain_sz);
    assert(initial_sz==MEDVE_BRAIN_WIRE_BYTES);
    assert(learned_sz==MEDVE_BRAIN_WIRE_BYTES);
    assert(other_brain_sz==MEDVE_BRAIN_WIRE_BYTES);
    medve_snn_birth_view_t birth_info;
    assert(medve_snn_birth_decode(birth,sz,&birth_info));
    assert(birth_info.seed==1);
    assert(birth_info.edges>0 && birth_info.edges<MEDVE_SNN_BIRTH_MAX_EDGES);
    assert(medve_snn_birth_expected_bytes(birth_info.edges)==sz);
    assert(medve_snn_owner_bytes_for_edges(birth_info.edges)>120000);
    assert(medve_snn_owner_bytes_for_edges(birth_info.edges)<300000);
    assert(!medve_snn_owner_bytes_for_edges(MEDVE_SNN_BIRTH_MAX_EDGES+1));

    /* Do not allocate anything when the birth metadata/CRC is wrong. */
    medve_snn_birth_view_t unchanged={.seed=0xEEDDCCBB};
    const int base=allocs;
    birth[sz-1]^=1;
    assert(!medve_snn_birth_decode(birth,sz,&unchanged));
    assert(unchanged.seed==0xEEDDCCBB);
    assert(!medve_snn_owner_create(birth,sz,fake_psram,release_psram,NULL));
    assert(allocs==base);
    birth[sz-1]^=1;
    assert(!medve_snn_birth_decode(birth,sz-1,&unchanged));
    assert(!medve_snn_owner_create(birth,sz-1,
                                   fake_psram,release_psram,NULL));
    assert(allocs==base);

    /* Valid CRC but invalid CSR column or row still fails closed. */
    size_t offset=MEDVE_SNN_BIRTH_HEADER_BYTES+
                  (MEDVE_SNN_N_IN*MEDVE_SNN_N_HID+
                   MEDVE_SNN_N_EXC*MEDVE_SNN_BIRTH_ACTIONS+
                   (MEDVE_SNN_N_HID+1))*2u;
    assert(offset+2<sz-4);
    uint8_t original_col[2]={birth[offset],birth[offset+1]};
    birth[offset]=0xFF;birth[offset+1]=0xFF;
    write32(birth+sz-4,medve_brain_crc32(birth,sz-4));
    assert(!medve_snn_birth_decode(birth,sz,&unchanged));
    assert(unchanged.seed==0xEEDDCCBB);
    memcpy(birth+offset,original_col,2);
    write32(birth+sz-4,medve_brain_crc32(birth,sz-4));
    assert(medve_snn_birth_decode(birth,sz,&birth_info));

    fail_memory=1;
    assert(!medve_snn_owner_create(birth,sz,fake_psram,release_psram,NULL));
    assert(allocs==base);
    fail_memory=0;

    medve_snn_owner_t *one=medve_snn_owner_create(
        birth,sz,fake_psram,release_psram,NULL);
    assert(one);
    medve_snn_owner_t *two=medve_snn_owner_create(
        other,other_sz,fake_psram,release_psram,NULL);
    assert(two && one!=two);
    assert(medve_snn_owner_seed(one)==1);
    assert(medve_snn_owner_seed(two)!=1);
    assert(medve_snn_owner_used_bytes(one)==
           medve_snn_owner_bytes_for_edges(birth_info.edges));
    medve_snn_cerebro_t *c=medve_snn_owner_cerebro(one);
    medve_snn_cerebro_t *c2=medve_snn_owner_cerebro(two);
    assert(c && c2 && c!=c2);
    assert(c->net->hh_edges==birth_info.edges);
    assert(c->net->hh_rows[MEDVE_SNN_N_HID]==birth_info.edges);
    assert(c->net->last_input[0]==-MEDVE_SNN_TRACE_WINDOW);
    assert(c->net->last_output[0]==-MEDVE_SNN_TRACE_WINDOW);
    assert(c->drives.values[MEDVE_DRIVE_HUNGER]==300);
    assert(c->learn->weight_ih_birth[0]==c->net->weights_ih[0]);
    assert(c->net->noise[10]==medve_snn_birth_i16(birth_info.noise+20));
    assert(c->clock->weights[8]==0);

    /* Pure native newborn snapshot matches original Python byte for byte. */
    uint8_t *output=malloc(MEDVE_BRAIN_WIRE_BYTES);
    assert(output);
    assert(medve_snn_owner_snapshot(one,1784000123,output,
                                    MEDVE_BRAIN_WIRE_BYTES)==
           MEDVE_BRAIN_WIRE_BYTES);
    assert(memcmp(initial,output,MEDVE_BRAIN_WIRE_BYTES)==0);
    assert(!medve_snn_owner_snapshot(one,1784000123,output,
                                     MEDVE_BRAIN_WIRE_BYTES-1));

    /* Wrong seed and truncated/CRC-bad CAPB may NOT touch the owner. */
    assert(!medve_snn_owner_restore(one,other_brain,other_brain_sz,true));
    assert(!medve_snn_owner_restore(one,learned,learned_sz-1,true));
    learned[learned_sz-5]^=0x40;
    assert(!medve_snn_owner_restore(one,learned,learned_sz,true));
    learned[learned_sz-5]^=0x40;
    assert(medve_snn_owner_snapshot(one,1784000123,output,
                                    MEDVE_BRAIN_WIRE_BYTES)==
           MEDVE_BRAIN_WIRE_BYTES);
    assert(memcmp(initial,output,MEDVE_BRAIN_WIRE_BYTES)==0);

    /* Real original brain.bin imports into the correct birth topology. */
    assert(!medve_snn_owner_restore(one,learned,learned_sz,false));
    assert(medve_snn_owner_restore(one,learned,learned_sz,true));
    assert(!medve_snn_owner_restore(one,learned,learned_sz,true));
    assert(c->age_seconds==43210);
    assert(c->executed_neural_ticks==2500);
    assert(c->drives.sleeping);
    assert(c->drives.affection_ever_60);
    assert(c->net->tick==0); /* source placa._ler builds NEW Rede */
    assert(medve_snn_owner_snapshot(one,1784000555,output,
                                    MEDVE_BRAIN_WIRE_BYTES)==
           MEDVE_BRAIN_WIRE_BYTES);
    assert(memcmp(learned,output,MEDVE_BRAIN_WIRE_BYTES)==0);
    /* Two independent pets cannot share learned matrices/snapshots. */
    assert(medve_snn_owner_snapshot(two,1784000999,output,
                                    MEDVE_BRAIN_WIRE_BYTES)==
           MEDVE_BRAIN_WIRE_BYTES);
    assert(memcmp(other_brain,output,MEDVE_BRAIN_WIRE_BYTES)==0);
    assert(c->net->weights_ih!=c2->net->weights_ih);
    assert(c->clock->weights!=c2->clock->weights);

    free(output);
    medve_snn_owner_destroy(one);
    medve_snn_owner_destroy(two);
    assert(allocs==base+2 && freed==2);
    free(birth);free(initial);free(learned);free(other);free(other_brain);
    puts("OK: 2 seed-exact SNN birth networks, bounded single-slab "
         "alloc/free, byte-exact CAPB restore/snapshot, CRC/seed/CSR "
         "fail-closed and independent pet brains");
    return 0;
}
