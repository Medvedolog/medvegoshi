/* Translation of companion/drives.py; source calibrations from config.py.
 * All internal values use signed x10 units, mood can be negative.
 */
#include "snn_drives.h"
#include <limits.h>
#include <string.h>

enum {
    AFFECTION_FLOOR=500, AFFECTION_MATURE=600,
    HUNGER_PER_MIN=10, ENERGY_AWAKE=-5, ENERGY_ASLEEP=30,
    MOOD_RETURN=10, BOREDOM_PER_MIN=10, AFFECTION_PER_10_MIN=-2,
    CURIOSITY_PER_MIN=-10, STRESS_PER_MIN=-20,
    WEATHER_PULL=5, COLD_TEMPERATURE=15, COLD_ENERGY=-3,
    AFFECTION_POSITIVE=2,
};
static const int16_t defaults[MEDVE_SNN_DRIVE_COUNT]={
    300,800,0,200,300,500,0};
static const int16_t lower[MEDVE_SNN_DRIVE_COUNT]={
    0,0,-1000,0,0,0,0};
static const int16_t upper[MEDVE_SNN_DRIVE_COUNT]={
    1000,1000,1000,1000,1000,1000,1000};
static int64_t floor_div(int64_t num,int64_t den)
{
    const int64_t q=num/den,rem=num%den;
    return q-(rem!=0 && ((num<0)!=(den<0)));
}
void medve_snn_drives_init(medve_snn_drives_t *d)
{
    if(!d)return;
    memset(d,0,sizeof(*d));
    memcpy(d->values,defaults,sizeof(defaults));
}
bool medve_snn_drives_add(medve_snn_drives_t *d,
                          medve_snn_drive_id_t drive,int32_t amount)
{
    if(!d||(int)drive<0||(int)drive>=MEDVE_SNN_DRIVE_COUNT)return false;
    int64_t next=(int64_t)d->values[drive]+amount;
    if(next<lower[drive])next=lower[drive];
    if(next>upper[drive])next=upper[drive];
    d->values[drive]=(int16_t)next;
    if(drive==MEDVE_DRIVE_AFFECTION){
        if(next>AFFECTION_MATURE)d->affection_ever_60=true;
        if(d->affection_ever_60 && next<AFFECTION_FLOOR)
            d->values[drive]=AFFECTION_FLOOR;
    }
    return true;
}
void medve_snn_drives_set_weather(medve_snn_drives_t *d,
                                  int32_t weather,
                                  bool has_temp,int32_t temperature)
{
    if(!d)return;
    memset(d->climate,0,sizeof(d->climate));
    if(weather<0||weather>3)return;
    static const int32_t target[4]={200,-100,-350,-500};
    static const int32_t energy[4]={0,0,-3,-3};
    static const int32_t curiosity[4]={10,0,0,0};
    d->climate[0]=target[weather];
    d->climate[1]=WEATHER_PULL;
    d->climate[2]=energy[weather]+
                  ((has_temp && temperature<COLD_TEMPERATURE)?COLD_ENERGY:0);
    d->climate[3]=curiosity[weather];
}
bool medve_snn_drives_minute(medve_snn_drives_t *d)
{
    if(!d||d->minutes==UINT32_MAX)return false;
    ++d->minutes;
    medve_snn_drives_add(d,MEDVE_DRIVE_HUNGER,HUNGER_PER_MIN);
    medve_snn_drives_add(d,MEDVE_DRIVE_ENERGY,
        d->sleeping?ENERGY_ASLEEP:ENERGY_AWAKE+d->climate[2]);

    const int32_t h=(int32_t)d->values[MEDVE_DRIVE_MOOD]-d->climate[0];
    const int32_t p=MOOD_RETURN+
                    (int32_t)floor_div((int64_t)(h<0?-h:h)*d->climate[1],100);
    const int32_t change=h>0?-(p<h?p:h):(p<-h?p:-h);
    medve_snn_drives_add(d,MEDVE_DRIVE_MOOD,change);
    if(d->values[MEDVE_DRIVE_HUNGER]>800)
        medve_snn_drives_add(d,MEDVE_DRIVE_MOOD,-10);
    if(!d->interacted&&!d->sleeping)
        medve_snn_drives_add(d,MEDVE_DRIVE_BOREDOM,BOREDOM_PER_MIN);
    d->interacted=false;
    if(d->minutes%10u==0u)
        medve_snn_drives_add(d,MEDVE_DRIVE_AFFECTION,AFFECTION_PER_10_MIN);
    medve_snn_drives_add(d,MEDVE_DRIVE_CURIOSITY,
                         CURIOSITY_PER_MIN+d->climate[3]);
    medve_snn_drives_add(d,MEDVE_DRIVE_STRESS,STRESS_PER_MIN);
    return true;
}
bool medve_snn_drives_reward(medve_snn_drives_t *d,int32_t reward)
{
    if(!d||reward<-10000||reward>10000)return false;
    medve_snn_drives_add(d,MEDVE_DRIVE_MOOD,reward*5);
    if(reward>0){
        d->interacted=true;
        medve_snn_drives_add(d,MEDVE_DRIVE_AFFECTION,AFFECTION_POSITIVE);
    }
    return true;
}
bool medve_snn_drives_get(const medve_snn_drives_t *d,
                          medve_snn_drive_id_t drive,int32_t *out)
{
    if(!d||!out||(int)drive<0||(int)drive>=MEDVE_SNN_DRIVE_COUNT)
        return false;
    *out=(int32_t)floor_div(d->values[drive],10);
    return true;
}
bool medve_snn_drives_encoder_values(const medve_snn_drives_t *d,
                                     int32_t out[MEDVE_SNN_DRIVE_COUNT])
{
    if(!d||!out)return false;
    for(int i=0;i<MEDVE_SNN_DRIVE_COUNT;++i){
        out[i]=(int32_t)floor_div(d->values[i]+
               (i==MEDVE_DRIVE_MOOD?1000:0),
               i==MEDVE_DRIVE_MOOD?20:10);
    }
    return true;
}
