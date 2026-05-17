#include "System_Setup.h"

LEDsensor led_sensor;
NETWORK_handle_t network_handle;
UARTtransmitter_handle_t uart_transmitter_handle;
struct UARTmessage my_buffer;
bool enter_field_work = false;

void app_main(void) 
{
    esp_err_t nvs_err = nvs_flash_init();
    if(nvs_err == ESP_ERR_NVS_NO_FREE_PAGES || nvs_err == ESP_ERR_NVS_NEW_VERSION_FOUND)
    {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ESP_ERROR_CHECK(nvs_flash_init());
    }
    new_UART_transmiter_handler(&uart_transmitter_handle);
    new_NETWORK_handler(&network_handle, &uart_transmitter_handle);
    //new_LEDsensor_handle(&led_sensor);
}