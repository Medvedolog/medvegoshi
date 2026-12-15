void vTaskDelay(int ticks);
#define pdPASS 1
#define tskIDLE_PRIORITY 0
int xTaskCreate(void (*run)(void *), const char *name, unsigned stack,
                void *arg, unsigned priority, void *handle);
void vTaskDelete(void *handle);
