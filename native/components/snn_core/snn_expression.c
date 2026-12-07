#include "snn_expression.h"
#include "snn_actions.h"
#include <stddef.h>
#include "snn_expression_catalog.inc"

_Static_assert(sizeof(original_expression_table)/
               sizeof(original_expression_table[0]) ==
               MEDVE_SNN_ACTIONS,
               "Source expressions must cover all 100 actions");
bool medve_snn_expression_get(size_t action,medve_snn_expression_t *out)
{
    if(!out||action>=MEDVE_SNN_ACTIONS)return false;
    *out=original_expression_table[action];
    return true;
}
