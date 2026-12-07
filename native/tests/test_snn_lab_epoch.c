/* Portable, production-header N3F4 generation regression. */
#include "snn_lab_epoch.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>

int main(void)
{
    assert(medve_snn_lab_command_current(1u,1u,true));
    assert(!medve_snn_lab_command_current(1u,2u,true));
    assert(!medve_snn_lab_command_current(1u,1u,false));

    assert(medve_snn_lab_result_visible(1u,1u,true,false,true));
    assert(!medve_snn_lab_result_visible(1u,1u,false,false,true));
    assert(!medve_snn_lab_result_visible(1u,2u,true,false,true));
    assert(!medve_snn_lab_result_visible(1u,1u,false,true,true));
    assert(medve_snn_lab_result_visible(1u,1u,false,true,false));
    assert(!medve_snn_lab_result_visible(1u,2u,false,true,false));

    /* Repeat fast pause/resume epochs, including worker publication
       arriving after the result queue was cleared. */
    uint32_t generation=1u;
    for(unsigned i=0;i<20000u;++i){
        const uint32_t in_flight=generation;
        ++generation; /* pause invalidates in-flight command and result */
        assert(!medve_snn_lab_command_current(in_flight,generation,false));
        assert(!medve_snn_lab_result_visible(in_flight,generation,false,false,true));
        ++generation; /* next explicit start */
        assert(!medve_snn_lab_command_current(in_flight,generation,true));
        assert(!medve_snn_lab_result_visible(in_flight,generation,true,false,true));
        assert(medve_snn_lab_command_current(generation,generation,true));
        assert(medve_snn_lab_result_visible(generation,generation,true,false,true));
    }
    puts("OK: 20000 LAB pause/resume generations, delayed publications and failure reports");
    return 0;
}
