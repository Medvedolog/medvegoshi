#pragma once
typedef struct fake_queue *QueueHandle_t;
QueueHandle_t xQueueCreate(unsigned count,unsigned size);
int xQueueSend(QueueHandle_t q,const void *payload,unsigned delay);
int xQueueReceive(QueueHandle_t q,void *payload,unsigned delay);
int xQueueOverwrite(QueueHandle_t q,const void *payload);
void vQueueDelete(QueueHandle_t q);
