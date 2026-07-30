#include "System_Setup.h"
ContextManager context;

void app_main(void) 
{
    esp_timer_early_init();
    esp_task_wdt_config_t task_wdt_config = 
    {
        .idle_core_mask = (1 << 0) | (1<<1),
        .timeout_ms = 25000,
        .trigger_panic = true
    };
    esp_task_wdt_init(&task_wdt_config);
    esp_reset_reason_t reset_reason = esp_reset_reason();
    ESP_LOGE("RESET", "Reason for previous reset: %d", reset_reason);
    ESP_LOGW("RESET", "available heap = %d, available internal heap = %d, minimum heap = %d",
    esp_get_free_heap_size(), esp_get_free_internal_heap_size(), esp_get_minimum_free_heap_size());
    esp_err_t nvs_err = nvs_flash_init();
    if(nvs_err == ESP_ERR_NVS_NO_FREE_PAGES || nvs_err == ESP_ERR_NVS_NEW_VERSION_FOUND)
    {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ESP_ERROR_CHECK(nvs_flash_init());
    }
    setenv("TZ", "EET-2EEST,M3.5.0/3,M10.5.0/4", 1);
    tzset();
    new_ContextManager_handle(&context);
    context_LOGS_init(&context);
    LOGS_start(&context);
    context_GPIO_interface_init(&context);
    context_LEDsensor_init(&context);
    context_NETWORK_init(&context);
    //context_UARTtransmitter_init(&context);
    context_TIMER_init(&context);
    context_TEMPERATURE_control_init(&context);
    LEDsensor_start(&context);
    NETWORK_start(&context);
    //UARTtransmitter_start(&context);
    TIMER_start(&context);
    TEMPERATURE_control_start(&context);
    
}