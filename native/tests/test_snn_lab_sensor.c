#include "snn_lab_sensor.h"
#include "snn_dual_touch.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void check_dual_touch(void)
{
    medve_snn_dual_touch_t bank={0};
    medve_snn_sample_t d;
    const medve_snn_pet_source_t pip=MEDVE_SNN_PET_PIP;
    const medve_snn_pet_source_t ryska=MEDVE_SNN_PET_RYSKA;
    const medve_snn_pet_source_t menu=MEDVE_SNN_PET_NONE;
    medve_snn_dual_touch_reset(&bank);
    assert(!medve_snn_dual_touch_sample(&bank,menu,0,&d));
    medve_snn_dual_touch_read(&bank,pip,true,34,120,1000);
    medve_snn_dual_touch_read(&bank,pip,false,34,120,1200);
    /* Switch pets before sampling Pip's pending touch. Only Pip keeps
     * the completed count, and the stale role/type cue is discarded. */
    medve_snn_dual_touch_read(&bank,ryska,false,0,0,1250);
    assert(medve_snn_dual_touch_sample(&bank,ryska,2000,&d));
    assert(d.senses.touch_region==-1&&d.senses.touches_60s==0);
    assert(medve_snn_dual_touch_sample(&bank,pip,2000,&d));
    assert(d.senses.touch_region==-1&&d.senses.touch_type==-1);
    assert(d.senses.touches_60s==1);

    /* A press spanning a pet switch is canceled, even if it is still
     * held after switching back or release is the very first poll. */
    medve_snn_dual_touch_read(&bank,ryska,true,34,120,2100);
    medve_snn_dual_touch_read(&bank,pip,true,34,120,2200);
    medve_snn_dual_touch_read(&bank,ryska,true,34,120,2300);
    medve_snn_dual_touch_read(&bank,ryska,false,34,120,3100);
    medve_snn_dual_touch_read(&bank,ryska,true,34,120,3200);
    medve_snn_dual_touch_read(&bank,pip,false,34,120,3300);
    assert(medve_snn_dual_touch_sample(&bank,ryska,4000,&d));
    assert(d.senses.touches_60s==0&&d.senses.touch_region==-1);
    assert(medve_snn_dual_touch_sample(&bank,pip,4000,&d));
    assert(d.senses.touches_60s==1&&d.senses.touch_region==-1);

    medve_snn_dual_touch_read(&bank,menu,true,0,0,4100);
    medve_snn_dual_touch_read(&bank,ryska,false,34,290,4200);
    assert(medve_snn_dual_touch_sample(&bank,ryska,4300,&d));
    assert(d.senses.touches_60s==0&&d.senses.touch_region==-1);

    /* The next complete new Ryska press behaves normally. */
    medve_snn_dual_touch_read(&bank,ryska,true,34,290,4500);
    medve_snn_dual_touch_read(&bank,ryska,true,34,290,5100);
    medve_snn_dual_touch_read(&bank,ryska,false,34,290,5400);
    assert(medve_snn_dual_touch_sample(&bank,ryska,6000,&d));
    assert(d.senses.touches_60s==1&&d.senses.touch_region==1);
    assert(d.senses.touch_type==1);
    assert(medve_snn_dual_touch_sample(&bank,ryska,6300,&d));
    assert(d.senses.touch_type==-1&&d.senses.touches_60s==1);
    assert(medve_snn_dual_touch_sample(&bank,pip,61500,&d));
    assert(d.senses.touches_60s==0&&d.senses.touch_type==-1);
    assert(medve_snn_dual_touch_sample(&bank,ryska,61500,&d));
    assert(d.senses.touches_60s==1);

    /* Pausing/resuming LAB cannot turn an already-held finger into
     * a new gesture or carry old counts into the next generation. */
    medve_snn_dual_touch_read(&bank,ryska,true,34,120,64000);
    medve_snn_dual_touch_reset(&bank);
    medve_snn_dual_touch_read(&bank,ryska,true,34,120,64500);
    medve_snn_dual_touch_read(&bank,ryska,false,34,120,65000);
    assert(medve_snn_dual_touch_sample(&bank,ryska,66000,&d));
    assert(d.senses.touches_60s==0&&d.senses.touch_region==-1);
    medve_snn_dual_touch_read(&bank,ryska,true,34,120,66100);
    medve_snn_dual_touch_read(&bank,ryska,false,34,120,66200);
    assert(medve_snn_dual_touch_sample(&bank,ryska,67000,&d));
    assert(d.senses.touches_60s==1&&d.senses.touch_type==0);
}

int main(void)
{
    medve_snn_lab_sensor_t s;
    medve_snn_sample_t d;
    medve_snn_lab_sensor_init(&s);
    assert(medve_snn_lab_sensor_sample(&s,0,&d));
    assert(d.senses.minute==0 && !d.senses.night);
    assert(d.senses.touch_type==-1&&d.senses.touch_region==-1);
    assert(d.senses.touches_60s==0&&d.senses.seconds_no_touch==0);
    assert(d.senses.weather==-1 && d.senses.sound_event==-1);
    assert(d.senses.movement==-1 && d.senses.battery==100);
    assert(!d.senses.has_temperature);

    medve_snn_lab_sensor_touch(&s,true,34,120,1000);
    medve_snn_lab_sensor_touch(&s,true,35,122,1050);
    assert(s.count==1); /* holding must NOT count as another tap */
    medve_snn_lab_sensor_touch(&s,false,35,122,1200);
    assert(medve_snn_lab_sensor_sample(&s,2000,&d));
    assert(d.senses.touches_60s==1);
    assert(d.senses.touch_region==0&&d.senses.touch_type==0);
    assert(d.senses.seconds_no_touch==0);
    assert(medve_snn_lab_sensor_sample(&s,3000,&d));
    assert(d.senses.touch_type==-1&&d.senses.touch_region==-1);
    assert(d.senses.seconds_no_touch==1);

    medve_snn_lab_sensor_touch(&s,true,3,300,4500);
    medve_snn_lab_sensor_touch(&s,false,3,300,5400);
    assert(medve_snn_lab_sensor_sample(&s,6000,&d));
    assert(d.senses.touch_type==1&&d.senses.touch_region==1);
    assert(d.senses.touches_60s==2);
    assert(d.senses.seconds_no_touch==0);
    assert(medve_snn_lab_sensor_sample(&s,61500,&d));
    assert(d.senses.touches_60s==1); /* 1000ms contact expired */
    assert(d.senses.seconds_no_touch==56);

    /* Monotonic uptime is used ONLY for an explicitly labeled lab clock. */
    assert(medve_snn_lab_sensor_sample(&s,1450000,&d));
    assert(d.senses.minute==24);
    assert(medve_snn_lab_sensor_sample(&s,86400000,&d));
    assert(d.senses.minute==0);
    assert(!medve_snn_lab_sensor_sample(&s,-1,&d));
    for(int i=0;i<80;i++){
        int64_t t=90000000+(int64_t)i*800;
        medve_snn_lab_sensor_touch(&s,true,10,40,t);
        medve_snn_lab_sensor_touch(&s,false,10,40,t+100);
    }
    assert(s.count==MEDVE_SNN_LAB_TOUCH_HISTORY);
    assert(medve_snn_lab_sensor_sample(&s,90065000,&d));
    assert(d.senses.touches_60s==32);
    check_dual_touch();
    puts("OK: isolated dual-pet contact ownership and screen-crossing cancellation");
    puts("OK: source-compatible real FT6336 touch inputs in LAB "
         "without pretending missing RTC/IMU/audio/battery sensors");
    return 0;
}
