/* One opt-in shared Zoo brain at a time. All callers run on the LVGL task. */
#pragma once
#include "snn_zoo_companion.h"
typedef struct {
    medve_companion_cue_t cue;
    int64_t timestamp;
    bool ok;
    bool checkpoint_warning;
} medve_zoo_companion_result_t;
/* Last attempted failed checkpoint for this actor, across UI navigation.
 * A later successful checkpoint for that actor clears the session warning. */
bool medve_zoo_companion_save_fault(const char *actor_id);
bool medve_zoo_companion_available(const char *actor_id);
bool medve_zoo_companion_start(const char *actor_id);
void medve_zoo_companion_stop(void);
void medve_zoo_companion_idle(void); /* retry queued stop if needed */
bool medve_zoo_companion_active(void);
bool medve_zoo_companion_event(medve_reward_event_t event,int64_t now);
bool medve_zoo_companion_carry(int64_t now); /* source colo: no direct reward */
/* Local minute -1 means unknown: never teach a guessed time habit. */
void medve_zoo_companion_tick(int64_t now,int local_minute,bool weekend,bool night);
bool medve_zoo_companion_take(medve_zoo_companion_result_t *out);
