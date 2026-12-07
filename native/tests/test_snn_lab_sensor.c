#include "snn_lab_sensor.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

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
    puts("OK: source-compatible real FT6336 touch inputs in LAB "
         "without pretending missing RTC/IMU/audio/battery sensors");
    return 0;
}
