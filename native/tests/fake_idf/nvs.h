/* Tiny host shim for exercising actual ryska_nvs.c and pip_nvs.c.
 * Do not include in production ESP-IDF component include directories.
 */
#pragma once
#include <stddef.h>
#include <stdint.h>

typedef int32_t esp_err_t;
typedef int nvs_handle_t;

#define ESP_OK 0
#define ESP_ERR_NVS_NOT_FOUND 0x1102
#define ESP_ERR_NVS_INVALID_LENGTH 0x110c
#define NVS_READONLY 0
#define NVS_READWRITE 1

esp_err_t nvs_open(const char *namespace_name, int mode, nvs_handle_t *out);
esp_err_t nvs_get_blob(nvs_handle_t handle, const char *key,
                       void *data, size_t *size);
esp_err_t nvs_set_blob(nvs_handle_t handle, const char *key,
                       const void *data, size_t size);
esp_err_t nvs_commit(nvs_handle_t handle);
void nvs_close(nvs_handle_t handle);
