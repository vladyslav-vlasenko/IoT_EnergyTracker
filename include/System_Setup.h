
#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_adc/adc_continuous.h"
#include "esp_adc/adc_cali.h"
#include "esp_wifi.h"
#include "mqtt_client.h"
#include "esp_heap_caps.h"
#include "nvs_flash.h"
#include "driver/uart.h"
#include "esp_netif.h"
#include "esp_mac.h"
#include "esp_event.h"
#include "esp_http_server.h"
#include "lwip/sockets.h"

#define ADC_FRAME_SIZE 32
#define ADC_BUFFER_SIZE 3*ADC_FRAME_SIZE
#define ADC_CHANNEL ADC_CHANNEL_5
#define MAX_WIFI_RECONNECTION_NUM 3
#define WIFI_START BIT0
#define WIFI_CONNECTED BIT1
#define WIFI_DISCONNECTED BIT2
#define HTTP_ASK_TO_SCAN_NETWORK BIT3
#define HTTP_GOT_WIFI_CREDENTIALS BIT4
#define WIFI_INESTAB_CNCT BIT5
#define MQTT_TASK_IN_PROCESS BIT6
#define MQTT_BROKER_CONNECTED BIT7
#define MQTT_BROKER_FIRST_CONNECTION BIT8
#define WIFI_AP_START BIT9
#define HTTP_SERVER_LAUNCHED BIT10
ESP_EVENT_DECLARE_BASE(MY_NETWORK_EVENT);

typedef struct UARTmessage
{
    char text_buffer[1024];
    int size;
} UARTmessage;

typedef struct
{
    struct LEDsensor_variables* vars;
} LEDsensor;

typedef struct 
{
    struct UARTtransmiter_variables* UARTtransmitter_config; 
    UARTmessage* uart_receive_buffer;

} UARTtransmitter_handle_t;

typedef struct NETWORK_handle_t
{
    struct NETWORK_variables* network_config;
    struct SERVER_variables* server_config;
    struct NETWORK_mqtt_variables* network_mqtt_vars;
    TaskHandle_t network_task;
    TaskHandle_t mqtt_task;
} NETWORK_handle_t;


void new_LEDsensor_handle(LEDsensor* led_handle);
void new_UART_transmiter_handler(UARTtransmitter_handle_t* uart_transmitter_handle);
void new_NETWORK_handler(NETWORK_handle_t* network_handle, UARTtransmitter_handle_t* transmitter_handle);
void UART_transmitter_start_entering(UARTtransmitter_handle_t* uart_transmitter_handle);
void UART_transmitter_receive(UARTtransmitter_handle_t* uart_transmitter_handle);