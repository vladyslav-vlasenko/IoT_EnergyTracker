#include "System_Setup.h"
#include "index_html.h"
#ifdef __cplusplus
extern "C" {
#endif
ESP_EVENT_DEFINE_BASE(LOG_SYSTEM_EVENT);
#define SWITCH_WIFI_MODE(MODE) NETWORK_switch_to_##MODE##_mode
#define APSTA
#define STA
#define AP
static int num_connection_retries = 0;
const char* convey_data_topic = "BuildingPulse_data";
const char* mqtt_logs_topic = "BuildingPulse_logs";
const char* mqtt_manage_recv_topic = "BuildingPulse_manage_recv";
const char* mqtt_manage_send_topic = "BuildingPulse_manage_send";
bool if_time_syncronized = false;
esp_ip4_addr_t current_ap_ip = {0};

typedef struct TIMER_variables
{
    TimerHandle_t data_convey_timer;
    TimerHandle_t mqtt_logs_timer;
    TimerHandle_t wifi_reconnect_timer; 
    TimerHandle_t mqtt_reconnect_timer;
    TimerHandle_t wifi_ap_switch_off_timer; 
    TimerHandle_t wifi_switching_permition_timer;
    TimerHandle_t gpio_button_switch_ap_limiting_timer;
    TimerHandle_t gpio_button_netstate_limiting_timer;
    TimerHandle_t gpio_button_netstate_exec_timer;
    SemaphoreHandle_t mqtt_reconnect_semaphore;
    SemaphoreHandle_t gpio_button_netstate_exec_semaphore;
} TIMER_variables;

typedef struct TRAKER 
{
    uint16_t value;
    uint8_t index;
} TRAKER;
typedef enum TRAND_TYPE
{
    START = BIT0,
    STARTED = BIT9,
    TRAND_ASCEND = BIT1,
    TRAND_DESCEND = BIT2,
    LOWER_BLYNK_PENDING_VERIF = BIT3,
    UPPER_BLYNK_PENDING_VERIF = BIT4,
    UPPER_BLYNK_MODE = BIT5,
    LOWER_BLYNK_MODE = BIT6,
    UPPER_BLYNK_VERIFIED = BIT7,
    LOWER_BLYNK_VERIFIED = BIT8

} TRAND_TYPE;

typedef enum message_intention
{
    WS_WIFI_SCAN_PRINT,
    WS_FETCH_WIFI_CREDENTIALS,
    WS_ALL_NVS_NETS,
    WS_SEND_LOGS,
    WS_ERASE_NVS_NET,
    WS_DISPLAY_ALL_APS,
    WS_SEND_VIA_SOCK_CTX
} message_intention;

typedef struct slated_message
{
    message_intention intention;
    char* text;
} slated_message;

typedef struct LEDsensor_variables
{
    adc_continuous_handle_t adc_handle;
    adc_continuous_evt_cbs_t adc_event_conv;
    TaskHandle_t LEDtaskHandler;
    EventGroupHandle_t timer_events;
    QueueHandle_t adc_values_queue;
    TRAKER traker_max;
    TRAKER traker_min;
    TRAND_TYPE trand;
} LEDsensor_variables;

typedef struct NETWORK_variables
{
    esp_netif_t* wifi_ap_if;
    esp_netif_t* wifi_sta_if;
    esp_event_handler_instance_t wifi_event_handler_instance;
    esp_event_handler_instance_t ip_event_handler_instance;
    wifi_config_t wifi_sta_config;
    wifi_config_t wifi_ap_config;
    EventGroupHandle_t network_events;
    SemaphoreHandle_t sta_semaphore; //is taken when STA turns on and will be given when it turns off
    SemaphoreHandle_t server_semaphore;
    SemaphoreHandle_t flags_semaphore;
    union 
    {
        char byte;
        struct
        {
            uint8_t if_in_steady_state : 1;
            uint8_t if_switching_allowed : 1;
        };

    } switching_flags;
    uint8_t prev_sta_channel;
    union
    {
        uint32_t quadbyte;
        struct 
        {
            uint8_t is_sta_connected : 1;
            uint8_t if_sta_soft_disconnect : 1;
            uint8_t if_sta_switch_to_other_network : 1;
            uint8_t if_server_is_on : 1;
            uint8_t if_sta_is_on : 1;
            uint8_t if_http_server_client_is_connected : 1;
            uint8_t if_connecting_via_nvs_creds : 1;
            uint8_t if_switching_allowed : 1;
            uint8_t if_switching_to_sta : 1;
            uint8_t if_switching_to_apsta : 1;
            uint8_t if_switching_to_ap : 1;
            uint8_t if_switching_to_null : 1;
            uint8_t if_in_steady_state : 1;
            uint8_t if_sta_reconnecting : 1;
            uint8_t if_in_sta : 1;
            uint8_t if_in_ap : 1;
            uint8_t if_save_network_settings_for_switching : 1;
        };
    } flags;
} NETWORK_variables;

typedef struct STATION_variables
{
    esp_ip4_addr_t sta_ip_addr;
    wifi_ap_record_t* all_access_points;
    int number_of_access_points;
    uint8_t amount_of_nvs_stored;
    char latest_ssid[34];
    uint8_t all_occupied_nvs_numbers[9];
    SemaphoreHandle_t wifi_error_semaphore;
    int8_t wifi_error; //initialy equals -1, when sta is connected - it is set to 0.
    esp_sntp_config_t sntp_config;
    esp_event_handler_instance_t sntp_event_handler_instance;
    int number_of_reconnections_done;

} STATION_variables; 

typedef struct SERVER_variables
{
    httpd_handle_t http_server;
    esp_event_handler_instance_t http_event_handler_instance;
    httpd_req_t* session_recv;
    int dns_socket;
    esp_ip4_addr_t host_ip_addr;
    esp_ip4_addr_t client_ip_addr;
    int cnct_sess_sockfd; //sockfd refered to connection session
    int logs_sess_sockfd; //sockfd refered to logs display session
    EventGroupHandle_t server_events;
    QueueHandle_t socket_message;
    QueueHandle_t command_queue;
    int number_of_commands_queued;
    bool if_http_server_launched;
} SERVER_variables;

typedef struct NETWORK_mqtt_variables
{
    esp_mqtt_client_handle_t mqtt_client;
    EventBits_t mqtt_event_bits_when_start;
    QueueHandle_t mqtt_message;
    QueueHandle_t mqtt_command_queue;
    QueueHandle_t mqtt_reply_queue;
    EventGroupHandle_t mqtt_event_group;
    SemaphoreHandle_t mqtt_flags_semaphore;
    union 
    {
        uint8_t flags;
        struct
        {
            uint8_t mqtt_convey_enabled : 1;
            uint8_t mqtt_started : 1;
            uint8_t mqtt_received_command : 1;
            uint8_t mqtt_reconnect_to_broker : 1;
            uint8_t mqtt_client_started : 1;
        };
        
    } mqtt_flags;
} NETWORK_mqtt_variables;

typedef struct LOGS_variables
{
    char logs[1024]; //agreed text marks of events
    char* console_cursor; //place where system stopped displaying logs in console
    char* ws_cursor; //place where system stopped transfering logs to ws client
    char* mqtt_cursor; //place where system stopped transfering logs to mqtt broker
    esp_event_loop_handle_t logs_event_loop;
    esp_event_handler_instance_t logs_event_handler_instance;
    EventGroupHandle_t logs_event_group;
    SemaphoreHandle_t logs_semaphore;
    uint8_t enabled_console_logs_display : 1;
    uint8_t enabled_ws_client_logs_display : 1;
    uint8_t enabled_mqtt_client_logs_display : 1;
    

} LOGS_variables;

typedef struct TEMPERATURE_control_variables
{
    float temp_val; //in celcius
} TEMPERATURE_control_variables;



typedef enum network_event_t
{
    //Events regarding WiFi interfaces
    WIFI_STA_STARTED = BIT0,
    WIFI_CONNECTED = BIT1, 
    WIFI_DISCONNECTED = BIT2,
    WIFI_SCAN_COMPLETED = BIT3,
    SERVER_START = BIT4,
    WIFI_AP_START = BIT7,
    WIFI_SWITCH_TO_STA_MODE = BIT8,
    WIFI_SWITCH_TO_APSTA_MODE = BIT9,
    WIFI_SOFT_DISCONNECTION = BIT10,
    WIFI_STA_TRY_CONNECT_TO_AP = BIT13,
    WIFI_STA_STOPPED = BIT18,
    WIFI_AP_DEAUTH_COMPLETED = BIT19,
    SERVER_STOPPED = BIT20,
    WIFI_SWITCH_MODE_AND_START = BIT21,
    WIFI_SWITCH_TO_AP_MODE = BIT22,
    WIFI_SWITCH_TO_NULL_MODE = BIT23,
    //Events regarding HTTP server
    HTTP_ASK_TO_SCAN_NETWORK = BIT0,
    HTTP_GOT_WIFI_CREDENTIALS = BIT1,
    HTTP_COMMAND_QUEUE_NEW_COMMAND = BIT2,
    HTTP_NETWORK_GET_STATE = BIT3,
    HTTP_SESSION_CLOSED = BIT5,
    HTTP_SERVER_STOPPED = BIT4,
    SERVER_OPERATION_TASK_DELETE = BIT6,
    SERVER_OPERATION_TASK_WAS_DELETED = BIT7,
    //Events regarding MQTT transfer
    TIMER_MQTT_CONVEY_DATA = BIT1,
    MQTT_TASK_IN_PROCESS = BIT2,
    MQTT_BROKER_FIRST_CONNECTION = BIT4,
    MQTT_SEND_LOGS = BIT5,
    MQTT_RECEIVED_COMMAND = BIT6,
    MQTT_STOP_FOR_STA_RESTART = BIT8,
    MQTT_STOP_DUE_TO_STA_DISCONNECT = BIT10,
    MQTT_SEND_COMMAND_REPLY = BIT11,
    MQTT_RECONNECT_TO_BROKER = BIT13,
    MQTT_STOP_DUE_TO_BROKER_DISCONNECT = BIT14,
    MQTT_RENEW_AFTER_BROKER_RECONNECT = BIT15,
    MQTT_TASK_DELETE = BIT16,
    MQTT_PROCEED = BIT17,
    MQTT_TASK_WAS_DELETED = BIT18,
    //Special events
    NETWORK_NVS_ERASE_NET = BIT15,
    NETWORK_NVS_SHOW_ALL_NETS = BIT17,
    INTERFACE_OPERATION_TASK_DELETE = BIT5,
    INTERFACE_OPERATION_TASK_WAS_DELETED = BIT6,
    //Command replies
    CMD_REPLY_AP_STOP = 1,
    CMD_REPLY_AP_START = 2,
    CMD_REPLY_AP_WAS_ALREADY_STOPPED = 3,
    CMD_REPLY_AP_WAS_ALREADY_LAUNCHED = 4,

} network_event_t;

typedef enum logs_event_t
{   //Network logs
    LOGS_WIFI_STATION_LAUNCHED = BIT0,
    LOGS_WIFI_ACCESS_POINT_LAUNCHED = BIT1,
    LOGS_WIFI_STATION_CONNECTION_COMPLETED = BIT2,
    LOGS_HTTP_SERVER_STARTED = BIT3,
    LOGS_ENABLE_WS_READING = BIT4,
    LOGS_WS_CONNECTION_SESSION_CLOSED = BIT8,
    LOGS_WS_LOGS_SESSION_CLOSED = BIT9,
    LOGS_MQTT_NEED_TO_SEND_LOGS = BIT7,
    LOGS_MQTT_DATA_NEED_TO_SEND = BIT10,
    LOGS_MQTT_LOGS_NEED_TO_SEND = BIT11,
    LOGS_WIFI_STATION_DISCONNECTED = BIT12,
    LOGS_HTTP_SERVER_STOPPED = BIT13, 
    LOGS_WIFI_ACCESS_POINT_STOPPED = BIT14,
    LOGS_MQTT_DISCONNECTED_DUE_TO_TLS = BIT15,
    LOGS_MQTT_DISCONNECTED_DUE_TO_CONNECTION_REFUSE = BIT16,
    LOGS_MQTT_CANT_SUBSCRIBE = BIT17,
    LOGS_MQTT_SENT = BIT18,
    LOGS_MQTT_SUBSCRIBED = BIT19,
    LOGS_MQTT_UNSUBSCRIBED = BIT29,
    LOGS_WIFI_CLIENT_CONNECTED_TO_ACCESS_POINT = BIT20,
    LOGS_WIFI_CLIENT_DISCONNECTED_TO_ACCESS_POINT = BIT21,
    LOGS_WIFI_TRY_TO_RECONNECT = BIT22,
    LOGS_MQTT_TRY_TO_RECONNECT_TO_BROKER = BIT23,
    LOGS_MQTT_BROKER_RECONNECT_COMPLETED = BIT24,
    LOGS_MQTT_RESOURCES_RELEASED = BIT25,
    LOGS_TEMPERATURE_RECORD = BIT26,
    LOGS_WIFI_SCAN_COMPLETED = BIT27,
    LOGS_WIFI_DISCONNECT_DUE_TO_LOW_RSSI = BIT28,
    LOGS_WIFI_TRY_TO_CONNECT = BIT29,
    //LED sensor logs
    LOGS_LED_BLINK_REGISTERED = BIT6,
    LOGS_ENABLE_CONSOLE_READING = BIT5,
   
    LOGS_NEW_LOG = BIT6

} logs_event_t;

enum gpio_interface_events_t
{
    BUTTON_SWITCH_AP_TURN_ON_LIMITING_TIMER = BIT0,
    BUTTON_NETSTATE_TURN_ON_LIMITING_TIMER = BIT1,
    BUTTON_NETSTATE_PRESSED = BIT2,
    MARKING_LED_CHANGE_LEVEL = BIT3
};

void logs_post_log(ContextManager* context, logs_event_t event);
void new_ContextManager_handle(ContextManager* context)
{
    context->general = (General*)heap_caps_malloc(sizeof(General), MALLOC_CAP_8BIT);
    context->general->active_led_blynk_counter = 0;
    context->general->result_led_blynk_counter = 0;
    context->general->led_counter_semaphore = xSemaphoreCreateMutex();
}

extern uint8_t temprature_sens_read();

void TEMPRATURE_control_task(void* args)
{
    ContextManager* casted_args = (ContextManager*)args;
    while(1)
    {
        uint8_t raw_temp = temprature_sens_read();
        float temp_celcius = (raw_temp-32)/1.8f;
        ESP_LOGI("TEMPERATURE", "Temperature: %.1f", temp_celcius);
        if(temp_celcius > 90.0f)
        {
            esp_wifi_stop();
            adc_continuous_stop(casted_args->sensor_handle->vars->adc_handle);
            esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
            esp_deep_sleep_start();
        }
        if(xSemaphoreTake(casted_args->temp_control_handle->temp_semaphore, 10))
        {
            casted_args->temp_control_handle->temp_val = temp_celcius;
            xSemaphoreGive(casted_args->temp_control_handle->temp_semaphore);
        }
        logs_post_log(casted_args, LOGS_TEMPERATURE_RECORD);
        vTaskDelay(pdMS_TO_TICKS(10000));
    }

}

void context_TEMPERATURE_control_init(ContextManager* context)
{
    context->temp_control_handle = (TEMPERATURE_control_sys*)heap_caps_malloc(sizeof(TEMPERATURE_control_sys), MALLOC_CAP_8BIT);
    context->temp_control_handle->temp_semaphore = xSemaphoreCreateMutex();
}

void TEMPERATURE_control_start(ContextManager* context)
{
    xTaskCreatePinnedToCore(TEMPRATURE_control_task, "TEMPRATURE_control_task", 4096, context, 7, &context->temp_control_handle->temp_control_task, 0);
}

void context_LEDsensor_init(ContextManager* context)
{
    context->sensor_handle = (LEDsensor*)malloc(sizeof(LEDsensor));
    context->sensor_handle->vars = (LEDsensor_variables*)malloc(sizeof(LEDsensor_variables));
    context->sensor_handle->vars->trand = 0;
    context->sensor_handle->vars->adc_values_queue = xQueueCreate(20, sizeof(uint16_t));
    adc_continuous_handle_cfg_t adc_handle_cfg = 
    {
        .conv_frame_size = ADC_FRAME_SIZE,
        .max_store_buf_size = ADC_BUFFER_SIZE,
        .flags.flush_pool = 1
    };
    adc_continuous_new_handle(&adc_handle_cfg, &context->sensor_handle->vars->adc_handle);
    adc_digi_pattern_config_t adc_pattern = 
    {
        .atten = ADC_ATTEN_DB_12,
        .bit_width = ADC_BITWIDTH_9,
        .channel = ADC_CHANNEL,
        .unit = ADC_UNIT_1
    };
    adc_continuous_config_t adc_config = 
    {
        .adc_pattern = &adc_pattern,
        .conv_mode = ADC_CONV_SINGLE_UNIT_1,
        .format = ADC_DIGI_OUTPUT_FORMAT_TYPE1,
        .pattern_num = 1,
        .sample_freq_hz = 20000
    };
    adc_continuous_config(context->sensor_handle->vars->adc_handle, &adc_config);
}


bool IRAM_ATTR CheckADCvalueMore(adc_continuous_handle_t handle, const adc_continuous_evt_data_t *edata, void *user_data)
{
    LEDsensor* casted_user_data = (LEDsensor*)user_data;
    BaseType_t higher_prior_task = pdFALSE;
    uint16_t level_avg = 0;
    uint16_t amount = edata->size/SOC_ADC_DIGI_RESULT_BYTES;
    for(int i = 0; i<amount; i++)
    {
        adc_digi_output_data_t* p = (adc_digi_output_data_t*)(edata->conv_frame_buffer) + i;
        level_avg += p->type1.data;
    }
    level_avg = level_avg / amount;
    xQueueSendFromISR(casted_user_data->vars->adc_values_queue, &level_avg, &higher_prior_task);
    return higher_prior_task == pdTRUE;
}

int get_ledtrack_mode_from_nvs(ContextManager*);

void Task_func(void* LED_sensor_data)
{
    ContextManager* context = (ContextManager*)LED_sensor_data;
    uint16_t small_buffer[ADC_SMALL_BUFFER_SIZE];
    uint16_t analysis_buffer[ADC_SMALL_BUFFER_SIZE];
    int level_delta = 0;
    uint16_t prev_value = 0;
    uint8_t index = 0;
    uint8_t cur_index = 0;
    uint8_t pend_begin_index = 0;
    esp_reset_reason_t reset_reason = esp_reset_reason();
    if(reset_reason != 1)
    {
        int nvs_ledtrack_mode = get_ledtrack_mode_from_nvs(context);
        if(nvs_ledtrack_mode != 0)
        {
            context->sensor_handle->vars->trand = START|nvs_ledtrack_mode;
        }
    }
    while(1)
    {
        uint16_t adc_level;
        if(xQueueReceive(context->sensor_handle->vars->adc_values_queue, &adc_level, portMAX_DELAY))
        {
            if(cur_index < ADC_SMALL_BUFFER_SIZE)
            {
                small_buffer[cur_index] = adc_level;
                cur_index++; 
            }
            else
            {
                cur_index = 0;
                memcpy(analysis_buffer, small_buffer, ADC_SMALL_BUFFER_SIZE * sizeof(uint16_t));
                small_buffer[cur_index] = adc_level;
                cur_index++;
                if((context->sensor_handle->vars->trand & START) != 0 || (context->sensor_handle->vars->trand & STARTED) != 0)
                {
                    int level;
                    for(index = 0; index<ADC_SMALL_BUFFER_SIZE; index++)
                    {
                        level = analysis_buffer[index];
                        if((context->sensor_handle->vars->trand & START) != 0)
                        {
                            context->sensor_handle->vars->traker_max.index = 0;
                            context->sensor_handle->vars->traker_min.index = 0;
                            context->sensor_handle->vars->traker_max.value = level;
                            context->sensor_handle->vars->traker_min.value = level;
                            context->sensor_handle->vars->trand &= ~START;
                            context->sensor_handle->vars->trand |= STARTED;
                        }
                        else if((context->sensor_handle->vars->trand & STARTED) != 0)
                        {
                            if((context->sensor_handle->vars->trand & LOWER_BLYNK_PENDING_VERIF) == 0 && (context->sensor_handle->vars->trand & UPPER_BLYNK_PENDING_VERIF) == 0)
                            {
                                if((context->sensor_handle->vars->trand & LOWER_BLYNK_MODE) != 0)
                                {
                                    if(level < prev_value || (context->sensor_handle->vars->trand & TRAND_DESCEND) != 0)
                                    {
                                        if(level_delta == 0)
                                        {
                                            context->sensor_handle->vars->traker_max.value = prev_value;
                                            context->sensor_handle->vars->traker_max.index = index - 1;
                                        }
                                        level_delta = level - context->sensor_handle->vars->traker_max.value;
                                    }
                                    else if((context->sensor_handle->vars->trand & TRAND_ASCEND) != 0)
                                    {
                                        level_delta = 0;
                                    }
                                    if(level_delta < -30)
                                    {
                                        context->sensor_handle->vars->trand |= LOWER_BLYNK_PENDING_VERIF;
                                        pend_begin_index = index;
                                    }
                                }
                                else if((context->sensor_handle->vars->trand & UPPER_BLYNK_MODE) != 0)
                                {
                                    if(level > prev_value || (context->sensor_handle->vars->trand & TRAND_ASCEND) != 0)
                                    {
                                        if(level_delta == 0)
                                        {
                                            context->sensor_handle->vars->traker_min.value = prev_value;
                                            context->sensor_handle->vars->traker_min.index = index - 1;
                                        }
                                        level_delta = level - context->sensor_handle->vars->traker_min.value;
                                    }
                                    else if((context->sensor_handle->vars->trand & TRAND_DESCEND) != 0)
                                    {
                                        level_delta = 0;
                                    }
                                    if(level_delta > 30)
                                    {
                                        context->sensor_handle->vars->trand |= UPPER_BLYNK_PENDING_VERIF;
                                        pend_begin_index = index;
                                    }
                                }
                            }
                            else if((context->sensor_handle->vars->trand & LOWER_BLYNK_PENDING_VERIF) != 0 || (context->sensor_handle->vars->trand & UPPER_BLYNK_PENDING_VERIF) != 0)
                            {
                                if((context->sensor_handle->vars->trand & LOWER_BLYNK_PENDING_VERIF) != 0)
                                {
                                    if(level > prev_value || (context->sensor_handle->vars->trand & TRAND_ASCEND) != 0)
                                    {
                                        if(level_delta == 0)
                                        {
                                            context->sensor_handle->vars->traker_min.value = prev_value;
                                            context->sensor_handle->vars->traker_min.index = index - 1;
                                        }
                                        level_delta = level - context->sensor_handle->vars->traker_min.value;
                                    }
                                    else if((context->sensor_handle->vars->trand & TRAND_DESCEND) != 0)
                                    {
                                        level_delta = 0;
                                    }
                                    if(level_delta > 30)
                                    {
                                        context->sensor_handle->vars->trand &= ~LOWER_BLYNK_PENDING_VERIF;
                                        if(xSemaphoreTake(context->general->led_counter_semaphore, 10))
                                        {
                                            context->general->active_led_blynk_counter++;
                                            xSemaphoreGive(context->general->led_counter_semaphore);
                                        }
                                        logs_post_log(context, LOGS_LED_BLINK_REGISTERED);
                                    }
                                    else if(index - pend_begin_index == 0)
                                        context->sensor_handle->vars->trand &= ~LOWER_BLYNK_PENDING_VERIF;
                                }
                                else if((context->sensor_handle->vars->trand & UPPER_BLYNK_PENDING_VERIF) != 0)
                                {
                                    if(level < prev_value || (context->sensor_handle->vars->trand & TRAND_DESCEND) != 0)
                                    {
                                        if(level_delta == 0)
                                        {
                                            context->sensor_handle->vars->traker_min.value = prev_value;
                                            context->sensor_handle->vars->traker_min.index = index - 1;
                                        }
                                        level_delta = level - context->sensor_handle->vars->traker_min.value;
                                    }
                                    else if((context->sensor_handle->vars->trand & TRAND_ASCEND) != 0)
                                    {
                                        level_delta = 0;
                                    }
                                    if(level_delta < -30)
                                    {
                                        context->sensor_handle->vars->trand &= ~UPPER_BLYNK_PENDING_VERIF;
                                        if(xSemaphoreTake(context->general->led_counter_semaphore, 10))
                                        {
                                            context->general->active_led_blynk_counter++;
                                            xSemaphoreGive(context->general->led_counter_semaphore);
                                        }
                                        logs_post_log(context, LOGS_LED_BLINK_REGISTERED);
                                    }
                                    else if(index - pend_begin_index == 0)
                                        context->sensor_handle->vars->trand &= ~UPPER_BLYNK_PENDING_VERIF;
                                }
                            }
                        }
                        if(level_delta < 0)
                        {
                            context->sensor_handle->vars->trand &= ~TRAND_ASCEND;
                            context->sensor_handle->vars->trand |= TRAND_DESCEND;
                        }
                        else if(level_delta > 0)
                        {
                            context->sensor_handle->vars->trand &= ~TRAND_DESCEND;
                            context->sensor_handle->vars->trand |= TRAND_ASCEND;
                        }
                        
                        prev_value = level;
                    }
                }
                
            }
        }
    }
            
        
}

void LEDsensor_start(ContextManager* context)
{
    xTaskCreatePinnedToCore(Task_func, "Task", 4096, (void*)context, 5, &context->sensor_handle->vars->LEDtaskHandler, 0);
    context->sensor_handle->vars->adc_event_conv.on_conv_done = CheckADCvalueMore;
    context->sensor_handle->vars->adc_event_conv.on_pool_ovf = NULL;
    adc_continuous_register_event_callbacks(context->sensor_handle->vars->adc_handle, &context->sensor_handle->vars->adc_event_conv, (void*)context->sensor_handle);
    adc_continuous_start(context->sensor_handle->vars->adc_handle);
}


void convey_timer_callback(TimerHandle_t xTimer)
{
    ContextManager* casted_args = (ContextManager*)pvTimerGetTimerID(xTimer);
    if(xSemaphoreTake(casted_args->general->led_counter_semaphore, 10))
    {
        casted_args->general->result_led_blynk_counter = casted_args->general->active_led_blynk_counter;
        casted_args->general->active_led_blynk_counter = 0;
        xSemaphoreGive(casted_args->general->led_counter_semaphore);
    }
    if(xSemaphoreTake(casted_args->network_handle->network_mqtt_vars->mqtt_flags_semaphore, 10))
    {
        if(casted_args->network_handle->network_mqtt_vars->mqtt_flags.mqtt_convey_enabled == 1)
        {
            xEventGroupSetBits(casted_args->network_handle->network_mqtt_vars->mqtt_event_group, TIMER_MQTT_CONVEY_DATA);
        }
        xSemaphoreGive(casted_args->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
    }
}

void mqtt_logs_timer_callback(TimerHandle_t xTimer)
{
    ContextManager* context = (ContextManager*)pvTimerGetTimerID(xTimer);
    xEventGroupSetBits(context->logs_handle->logs_vars->logs_event_group, LOGS_MQTT_NEED_TO_SEND_LOGS);
}

void wifi_switching_permition_timer_callback(TimerHandle_t xTimer)
{
    ContextManager* context = pvTimerGetTimerID(xTimer);
    if(xSemaphoreTake(context->network_handle->network_config->flags_semaphore, 10))
    {
        context->network_handle->network_config->flags.if_switching_allowed = 1;
        context->network_handle->network_config->switching_flags.if_switching_allowed = 1;
        xSemaphoreGive(context->network_handle->network_config->flags_semaphore);
    }
}

void wifi_ap_switch_off_timer_callback(TimerHandle_t xTimer)
{
    ContextManager* context = (ContextManager*)pvTimerGetTimerID(xTimer);
    if(xSemaphoreTake(context->network_handle->network_config->flags_semaphore, 10))
    {
        if(context->network_handle->network_config->flags.if_in_sta == 1 &&
            context->network_handle->network_config->flags.if_in_ap == 1 && context->network_handle->network_config->flags.is_sta_connected == 1)
        {
            xEventGroupSetBits(context->network_handle->network_config->network_events, WIFI_SWITCH_TO_STA_MODE);
        }
        else if(context->network_handle->network_config->flags.if_in_sta == 1 &&
            context->network_handle->network_config->flags.if_in_ap == 1 && context->network_handle->network_config->flags.is_sta_connected == 0)
        {
            xEventGroupSetBits(context->network_handle->network_config->network_events, WIFI_SWITCH_TO_NULL_MODE);
        }
        else if(context->network_handle->network_config->flags.if_in_sta == 0 &&
            context->network_handle->network_config->flags.if_in_ap == 1)
        {
            xEventGroupSetBits(context->network_handle->network_config->network_events, WIFI_SWITCH_TO_NULL_MODE);
        }
        xSemaphoreGive(context->network_handle->network_config->flags_semaphore);
    }
}

void wifi_reconnect_timer_callback(TimerHandle_t xTimer)
{
    ContextManager* context = (ContextManager*)pvTimerGetTimerID(xTimer);
    if(xSemaphoreTake(context->network_handle->network_config->flags_semaphore, 10))
    {
        if(context->network_handle->network_config->flags.if_in_sta == 0)
        {
            xSemaphoreGive(context->network_handle->network_config->flags_semaphore);
            xEventGroupSetBits(context->network_handle->network_config->network_events, WIFI_SWITCH_TO_STA_MODE);
        }
        else
        {
            xSemaphoreGive(context->network_handle->network_config->flags_semaphore);
            xEventGroupSetBits(context->network_handle->network_config->network_events, WIFI_STA_TRY_CONNECT_TO_AP);
        }
            
        
    }
}

void mqtt_reconnect_timer_callback(TimerHandle_t xTimer)
{
    ContextManager* context = (ContextManager*)pvTimerGetTimerID(xTimer);
    if(xSemaphoreTake(context->timer_handle->timer_vars->mqtt_reconnect_semaphore, 0) == pdFALSE)
        xSemaphoreGive(context->timer_handle->timer_vars->mqtt_reconnect_semaphore);
    else
        xSemaphoreGive(context->timer_handle->timer_vars->mqtt_reconnect_semaphore);
    xEventGroupSetBits(context->network_handle->network_mqtt_vars->mqtt_event_group, MQTT_RECONNECT_TO_BROKER);
}

void gpio_button_switch_ap_limiting_timer_callback(TimerHandle_t xTimer);
void gpio_button_netstate_limiting_timer_callback(TimerHandle_t xTimer);
void gpio_button_netstate_exec_timer_callback(TimerHandle_t xTimer);

void context_TIMER_init(ContextManager* context)
{
    context->timer_handle = (TIMER_handle_t*)malloc(sizeof(TIMER_handle_t));
    context->timer_handle->timer_vars = (TIMER_variables*)malloc(sizeof(TIMER_variables));
    
    context->timer_handle->timer_vars->data_convey_timer = xTimerCreate("data_convey", pdMS_TO_TICKS(20000), pdTRUE, (void*)context, convey_timer_callback);
    context->timer_handle->timer_vars->mqtt_logs_timer = xTimerCreate("mqtt_logs", pdMS_TO_TICKS(30000), pdTRUE, (void*)context, mqtt_logs_timer_callback);
    context->timer_handle->timer_vars->wifi_switching_permition_timer = xTimerCreate("wifi_switching_permition", pdMS_TO_TICKS(300), pdFALSE, (void*)context, wifi_switching_permition_timer_callback);
    context->timer_handle->timer_vars->wifi_ap_switch_off_timer = xTimerCreate("wifi_switch_off", pdMS_TO_TICKS(120000), pdFALSE, (void*)context, wifi_ap_switch_off_timer_callback);
    context->timer_handle->timer_vars->wifi_reconnect_timer = xTimerCreate("wifi_reconnect", pdMS_TO_TICKS(30000), pdFALSE, (void*)context, wifi_reconnect_timer_callback);
    context->timer_handle->timer_vars->mqtt_reconnect_timer = xTimerCreate("mqtt_reconnect", pdMS_TO_TICKS(10000), pdFALSE, (void*)context, 
    mqtt_reconnect_timer_callback);
    context->timer_handle->timer_vars->mqtt_reconnect_semaphore = xSemaphoreCreateBinary();
    if(context->timer_handle->timer_vars->mqtt_reconnect_semaphore != NULL)
        xSemaphoreGive(context->timer_handle->timer_vars->mqtt_reconnect_semaphore);

    context->timer_handle->timer_vars->gpio_button_switch_ap_limiting_timer = xTimerCreate("gpio_button_switch_ap_limiting", pdMS_TO_TICKS(100), pdFALSE, (void*)context, gpio_button_switch_ap_limiting_timer_callback);
    context->timer_handle->timer_vars->gpio_button_netstate_limiting_timer = xTimerCreate("gpio_button_netstate_limiting", pdMS_TO_TICKS(100), pdFALSE, (void*)context, gpio_button_netstate_limiting_timer_callback);
    context->timer_handle->timer_vars->gpio_button_netstate_exec_timer = xTimerCreate("gpio_button_netstate_exec", pdMS_TO_TICKS(9000), pdFALSE, (void*)context, gpio_button_netstate_exec_timer_callback);
    context->timer_handle->timer_vars->gpio_button_netstate_exec_semaphore = xSemaphoreCreateBinary();
    if(context->timer_handle->timer_vars->gpio_button_netstate_exec_semaphore != NULL)
        xSemaphoreGive(context->timer_handle->timer_vars->gpio_button_netstate_exec_semaphore);
    
}

void TIMER_start(ContextManager* context)
{
    xTimerStart(context->timer_handle->timer_vars->data_convey_timer, 0);
}

void NETWORK_setup_wifi(ContextManager* context);
void NETWORK_scan_net(NETWORK_handle_t* network_handle);
void NETWORK_print_all_access_points(NETWORK_handle_t* network_handle);
BaseType_t NETWORK_config_wifi_station(NETWORK_handle_t* network_handle, uint8_t* ssid, uint8_t* bssid, char* password);
void NETWORK_choose_access_point(ContextManager* network_task_args);
void NETWORK_DNS_task(void*);
void get_state(ContextManager* context, char* buffer, int size);
int NETWORK_find_net_in_NVS_list(char* net_ssid, uint8_t* net_bssid, nvs_handle_t nvs_handle);

void mqtt_event_handler_func(void* event_handler_arg, esp_event_base_t event_base, int32_t event_id, void* event_data);
void mqtt_stop(ContextManager* context)
{
    
    if(xSemaphoreTake(context->network_handle->network_mqtt_vars->mqtt_flags_semaphore, 10))
    {
        if(context->network_handle->network_mqtt_vars->mqtt_flags.mqtt_started == 1)
        {
            context->network_handle->network_mqtt_vars->mqtt_flags.mqtt_convey_enabled = 0;
            context->logs_handle->logs_vars->enabled_mqtt_client_logs_display = 0;
            context->network_handle->network_mqtt_vars->mqtt_flags.mqtt_started = 0;
            char* message;
            if(xQueueReceive(context->network_handle->network_mqtt_vars->mqtt_message, &message, 10) == pdTRUE)
            {
                if(message != NULL)
                    heap_caps_free(message);
            }
            xQueueReset(context->network_handle->network_mqtt_vars->mqtt_message);
            /*if(context->network_handle->network_mqtt_vars->mqtt_flags.mqtt_reconnect_to_broker == 1)
            {
                context->network_handle->network_mqtt_vars->mqtt_flags.mqtt_reconnect_to_broker = 0;
                if(xSemaphoreTake(context->timer_handle->timer_vars->mqtt_reconnect_semaphore, 0) == pdFALSE)
                {
                    xTimerStop(context->timer_handle->timer_vars->mqtt_reconnect_timer, 0);
                    xSemaphoreGive(context->timer_handle->timer_vars->mqtt_reconnect_semaphore);
                }
                else
                    xSemaphoreGive(context->timer_handle->timer_vars->mqtt_reconnect_semaphore);
            }*/
            if(context->network_handle->network_mqtt_vars->mqtt_flags.mqtt_client_started == 1)
                esp_mqtt_client_stop(context->network_handle->network_mqtt_vars->mqtt_client);
            context->network_handle->network_mqtt_vars->mqtt_flags.mqtt_client_started = 0;
            xSemaphoreGive(context->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
            xTimerStop(context->timer_handle->timer_vars->mqtt_logs_timer, 0);
        }
        else
            xSemaphoreGive(context->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
    }   
}

void mqtt_destroy(ContextManager* context)
{
    if(context->network_handle->network_mqtt_vars->mqtt_client != NULL)
    {
        context->network_handle->network_mqtt_vars->mqtt_flags.mqtt_convey_enabled = 0;
        context->logs_handle->logs_vars->enabled_mqtt_client_logs_display = 0;
        context->network_handle->network_mqtt_vars->mqtt_flags.mqtt_started = 0;
        char* message;
        if(xQueueReceive(context->network_handle->network_mqtt_vars->mqtt_message, &message, 10) == pdTRUE)
        {
            if(message != NULL)
                heap_caps_free(message);
        }
        char* command;
        while(xQueueReceive(context->network_handle->network_mqtt_vars->mqtt_command_queue, &command, 10) == pdTRUE)
        {
            heap_caps_free(command);
        }

        xQueueReset(context->network_handle->network_mqtt_vars->mqtt_reply_queue);
        xQueueReset(context->network_handle->network_mqtt_vars->mqtt_message);
        /*if(context->network_handle->network_mqtt_vars->mqtt_flags.mqtt_reconnect_to_broker == 1)
        {
            context->network_handle->network_mqtt_vars->mqtt_flags.mqtt_reconnect_to_broker = 0;
            if(xSemaphoreTake(context->timer_handle->timer_vars->mqtt_reconnect_semaphore, 0) == pdFALSE)
            {
                xTimerStop(context->timer_handle->timer_vars->mqtt_reconnect_timer, 0);
                xSemaphoreGive(context->timer_handle->timer_vars->mqtt_reconnect_semaphore);
            }
            else
                xSemaphoreGive(context->timer_handle->timer_vars->mqtt_reconnect_semaphore);
        }*/
        context->network_handle->network_mqtt_vars->mqtt_flags.mqtt_client_started = 0;
        xTimerStop(context->timer_handle->timer_vars->mqtt_logs_timer, 0);
        esp_mqtt_client_unregister_event(context->network_handle->network_mqtt_vars->mqtt_client, MQTT_EVENT_ANY, mqtt_event_handler_func);
        esp_mqtt_client_destroy(context->network_handle->network_mqtt_vars->mqtt_client);
        context->network_handle->network_mqtt_vars->mqtt_client = NULL;
    }
}

void mqtt_start(ContextManager* context)
{
    context->network_handle->network_mqtt_vars->mqtt_event_bits_when_start = xEventGroupGetBits(context->network_handle->network_mqtt_vars->mqtt_event_group);
    xEventGroupClearBits(context->network_handle->network_mqtt_vars->mqtt_event_group, context->network_handle->network_mqtt_vars->mqtt_event_bits_when_start);
    xEventGroupSetBits(context->network_handle->network_mqtt_vars->mqtt_event_group, MQTT_PROCEED);
}


void setup_dns_socket(ContextManager* context)
{
    context->network_handle->server_config->dns_socket = socket(AF_INET, SOCK_DGRAM, 0);
    struct sockaddr_in my_sockaddr = 
    {
        .sin_family = AF_INET,
        .sin_port = htons(53),
        .sin_addr.s_addr = htonl(INADDR_ANY)
    };
    int optval = 1;
    setsockopt(context->network_handle->server_config->dns_socket, SOL_SOCKET, SO_REUSEADDR, &optval, sizeof(optval));
    bind(context->network_handle->server_config->dns_socket, (struct sockaddr*)&my_sockaddr, sizeof(my_sockaddr));
    if(context->network_handle->dns_task == NULL)
        xTaskCreatePinnedToCore(NETWORK_DNS_task, "DNS_task", 4096, (void*)context, 9, &context->network_handle->dns_task, 1);
    
}

void close_dns_socket(ContextManager* context)
{
    if(context->network_handle->server_config->dns_socket != -1)
    {

        closesocket(context->network_handle->server_config->dns_socket);
        context->network_handle->server_config->dns_socket = -1;
    }
}

void wifi_check_handler(void* event_handler_arg, esp_event_base_t event_base, int32_t event_id, void* event_data)
{
    ContextManager* casted_handler_arg = (ContextManager*)event_handler_arg;
    if(event_base == WIFI_EVENT)
    {
        if(event_id == WIFI_EVENT_STA_START)
        {
            if(xSemaphoreTake(casted_handler_arg->network_handle->network_config->sta_semaphore, 100)){}
            if(xSemaphoreTake(casted_handler_arg->network_handle->network_config->flags_semaphore, 10))
            {
                casted_handler_arg->network_handle->network_config->flags.if_sta_is_on = 1; 
                xSemaphoreGive(casted_handler_arg->network_handle->network_config->flags_semaphore);
                ESP_LOGI("STARTED", "WIFI STA");
                xEventGroupSetBits(casted_handler_arg->network_handle->network_config->network_events, WIFI_STA_STARTED);
                    
                logs_post_log(casted_handler_arg, LOGS_WIFI_STATION_LAUNCHED);
            }
            
        }

        else if(event_id == WIFI_EVENT_STA_STOP)
        {
            ESP_LOGI("sta", "FINISHED");
            if(xSemaphoreTake(casted_handler_arg->network_handle->network_config->flags_semaphore, 10))
            {
                casted_handler_arg->network_handle->network_config->flags.if_sta_is_on = 0;
                xSemaphoreGive(casted_handler_arg->network_handle->network_config->flags_semaphore);
            }
            if(xSemaphoreTake(casted_handler_arg->network_handle->network_config->sta_semaphore, 0) == pdFALSE)
                xSemaphoreGive(casted_handler_arg->network_handle->network_config->sta_semaphore);
            else
                xSemaphoreGive(casted_handler_arg->network_handle->network_config->sta_semaphore);
            xEventGroupSetBits(casted_handler_arg->network_handle->network_config->network_events, WIFI_STA_STOPPED);
        }
        if(event_id == WIFI_EVENT_STA_DISCONNECTED)
        {
            wifi_event_sta_disconnected_t* casted_event_data = (wifi_event_sta_disconnected_t*)event_data;
            if(casted_event_data->reason != 0)
            {
                if(xSemaphoreTake(casted_handler_arg->network_handle->network_config->flags_semaphore, 10))
                {
                    casted_handler_arg->network_handle->network_config->flags.is_sta_connected = 0;
                    xSemaphoreGive(casted_handler_arg->network_handle->network_config->flags_semaphore);
                }
                
                
                if(xSemaphoreTake(casted_handler_arg->network_handle->wifi_sta_config->wifi_error_semaphore, 10))
                {
                    casted_handler_arg->network_handle->wifi_sta_config->wifi_error = casted_event_data->reason;
                    xSemaphoreGive(casted_handler_arg->network_handle->wifi_sta_config->wifi_error_semaphore);
                }
                xEventGroupSetBits(casted_handler_arg->network_handle->network_config->network_events, WIFI_DISCONNECTED);
                logs_post_log(casted_handler_arg, LOGS_WIFI_STATION_DISCONNECTED);
            }
            
        }
        if(event_id == WIFI_EVENT_AP_START)
        {
            esp_netif_ip_info_t ip_info;
            esp_netif_get_ip_info(casted_handler_arg->network_handle->network_config->wifi_ap_if, &ip_info);
            casted_handler_arg->network_handle->server_config->host_ip_addr = ip_info.ip;
            current_ap_ip = ip_info.ip;
            setup_dns_socket(casted_handler_arg);
            xEventGroupSetBits(casted_handler_arg->network_handle->network_config->network_events, WIFI_AP_START);
            logs_post_log(casted_handler_arg, LOGS_WIFI_ACCESS_POINT_LAUNCHED);
            xTimerReset(casted_handler_arg->timer_handle->timer_vars->wifi_ap_switch_off_timer, 0);
        }
        if(event_id == WIFI_EVENT_AP_STOP)
        {
            xTimerStop(casted_handler_arg->timer_handle->timer_vars->wifi_ap_switch_off_timer, 0);
            close_dns_socket(casted_handler_arg);
            logs_post_log(casted_handler_arg, LOGS_WIFI_ACCESS_POINT_STOPPED);
            if(xSemaphoreTake(casted_handler_arg->network_handle->network_mqtt_vars->mqtt_flags_semaphore, 10))
            {
                if(casted_handler_arg->network_handle->network_mqtt_vars->mqtt_flags.mqtt_received_command == 1)
                {
                    casted_handler_arg->network_handle->network_mqtt_vars->mqtt_flags.mqtt_received_command = 0;
                    xSemaphoreGive(casted_handler_arg->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
                    uint8_t reply = CMD_REPLY_AP_STOP;
                    xQueueSend(casted_handler_arg->network_handle->network_mqtt_vars->mqtt_reply_queue, &reply, 10);
                    xEventGroupSetBits(casted_handler_arg->network_handle->network_mqtt_vars->mqtt_event_group, MQTT_SEND_COMMAND_REPLY);
                }
                else
                    xSemaphoreGive(casted_handler_arg->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
            }
            if(xSemaphoreTake(casted_handler_arg->network_handle->network_config->flags_semaphore, 10))
            {
                casted_handler_arg->network_handle->network_config->flags.if_server_is_on = 0;
                casted_handler_arg->network_handle->network_config->flags.if_http_server_client_is_connected = 0;
                xSemaphoreGive(casted_handler_arg->network_handle->network_config->flags_semaphore);
            }
            if(xSemaphoreTake(casted_handler_arg->network_handle->network_config->server_semaphore, 0) == pdFALSE)
                xSemaphoreGive(casted_handler_arg->network_handle->network_config->server_semaphore);
            else
                xSemaphoreGive(casted_handler_arg->network_handle->network_config->server_semaphore);
            ESP_LOGI("AP", "IS TURNING OFF");
            xEventGroupSetBits(casted_handler_arg->network_handle->network_config->network_events, SERVER_STOPPED);
        }
        
        if(event_id == WIFI_EVENT_AP_STADISCONNECTED)
        {

            if(xSemaphoreTake(casted_handler_arg->network_handle->network_config->flags_semaphore, 10))
            {
                if(casted_handler_arg->network_handle->network_config->flags.if_http_server_client_is_connected == 1)
                {
                    casted_handler_arg->network_handle->network_config->flags.if_http_server_client_is_connected = 0;
                    if(casted_handler_arg->network_handle->network_config->flags.if_switching_to_ap == 1 ||
                       casted_handler_arg->network_handle->network_config->flags.if_switching_to_sta == 1 ||
                       casted_handler_arg->network_handle->network_config->flags.if_switching_to_apsta == 1 ||
                       casted_handler_arg->network_handle->network_config->flags.if_switching_to_null == 1)
                    {
                        xEventGroupSetBits(casted_handler_arg->network_handle->network_config->network_events, WIFI_AP_DEAUTH_COMPLETED);
                    }
                    if(casted_handler_arg->network_handle->network_config->flags.if_sta_reconnecting == 1)
                    {
                        xTimerReset(casted_handler_arg->timer_handle->timer_vars->wifi_reconnect_timer, 0);
                    }
                    else if(casted_handler_arg->network_handle->network_config->flags.if_sta_reconnecting == 0)
                    {
                        xTimerReset(casted_handler_arg->timer_handle->timer_vars->wifi_ap_switch_off_timer, 0);
                    }
                    xSemaphoreGive(casted_handler_arg->network_handle->network_config->flags_semaphore);
                }
                else
                    xSemaphoreGive(casted_handler_arg->network_handle->network_config->flags_semaphore);
                
            }
            
        }

        if(event_id == WIFI_EVENT_SCAN_DONE)
        {
            xEventGroupSetBits(casted_handler_arg->network_handle->network_config->network_events, WIFI_SCAN_COMPLETED);
            logs_post_log(casted_handler_arg, LOGS_WIFI_SCAN_COMPLETED);
        }

        if(event_id == WIFI_EVENT_STA_BSS_RSSI_LOW)
        {
            esp_wifi_disconnect();
            esp_wifi_set_rssi_threshold(WIFI_SIGNAL_THERSHOLD);
            logs_post_log(casted_handler_arg, LOGS_WIFI_DISCONNECT_DUE_TO_LOW_RSSI);
        }
    }
    else if(event_base == IP_EVENT)
    {
        if(event_id == IP_EVENT_STA_GOT_IP)
        {
            ip_event_got_ip_t* casted_event_data = (ip_event_got_ip_t*)event_data;
            casted_handler_arg->network_handle->wifi_sta_config->sta_ip_addr = casted_event_data->ip_info.ip;
            wifi_second_chan_t second;
            esp_wifi_get_channel(&casted_handler_arg->network_handle->network_config->prev_sta_channel, &second);
            xEventGroupSetBits(casted_handler_arg->network_handle->network_config->network_events, WIFI_CONNECTED);
            logs_post_log(casted_handler_arg, LOGS_WIFI_STATION_CONNECTION_COMPLETED);
        }
        else if(event_id == IP_EVENT_AP_STAIPASSIGNED)
        {
            xTimerStop(casted_handler_arg->timer_handle->timer_vars->wifi_ap_switch_off_timer, 0);
            ip_event_ap_staipassigned_t* casted_event_data = (ip_event_ap_staipassigned_t*)event_data;
            casted_handler_arg->network_handle->server_config->client_ip_addr = casted_event_data->ip;
            if(xSemaphoreTake(casted_handler_arg->network_handle->network_config->flags_semaphore, 10))
            {
                casted_handler_arg->network_handle->network_config->flags.if_http_server_client_is_connected = 1;
                if(casted_handler_arg->network_handle->network_config->flags.if_sta_reconnecting == 1)
                {
                    xTimerStop(casted_handler_arg->timer_handle->timer_vars->wifi_reconnect_timer, 0);
                }
                xSemaphoreGive(casted_handler_arg->network_handle->network_config->flags_semaphore);
            }
        }
    }
    else if(event_base == ESP_HTTP_SERVER_EVENT)
    {
        
        if(event_id == HTTP_SERVER_EVENT_START)
        {
            
            casted_handler_arg->network_handle->server_config->if_http_server_launched = true;
            if(xSemaphoreTake(casted_handler_arg->network_handle->network_config->flags_semaphore, 10))
            {
                casted_handler_arg->network_handle->network_config->flags.if_server_is_on = 1;
                xSemaphoreGive(casted_handler_arg->network_handle->network_config->flags_semaphore);
            }
            if(xSemaphoreTake(casted_handler_arg->network_handle->network_config->server_semaphore, 100)){}
            xEventGroupSetBits(casted_handler_arg->network_handle->network_config->network_events, SERVER_START);
            logs_post_log(casted_handler_arg, LOGS_HTTP_SERVER_STARTED);
            if(xSemaphoreTake(casted_handler_arg->network_handle->network_mqtt_vars->mqtt_flags_semaphore, 10))
            {
                if(casted_handler_arg->network_handle->network_mqtt_vars->mqtt_flags.mqtt_received_command == 1)
                {
                    casted_handler_arg->network_handle->network_mqtt_vars->mqtt_flags.mqtt_received_command = 0;
                    xSemaphoreGive(casted_handler_arg->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
                    uint8_t reply = CMD_REPLY_AP_START;
                    xQueueSend(casted_handler_arg->network_handle->network_mqtt_vars->mqtt_reply_queue, &reply, 10);
                    xEventGroupSetBits(casted_handler_arg->network_handle->network_mqtt_vars->mqtt_event_group, MQTT_SEND_COMMAND_REPLY);
                }
                else
                    xSemaphoreGive(casted_handler_arg->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
            }
            xEventGroupSetBits(casted_handler_arg->gpio_interface_handle->gpio_interface_events, BUTTON_NETSTATE_PRESSED);

            
        }
        else if(event_id == HTTP_SERVER_EVENT_STOP)
        {
            casted_handler_arg->network_handle->server_config->http_server = NULL;
            casted_handler_arg->network_handle->server_config->if_http_server_launched = false;
            slated_message message;
            if(xQueueReceive(casted_handler_arg->network_handle->server_config->socket_message, &message, 10) == pdTRUE)
            {
                if(message.text != NULL)
                    heap_caps_free(message.text);
            }
            xQueueReset(casted_handler_arg->network_handle->server_config->socket_message);
            logs_post_log(casted_handler_arg, LOGS_HTTP_SERVER_STOPPED);
            if(xSemaphoreTake(casted_handler_arg->network_handle->network_config->flags_semaphore, 10))
            {
                if(casted_handler_arg->network_handle->network_config->flags.if_switching_to_sta == 1 ||
                    casted_handler_arg->network_handle->network_config->flags.if_switching_to_apsta == 1 ||
                    casted_handler_arg->network_handle->network_config->flags.if_switching_to_ap == 1 ||
                    casted_handler_arg->network_handle->network_config->flags.if_switching_to_null == 1)
                {
                    xSemaphoreGive(casted_handler_arg->network_handle->network_config->flags_semaphore);
                    xEventGroupSetBits(casted_handler_arg->network_handle->server_config->server_events, HTTP_SERVER_STOPPED);
                }
                else
                    xSemaphoreGive(casted_handler_arg->network_handle->network_config->flags_semaphore);
            }
        }
    }
}

void sntp_sync_time_callback(struct timeval* tv)
{
    time_t now;
    struct tm timeinfo;
    time(&now);
    localtime_r(&now, &timeinfo);
    char time_buffer[64];
    strftime(time_buffer, 63, "%c", &timeinfo);
    ESP_LOGI("TIME", "Current time: %s", time_buffer);
    if_time_syncronized = true;
}

void NETWORK_setup_wifi(ContextManager* context)
{
    esp_netif_init();
    esp_event_handler_t wifi_and_ip_event_handler = wifi_check_handler;
    esp_event_loop_create_default();
    esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_and_ip_event_handler, (void*)context, &context->network_handle->network_config->wifi_event_handler_instance);
    esp_event_handler_instance_register(IP_EVENT, ESP_EVENT_ANY_ID, wifi_and_ip_event_handler, (void*)context, &context->network_handle->network_config->ip_event_handler_instance);
    esp_event_handler_instance_register(ESP_HTTP_SERVER_EVENT, ESP_EVENT_ANY_ID, wifi_and_ip_event_handler, (void*)context, &context->network_handle->server_config->http_event_handler_instance);
    context->network_handle->network_config->wifi_sta_if = esp_netif_create_default_wifi_sta();
    context->network_handle->network_config->wifi_ap_if = esp_netif_create_default_wifi_ap();
    wifi_init_config_t wifi_config = WIFI_INIT_CONFIG_DEFAULT();
    wifi_config.wifi_task_core_id = 1;
    esp_wifi_init(&wifi_config);
    wifi_config_t wifi_ap_config = 
    {
        .ap = 
        {
            .ssid = "BuildingPulse",
            .channel = 1,
            .pmf_cfg = 
            {
                .required = false
            },
            .authmode = WIFI_AUTH_OPEN,
            .max_connection = 1
        }
    };
    
    context->network_handle->network_config->wifi_ap_config = wifi_ap_config;
    esp_wifi_set_mode(WIFI_MODE_APSTA);
    esp_wifi_set_config(WIFI_IF_AP, &wifi_ap_config);
    context->network_handle->network_config->prev_sta_channel = 1;
    esp_netif_dhcps_stop(context->network_handle->network_config->wifi_ap_if);
    esp_netif_dns_info_t dns_info = 
    {
    .ip = ESP_IP4ADDR_INIT(192, 168, 4, 1)
    };
    esp_netif_set_dns_info(context->network_handle->network_config->wifi_ap_if, ESP_NETIF_DNS_MAIN, &dns_info);
    esp_netif_dhcps_start(context->network_handle->network_config->wifi_ap_if);
    esp_sntp_config_t sntp_config = ESP_NETIF_SNTP_DEFAULT_CONFIG("ua.pool.ntp.org");
    sntp_config.ip_event_to_renew = IP_EVENT_STA_GOT_IP;
    sntp_config.renew_servers_after_new_IP = true;
    sntp_config.server_from_dhcp = true;
    sntp_config.index_of_first_server = 1;
    sntp_config.wait_for_sync = 0;
    sntp_config.sync_cb = sntp_sync_time_callback;
    esp_netif_sntp_init(&sntp_config);
    esp_netif_sntp_start();
    esp_wifi_start();
}

void NETWORK_scan_net(NETWORK_handle_t* network_handle)
{
    
    wifi_scan_config_t wifi_scan_conf = 
    {
        .ssid = NULL,
        .bssid = NULL,
        .scan_type = WIFI_SCAN_TYPE_ACTIVE,
        .channel = 0,
        .show_hidden = false
    };
    if(network_handle->wifi_sta_config->all_access_points != NULL)
    {
        heap_caps_free(network_handle->wifi_sta_config->all_access_points);
        network_handle->wifi_sta_config->all_access_points = NULL;
        network_handle->wifi_sta_config->number_of_access_points = 0;
    }
    ESP_LOGI("SCAN start", "SCANNING");
    esp_err_t scan_err = esp_wifi_scan_start(&wifi_scan_conf, true);
    if(scan_err != ESP_OK)
    {
        ESP_LOGI("SCAN ERROR", "Didn't manage to conduct scanning");
        return;
    }
    EventBits_t scan_bit = 0;
    ESP_LOGI("SCAN", "SCANNING");
    scan_bit = xEventGroupWaitBits(network_handle->network_config->network_events, WIFI_SCAN_COMPLETED, pdTRUE, pdTRUE, pdMS_TO_TICKS(15000));
    if((scan_bit & WIFI_SCAN_COMPLETED) != 0)
    {
        ESP_LOGI("SCAN", "sTILL SCANNING");
        uint16_t number_ap;
        esp_wifi_scan_get_ap_num(&number_ap);
        network_handle->wifi_sta_config->all_access_points = (wifi_ap_record_t*)heap_caps_malloc(number_ap*sizeof(wifi_ap_record_t), MALLOC_CAP_8BIT);
        esp_wifi_scan_get_ap_records(&number_ap, network_handle->wifi_sta_config->all_access_points);
        network_handle->wifi_sta_config->number_of_access_points = number_ap;
        esp_wifi_clear_ap_list();
    }

}

void send_network_scan(void* args);

void NETWORK_print_all_access_points(NETWORK_handle_t* network_handle)
{
    slated_message reply;
    reply.intention = WS_WIFI_SCAN_PRINT;
    reply.text = (char*)heap_caps_malloc(1024*sizeof(char), MALLOC_CAP_8BIT);
    if (network_handle->wifi_sta_config->all_access_points != NULL && network_handle->wifi_sta_config->number_of_access_points != 0)
    {
        char* ptr = reply.text;
        int global_len = 0;
        for(int i = 0; i<network_handle->wifi_sta_config->number_of_access_points; i++)
        {
            int len = snprintf(ptr, 1023 - global_len, "Network %d : %s\n\r", i+1, network_handle->wifi_sta_config->all_access_points[i].ssid);
            global_len += len;
            ptr += len;
        }
        *ptr = '\0';
        ESP_LOGI("SCAN", "%s", reply.text);
    }
    else
    {
        sprintf(reply.text, "Scan was aborted");
    }
    if(xQueueSend(network_handle->server_config->socket_message, &reply, 10) != pdTRUE)
    {
        heap_caps_free(reply.text);
        reply.text = NULL;
    }
    if(network_handle->server_config->http_server != NULL)
    {
        if(httpd_queue_work(network_handle->server_config->http_server, send_network_scan, (void*)network_handle) != ESP_OK)
        {
            if(xQueueReceive(network_handle->server_config->socket_message, &reply, 10) == pdTRUE)
            {
                heap_caps_free(reply.text);
            }
                
        }
    }
    
    else
    {
        if(xQueueReceive(network_handle->server_config->socket_message, &reply, 10) == pdTRUE)
        {
            
            heap_caps_free(reply.text);
        }
    }
}

BaseType_t NETWORK_config_wifi_station(NETWORK_handle_t* network_handle, uint8_t* ssid, uint8_t* bssid, char* password)
{
    wifi_sta_config_t station_configs = 
    {
        .bssid_set = 0
    };
    strncpy((char*)station_configs.password, password, 64*sizeof(uint8_t));
    strncpy((char*)station_configs.ssid, (char*)ssid, 32*sizeof(uint8_t));
    memcpy(station_configs.bssid, bssid, 6);
    strncpy(network_handle->wifi_sta_config->latest_ssid, (char*)ssid, 32*sizeof(uint8_t));
    wifi_config_t wifi_cfg = 
    {
        .sta = station_configs
    };
    network_handle->network_config->wifi_sta_config = wifi_cfg;
    esp_err_t err = esp_wifi_set_config(WIFI_IF_STA, &wifi_cfg);
    return err;
}




void mqtt_event_handler_func(void* event_handler_arg, esp_event_base_t event_base, int32_t event_id, void* event_data)
{
    ContextManager* casted_args = (ContextManager*)event_handler_arg;
    if(event_id == MQTT_EVENT_CONNECTED)
    {
        ESP_LOGI("MESSAGE", "CONNECTED TO MQTT SERVER");
        casted_args->logs_handle->logs_vars->enabled_mqtt_client_logs_display = 1;
        if(xSemaphoreTake(casted_args->network_handle->network_mqtt_vars->mqtt_flags_semaphore, 10))
        {
            casted_args->network_handle->network_mqtt_vars->mqtt_flags.mqtt_convey_enabled = 1; 
            /*if(casted_args->network_handle->network_mqtt_vars->mqtt_flags.mqtt_reconnect_to_broker == 1)
            {
                casted_args->network_handle->network_mqtt_vars->mqtt_flags.mqtt_reconnect_to_broker = 0;
                xEventGroupSetBits(casted_args->network_handle->network_mqtt_vars->mqtt_event_group, MQTT_RENEW_AFTER_BROKER_RECONNECT);
                logs_post_log(casted_args, LOGS_MQTT_BROKER_RECONNECT_COMPLETED);
            }*/
            xSemaphoreGive(casted_args->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
        }
        
        xTimerReset(casted_args->timer_handle->timer_vars->mqtt_logs_timer, 0);
        xEventGroupSetBits(casted_args->network_handle->network_mqtt_vars->mqtt_event_group, MQTT_BROKER_FIRST_CONNECTION|casted_args->network_handle->network_mqtt_vars->mqtt_event_bits_when_start);
    }
    if(event_id == MQTT_EVENT_PUBLISHED)
    {
        logs_post_log(casted_args, LOGS_MQTT_SENT);
    }
    if(event_id == MQTT_EVENT_SUBSCRIBED)
    {
        logs_post_log(casted_args, LOGS_MQTT_SUBSCRIBED);
    }
    if(event_id == MQTT_EVENT_DATA)
    {
        esp_mqtt_event_handle_t casted_event_data = (esp_mqtt_event_handle_t)event_data;
        if(strcmp(casted_event_data->topic, mqtt_manage_recv_topic) == 0)
        {
            int command_size = casted_event_data->data_len + 3;
            char* command = (char*)heap_caps_malloc(command_size, MALLOC_CAP_8BIT);
            memcpy(command, casted_event_data->data, casted_event_data->data_len);
            command[casted_event_data->data_len] = '\0';
            ESP_LOGI("MQTT", "GOT MESSAGE: %s", command);
            if(xQueueSend(casted_args->network_handle->network_mqtt_vars->mqtt_command_queue, &command, 10) != pdTRUE)
            {
                heap_caps_free(command);
            }
            else
                xEventGroupSetBits(casted_args->network_handle->network_mqtt_vars->mqtt_event_group, MQTT_RECEIVED_COMMAND);
        }
    }
    if(event_id == MQTT_EVENT_ERROR)
    {
        esp_mqtt_event_t* casted_event_data = (esp_mqtt_event_t*)event_data;
       /* casted_args->logs_handle->logs_vars->enabled_mqtt_client_logs_display = 0;
        xTimerStop(casted_args->timer_handle->timer_vars->mqtt_logs_timer, 0);
        if(xSemaphoreTake(casted_args->network_handle->network_mqtt_vars->mqtt_flags_semaphore, 10))
        {
            casted_args->network_handle->network_mqtt_vars->mqtt_flags.mqtt_convey_enabled = 0;
            xSemaphoreGive(casted_args->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
        }*/
        if(xSemaphoreTake(casted_args->network_handle->network_config->flags_semaphore, 10))
        {
            if(casted_args->network_handle->network_config->flags.is_sta_connected == 1 && 
                casted_args->network_handle->network_config->flags.if_switching_to_sta == 0 &&
                casted_args->network_handle->network_config->flags.if_switching_to_apsta == 0 &&
                casted_args->network_handle->network_config->flags.if_switching_to_null == 0 &&
                casted_args->network_handle->network_config->flags.if_switching_to_ap == 0)
            {
                xSemaphoreGive(casted_args->network_handle->network_config->flags_semaphore);
                if(casted_event_data->error_handle->error_type == MQTT_ERROR_TYPE_TCP_TRANSPORT)
                {
                    logs_post_log(casted_args, LOGS_MQTT_DISCONNECTED_DUE_TO_TLS);
                }
                else if(casted_event_data->error_handle->error_type == MQTT_ERROR_TYPE_CONNECTION_REFUSED)
                {
                    logs_post_log(casted_args, LOGS_MQTT_DISCONNECTED_DUE_TO_CONNECTION_REFUSE);
                }
                else if(casted_event_data->error_handle->error_type == MQTT_ERROR_TYPE_SUBSCRIBE_FAILED)
                {
                    logs_post_log(casted_args, LOGS_MQTT_CANT_SUBSCRIBE);
                }
                /*if(xSemaphoreTake(casted_args->network_handle->network_mqtt_vars->mqtt_flags_semaphore, 10))
                {
                    if(casted_args->network_handle->network_mqtt_vars->mqtt_flags.mqtt_reconnect_to_broker == 0)
                    {
                        casted_args->network_handle->network_mqtt_vars->mqtt_flags.mqtt_reconnect_to_broker = 1;
                        xEventGroupSetBits(casted_args->network_handle->network_mqtt_vars->mqtt_event_group, MQTT_STOP_DUE_TO_BROKER_DISCONNECT);
                    }
                    else if(casted_args->network_handle->network_mqtt_vars->mqtt_flags.mqtt_reconnect_to_broker == 1)
                    {
                        xEventGroupSetBits(casted_args->network_handle->network_mqtt_vars->mqtt_event_group, MQTT_STOP_DUE_TO_BROKER_DISCONNECT);
                    }
                    xSemaphoreGive(casted_args->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
                }*/
            }
            else 
                xSemaphoreGive(casted_args->network_handle->network_config->flags_semaphore);
        }
        
    }
    if(event_id == MQTT_EVENT_DISCONNECTED)
    {
        casted_args->logs_handle->logs_vars->enabled_mqtt_client_logs_display = 0;
        xTimerStop(casted_args->timer_handle->timer_vars->mqtt_logs_timer, 0);
        if(xSemaphoreTake(casted_args->network_handle->network_mqtt_vars->mqtt_flags_semaphore, 10))
        {
            casted_args->network_handle->network_mqtt_vars->mqtt_flags.mqtt_convey_enabled = 0;
            xSemaphoreGive(casted_args->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
        }
    }
    
}

void save_ledtrack_mode_in_nvs(ContextManager*, char*);

void NETWORK_mqtt_task(void* args)
{
    ContextManager* casted_args = (ContextManager*)args;
    casted_args->network_handle->network_mqtt_vars->mqtt_event_bits_when_start = 0;
    uint8_t esp_mac[6];
    esp_read_mac(esp_mac, ESP_MAC_WIFI_STA);
    char mac_str[13];
    snprintf(mac_str, sizeof(mac_str), "%02X%02X%02X%02X%02X%02X", 
    esp_mac[0], esp_mac[1], esp_mac[2], esp_mac[3], esp_mac[4], esp_mac[5]);
    if(casted_args->network_handle->network_mqtt_vars->mqtt_client == NULL)
    {
        esp_mqtt_client_config_t mqtt_client_config = 
        {
            .session.keepalive = 10,
            .session.disable_clean_session = true,
            .network.reconnect_timeout_ms = 10000,
            .network.timeout_ms = 3000,
            .network.disable_auto_reconnect = false,
            .broker = 
            {
                .address.uri = "mqtts://broker.hivemq.com:8883",
                .verification.certificate = "-----BEGIN CERTIFICATE-----\n"
                "MIIEkjCCA3qgAwIBAgITBn+USionzfP6wq4rAfkI7rnExjANBgkqhkiG9w0BAQsF\n"
                "ADCBmDELMAkGA1UEBhMCVVMxEDAOBgNVBAgTB0FyaXpvbmExEzARBgNVBAcTClNj\n"
                "b3R0c2RhbGUxJTAjBgNVBAoTHFN0YXJmaWVsZCBUZWNobm9sb2dpZXMsIEluYy4x\n"
                "OzA5BgNVBAMTMlN0YXJmaWVsZCBTZXJ2aWNlcyBSb290IENlcnRpZmljYXRlIEF1\n"
                "dGhvcml0eSAtIEcyMB4XDTE1MDUyNTEyMDAwMFoXDTM3MTIzMTAxMDAwMFowOTEL\n"
                "MAkGA1UEBhMCVVMxDzANBgNVBAoTBkFtYXpvbjEZMBcGA1UEAxMQQW1hem9uIFJv\n"
                "b3QgQ0EgMTCCASIwDQYJKoZIhvcNAQEBBQADggEPADCCAQoCggEBALJ4gHHKeNXj\n"
                "ca9HgFB0fW7Y14h29Jlo91ghYPl0hAEvrAIthtOgQ3pOsqTQNroBvo3bSMgHFzZM\n"
                "9O6II8c+6zf1tRn4SWiw3te5djgdYZ6k/oI2peVKVuRF4fn9tBb6dNqcmzU5L/qw\n"
                "IFAGbHrQgLKm+a/sRxmPUDgH3KKHOVj4utWp+UhnMJbulHheb4mjUcAwhmahRWa6\n"
                "VOujw5H5SNz/0egwLX0tdHA114gk957EWW67c4cX8jJGKLhD+rcdqsq08p8kDi1L\n"
                "93FcXmn/6pUCyziKrlA4b9v7LWIbxcceVOF34GfID5yHI9Y/QCB/IIDEgEw+OyQm\n"
                "jgSubJrIqg0CAwEAAaOCATEwggEtMA8GA1UdEwEB/wQFMAMBAf8wDgYDVR0PAQH/\n"
                "BAQDAgGGMB0GA1UdDgQWBBSEGMyFNOy8DJSULghZnMeyEE4KCDAfBgNVHSMEGDAW\n"
                "gBScXwDfqgHXMCs4iKK4bUqc8hGRgzB4BggrBgEFBQcBAQRsMGowLgYIKwYBBQUH\n"
                "MAGGImh0dHA6Ly9vY3NwLnJvb3RnMi5hbWF6b250cnVzdC5jb20wOAYIKwYBBQUH\n"
                "MAKGLGh0dHA6Ly9jcnQucm9vdGcyLmFtYXpvbnRydXN0LmNvbS9yb290ZzIuY2Vy\n"
                "MD0GA1UdHwQ2MDQwMqAwoC6GLGh0dHA6Ly9jcmwucm9vdGcyLmFtYXpvbnRydXN0\n"
                "LmNvbS9yb290ZzIuY3JsMBEGA1UdIAQKMAgwBgYEVR0gADANBgkqhkiG9w0BAQsF\n"
                "AAOCAQEAYjdCXLwQtT6LLOkMm2xF4gcAevnFWAu5CIw+7bMlPLVvUOTNNWqnkzSW\n"
                "MiGpSESrnO09tKpzbeR/FoCJbM8oAxiDR3mjEH4wW6w7sGDgd9QIpuEdfF7Au/ma\n"
                "eyKdpwAJfqxGF4PcnCZXmTA5YpaP7dreqsXMGz7KQ2hsVxa81Q4gLv7/wmpdLqBK\n"
                "bRRYh5TmOTFffHPLkIhqhBGWJ6bt2YFGpn6jcgAKUj6DiAdjd4lpFw85hdKrCEVN\n"
                "0FE6/V1dN2RMfjCyVSRCnTawXZwXgWHxyvkQAiSr6w10kY17RSlQOYiypok1JR4U\n"
                "akcjMS9cmvqtmg5iUaQqqcT5NJ0hGA==\n"
                "-----END CERTIFICATE-----\0"
            },
            .credentials = 
            {
                .client_id = "BuildingPulse"
            }
        };
        
        casted_args->network_handle->network_mqtt_vars->mqtt_client = esp_mqtt_client_init(&mqtt_client_config);
        esp_mqtt_client_register_event(casted_args->network_handle->network_mqtt_vars->mqtt_client, MQTT_EVENT_ANY, mqtt_event_handler_func, (void*)casted_args);
    }

    esp_mqtt_client_start(casted_args->network_handle->network_mqtt_vars->mqtt_client);
    casted_args->network_handle->network_mqtt_vars->mqtt_flags.mqtt_client_started = 1;
    casted_args->network_handle->network_mqtt_vars->mqtt_flags.mqtt_started = 1;
    xTimerReset(casted_args->timer_handle->timer_vars->mqtt_logs_timer, 0);
    EventBits_t mqtt_bits;
    
    while(1)
    {
        mqtt_bits = xEventGroupWaitBits(casted_args->network_handle->network_mqtt_vars->mqtt_event_group, 
            MQTT_BROKER_FIRST_CONNECTION|TIMER_MQTT_CONVEY_DATA|MQTT_SEND_LOGS|MQTT_RECEIVED_COMMAND|
            MQTT_SEND_COMMAND_REPLY/*|MQTT_RECONNECT_TO_BROKER|MQTT_STOP_DUE_TO_BROKER_DISCONNECT|MQTT_RENEW_AFTER_BROKER_RECONNECT*/|
            MQTT_TASK_DELETE|MQTT_PROCEED,
            pdTRUE, pdFALSE, portMAX_DELAY);
        if((mqtt_bits & MQTT_TASK_DELETE) != 0)
        {
            break;
        }
        if((mqtt_bits & MQTT_BROKER_FIRST_CONNECTION)!=0)
        {
            ESP_LOGI("MESSAGE", "CLIENT_ID : %s", mac_str);
            esp_mqtt_client_publish(casted_args->network_handle->network_mqtt_vars->mqtt_client, convey_data_topic, "Connected to MQTT Broker", 24, MQTT_QOS, true);
            int msg_id = esp_mqtt_client_subscribe_single(casted_args->network_handle->network_mqtt_vars->mqtt_client, mqtt_manage_recv_topic, MQTT_QOS);
            switch (msg_id)
            {
                case -1:
                {
                    ESP_LOGI("MQTT ERROR", "CAN'T SUBSCRIBE TOPIC");
                    break;
                }
                case -2:
                {
                    ESP_LOGI("MQTT ERROR", "FULL OUTBOX");
                    break;
                }
                default:
                {}
            }
        }
        if((mqtt_bits & MQTT_PROCEED) != 0)
        {
            esp_mqtt_client_start(casted_args->network_handle->network_mqtt_vars->mqtt_client);
            if(xSemaphoreTake(casted_args->network_handle->network_mqtt_vars->mqtt_flags_semaphore, 10))
            {   
                casted_args->network_handle->network_mqtt_vars->mqtt_flags.mqtt_client_started = 1;
                casted_args->network_handle->network_mqtt_vars->mqtt_flags.mqtt_started = 1;
                xSemaphoreGive(casted_args->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
            }
            xTimerReset(casted_args->timer_handle->timer_vars->mqtt_logs_timer, 0);
        }
        /*if((mqtt_bits & MQTT_RECONNECT_TO_BROKER) != 0)
        {
            if(xSemaphoreTake(casted_args->network_handle->network_mqtt_vars->mqtt_flags_semaphore, 10))
            {
                if(casted_args->network_handle->network_mqtt_vars->mqtt_flags.mqtt_client_started == 0)
                {
                    casted_args->network_handle->network_mqtt_vars->mqtt_flags.mqtt_client_started = 1;
                    esp_err_t err = esp_mqtt_client_start(casted_args->network_handle->network_mqtt_vars->mqtt_client);
                    xSemaphoreGive(casted_args->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
                    logs_post_log(casted_args, LOGS_MQTT_TRY_TO_RECONNECT_TO_BROKER);
                }
                else
                    xSemaphoreGive(casted_args->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
            }
            
        }
        else if((mqtt_bits & MQTT_STOP_DUE_TO_BROKER_DISCONNECT) != 0)
        {
            if(xSemaphoreTake(casted_args->timer_handle->timer_vars->mqtt_reconnect_semaphore, 0))
            {
                if(xSemaphoreTake(casted_args->network_handle->network_mqtt_vars->mqtt_flags_semaphore, 10))
                {
                    if(casted_args->network_handle->network_mqtt_vars->mqtt_flags.mqtt_client_started == 1)
                    {
                        casted_args->network_handle->network_mqtt_vars->mqtt_flags.mqtt_client_started = 0;
                        casted_args->logs_handle->logs_vars->enabled_mqtt_client_logs_display = 0;
                        esp_mqtt_client_stop(casted_args->network_handle->network_mqtt_vars->mqtt_client);
                        xTimerStop(casted_args->timer_handle->timer_vars->mqtt_logs_timer, 0);
                        char* message;
                        if(xQueueReceive(casted_args->network_handle->network_mqtt_vars->mqtt_message, &message, 10) == pdTRUE)
                        {
                            if(message != NULL)
                                heap_caps_free(message);
                        }
                        xQueueReset(casted_args->network_handle->network_mqtt_vars->mqtt_message);
                    }
                    xSemaphoreGive(casted_args->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
                }
                
                xTimerReset(casted_args->timer_handle->timer_vars->mqtt_reconnect_timer, 0);
            }
            else
                vTaskDelay(pdMS_TO_TICKS(1000));
        }
        if((mqtt_bits & MQTT_RENEW_AFTER_BROKER_RECONNECT) != 0)
        {
            esp_mqtt_client_publish(casted_args->network_handle->network_mqtt_vars->mqtt_client, convey_data_topic, "Reconnection to MQTT broker completed", 37, MQTT_QOS, true);
        }*/
        
        else if(xSemaphoreTake(casted_args->network_handle->network_mqtt_vars->mqtt_flags_semaphore, 10))
        {
            if(casted_args->network_handle->network_mqtt_vars->mqtt_flags.mqtt_convey_enabled == 0)
            {
                xSemaphoreGive(casted_args->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
                EventBits_t reset_bits = mqtt_bits & (TIMER_MQTT_CONVEY_DATA|MQTT_SEND_LOGS|MQTT_RECEIVED_COMMAND|MQTT_SEND_COMMAND_REPLY);
                xEventGroupSetBits(casted_args->network_handle->network_mqtt_vars->mqtt_event_group, reset_bits);
                vTaskDelay(3);
                continue;
            }
            xSemaphoreGive(casted_args->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
            if((mqtt_bits & TIMER_MQTT_CONVEY_DATA) != 0)
            {

                ESP_LOGI("MESSAGE", "DATA SENT");
                char data[64];
                int data_len = 0;
                char time_buffer[56];
                if(if_time_syncronized == true)
                {
                    time_t now;
                    struct tm timeinfo;
                    time(&now);
                    localtime_r(&now, &timeinfo);
                    strftime(time_buffer, 47, "%d-%m-%Y %H:%M:%S", &timeinfo);
                }
                else
                    sprintf(time_buffer, "TIME");
                data_len = sprintf(data, "%s : %d", time_buffer, casted_args->general->result_led_blynk_counter);
                esp_mqtt_client_publish(casted_args->network_handle->network_mqtt_vars->mqtt_client, convey_data_topic, data, data_len, MQTT_QOS, true);
                logs_post_log(casted_args, LOGS_MQTT_DATA_NEED_TO_SEND);
            }
            if((mqtt_bits & MQTT_SEND_LOGS) != 0)
            {
                char* text_buffer;
                if(xQueueReceive(casted_args->network_handle->network_mqtt_vars->mqtt_message, &text_buffer, 10) == pdTRUE)
                {
                    if(text_buffer != NULL)
                    {   
                        esp_mqtt_client_publish(casted_args->network_handle->network_mqtt_vars->mqtt_client, mqtt_logs_topic, text_buffer, strlen(text_buffer), MQTT_QOS, true);
                        logs_post_log(casted_args, LOGS_MQTT_LOGS_NEED_TO_SEND);
                        ESP_LOGI("MQTT", "%s", text_buffer);
                        heap_caps_free(text_buffer);
                    }
                    
                }
                else
                    esp_mqtt_client_publish(casted_args->network_handle->network_mqtt_vars->mqtt_client, mqtt_logs_topic, "Can't retrieve logs from the queue", 35, MQTT_QOS, true);
                
                ESP_LOGI("SENT", "LOGS ARE BEING SENDED VIA MQTT");
            }

            if((mqtt_bits & MQTT_RECEIVED_COMMAND) != 0)
            {
                char* command_ptr = NULL;
                if(xQueueReceive(casted_args->network_handle->network_mqtt_vars->mqtt_command_queue, &command_ptr, 10))
                {
                    ESP_LOGI("IN MQTT_RECEIVED_COMMAND", "%s", command_ptr);
                    if(command_ptr != NULL)
                    {
                        char partition[10];
                        char assignment[10];
                        int matched_symbs = sscanf(command_ptr, "bp -%9s --%9s", partition, assignment);
                        heap_caps_free(command_ptr);
                        if(matched_symbs == 2)
                        {
                            if(strcmp(partition, "wifimod") == 0)
                            {
                                if(strcmp(assignment, "sta") == 0)
                                {
                                    if(xSemaphoreTake(casted_args->network_handle->network_mqtt_vars->mqtt_flags_semaphore, 10) == pdTRUE)
                                    {
                                        casted_args->network_handle->network_mqtt_vars->mqtt_flags.mqtt_received_command = 1;
                                        xSemaphoreGive(casted_args->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
                                    }
                                    
                                    xEventGroupSetBits(casted_args->network_handle->network_config->network_events, WIFI_SWITCH_TO_STA_MODE);
                                }
                                else if(strcmp(assignment, "apsta") == 0)
                                {
                                    if(xSemaphoreTake(casted_args->network_handle->network_mqtt_vars->mqtt_flags_semaphore, 10) == pdTRUE)
                                    {
                                        casted_args->network_handle->network_mqtt_vars->mqtt_flags.mqtt_received_command = 1;
                                        xSemaphoreGive(casted_args->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
                                    }
                                    xEventGroupSetBits(casted_args->network_handle->network_config->network_events, WIFI_SWITCH_TO_APSTA_MODE);
                                }
                            }
                            else if(strcmp(partition, "ledtrack") == 0)
                            {
                                if(strcmp(assignment, "state") == 0)
                                {
                                    char message[21];
                                    *message = '\0';
                                    if((casted_args->sensor_handle->vars->trand & LOWER_BLYNK_MODE) != 0)
                                    {
                                        snprintf(message, 20, "STARTED & mode:lbm");
                                        
                                    }
                                    else if((casted_args->sensor_handle->vars->trand & UPPER_BLYNK_MODE) != 0)
                                    {
                                        snprintf(message, 20, "STARTED & mode:ubm");
                                        
                                    }
                                    
                                    else
                                    {
                                        int nvs_tracker_mode = get_ledtrack_mode_from_nvs(casted_args);
                                        if(nvs_tracker_mode == LOWER_BLYNK_MODE)
                                        {
                                            snprintf(message, 20, "SAVED mode:lbm");
                                        }
                                        else if(nvs_tracker_mode == UPPER_BLYNK_MODE)
                                        {
                                            snprintf(message, 20, "SAVED mode:ubm");
                                        }
                                        else if(nvs_tracker_mode == 0)
                                        {
                                            snprintf(message, 20, "SAVED mode:invalid");
                                        }
                                    }
                                    
                                    esp_mqtt_client_publish(casted_args->network_handle->network_mqtt_vars->mqtt_client, mqtt_manage_send_topic, message, strlen(message), MQTT_QOS, true);
                                }
                                else if(strstr(assignment, "start") == assignment)
                                {
                                    char mode[4];
                                    int matches = sscanf(assignment, "start:%3s", mode);
                                    mode[3] = '\0';
                                    if(matches == 1)
                                    {
                                        if(strcmp(mode, "lbm") == 0)
                                        {
                                            casted_args->sensor_handle->vars->trand = START|LOWER_BLYNK_MODE;
                                        }
                                        else if(strcmp(mode, "ubm") == 0)
                                        {
                                            casted_args->sensor_handle->vars->trand = START|UPPER_BLYNK_MODE;
                                        }
                                        save_ledtrack_mode_in_nvs(casted_args, mode);
                                    }
                                    else
                                    {
                                        uint8_t current_mode = get_ledtrack_mode_from_nvs(casted_args);
                                        if(current_mode != 0)
                                        {   
                                            casted_args->sensor_handle->vars->trand = START|current_mode;

                                        }
                                            
                                    }
                                }

                                else if(strcmp(assignment, "stop") == 0)
                                {
                                    casted_args->sensor_handle->vars->trand = 0;
                                    
                                }
                            }
                        }
                        else if(matched_symbs == 1)
                        {
                            if(strcmp(partition, "netstate") == 0)
                            {
                                char buffer[256];
                                get_state(casted_args, buffer, sizeof(buffer));
                                esp_mqtt_client_publish(casted_args->network_handle->network_mqtt_vars->mqtt_client, mqtt_manage_send_topic, buffer, strlen(buffer), MQTT_QOS, true);
                            }
                            if(strcmp(partition, "worktime") == 0)
                            {
                                char buffer[100];
                                int64_t time_since_boot = esp_timer_get_time()/1000000;
                                snprintf(buffer, 99, "worktime:%" PRId64, time_since_boot);
                                esp_mqtt_client_publish(casted_args->network_handle->network_mqtt_vars->mqtt_client, mqtt_manage_send_topic, buffer, strlen(buffer), MQTT_QOS, true);
                            }
                        }
                        
                    }
                    
                }
            }
            if((mqtt_bits & MQTT_SEND_COMMAND_REPLY) != 0)
            {
                uint8_t reply;
                if(xQueueReceive(casted_args->network_handle->network_mqtt_vars->mqtt_reply_queue, &reply, 10))
                {
                    switch(reply)
                    {
                        case CMD_REPLY_AP_START:
                        {
                            esp_mqtt_client_publish(casted_args->network_handle->network_mqtt_vars->mqtt_client, mqtt_manage_send_topic, "Server was launched", 19, MQTT_QOS, true);
                            break;
                        }
                        case CMD_REPLY_AP_STOP:
                        {
                            esp_mqtt_client_publish(casted_args->network_handle->network_mqtt_vars->mqtt_client, mqtt_manage_send_topic, "Server was stopped", 18, MQTT_QOS, true);
                            break;
                        }
                        case CMD_REPLY_AP_WAS_ALREADY_LAUNCHED:
                        {
                            esp_mqtt_client_publish(casted_args->network_handle->network_mqtt_vars->mqtt_client, mqtt_manage_send_topic, "Server was launched before", 26, MQTT_QOS, true);
                            break;
                        }
                        case CMD_REPLY_AP_WAS_ALREADY_STOPPED:
                        {
                            esp_mqtt_client_publish(casted_args->network_handle->network_mqtt_vars->mqtt_client, mqtt_manage_send_topic, "Server was stopped before", 25, MQTT_QOS, true);
                            break;
                        }
                    }
                }
                
            }
        }

        vTaskDelay(3);
        
    }
    casted_args->network_handle->network_mqtt_vars->mqtt_flags.mqtt_convey_enabled = 0;
    casted_args->logs_handle->logs_vars->enabled_mqtt_client_logs_display = 0;
    casted_args->network_handle->network_mqtt_vars->mqtt_flags.mqtt_started = 0;
    if(casted_args->network_handle->network_mqtt_vars->mqtt_flags.mqtt_reconnect_to_broker == 1)
    {
        casted_args->network_handle->network_mqtt_vars->mqtt_flags.mqtt_reconnect_to_broker = 0;
        if(xSemaphoreTake(casted_args->timer_handle->timer_vars->mqtt_reconnect_semaphore, 0) == pdFALSE)
        {
            xTimerStop(casted_args->timer_handle->timer_vars->mqtt_reconnect_timer, 0);
            xSemaphoreGive(casted_args->timer_handle->timer_vars->mqtt_reconnect_semaphore);
        }
        else
            xSemaphoreGive(casted_args->timer_handle->timer_vars->mqtt_reconnect_semaphore);
    }
    char* message;
    if(xQueueReceive(casted_args->network_handle->network_mqtt_vars->mqtt_message, &message, 10) == pdTRUE)
    {
        if(message != NULL)
            heap_caps_free(message);
    }

    char* command;
    while(xQueueReceive(casted_args->network_handle->network_mqtt_vars->mqtt_command_queue, &command, 10) == pdTRUE)
    {
        heap_caps_free(command);
    }

    xQueueReset(casted_args->network_handle->network_mqtt_vars->mqtt_reply_queue);
    casted_args->network_handle->network_mqtt_vars->mqtt_flags.mqtt_client_started = 0;
    xTimerStop(casted_args->timer_handle->timer_vars->mqtt_logs_timer, 0);
    esp_mqtt_client_unregister_event(casted_args->network_handle->network_mqtt_vars->mqtt_client, MQTT_EVENT_ANY, mqtt_event_handler_func);
    esp_mqtt_client_destroy(casted_args->network_handle->network_mqtt_vars->mqtt_client);
    casted_args->network_handle->network_mqtt_vars->mqtt_client = NULL;
    casted_args->network_handle->mqtt_task = NULL;
    logs_post_log(casted_args, LOGS_MQTT_RESOURCES_RELEASED);
    xEventGroupSetBits(casted_args->network_handle->network_mqtt_vars->mqtt_event_group, MQTT_TASK_WAS_DELETED);
    vTaskDelete(NULL);
}

void reply_network_connection(void*);

void NETWORK_connect_to_chosen_access_point(ContextManager* context)
{
    static char* buffer = NULL;
    if(xSemaphoreTake(context->network_handle->network_config->flags_semaphore, 10))
    {
        if(context->network_handle->network_config->flags.is_sta_connected == 1 && context->network_handle->network_config->flags.if_sta_switch_to_other_network == 0)
        {
            context->network_handle->network_config->flags.if_sta_switch_to_other_network = 1;
            xSemaphoreGive(context->network_handle->network_config->flags_semaphore);
            slated_message credentials;
            if(xQueueReceive(context->network_handle->server_config->socket_message, &credentials, 10) == pdTRUE)
            {
                if(credentials.intention == WS_FETCH_WIFI_CREDENTIALS)
                {
                    buffer = credentials.text;
                    if(buffer != NULL)
                    {
                        if(context->network_handle->mqtt_task != NULL)
                        {
                            xEventGroupClearBits(context->network_handle->network_mqtt_vars->mqtt_event_group, MQTT_TASK_WAS_DELETED);
                            xEventGroupSetBits(context->network_handle->network_mqtt_vars->mqtt_event_group, MQTT_TASK_DELETE);
                            EventBits_t bits = xEventGroupWaitBits(context->network_handle->network_mqtt_vars->mqtt_event_group, MQTT_TASK_WAS_DELETED, pdTRUE, pdTRUE, pdMS_TO_TICKS(7000));
                            if((bits & MQTT_TASK_WAS_DELETED) == 0 && context->network_handle->mqtt_task != NULL)
                            {
                                mqtt_destroy(context);
                                vTaskDelete(context->network_handle->mqtt_task);
                                context->network_handle->mqtt_task = NULL;
                            }
                            
                        }
                        esp_wifi_disconnect();
                    }
                    else
                    {
                        if(xSemaphoreTake(context->network_handle->network_config->flags_semaphore, 10))
                        {  
                            context->network_handle->network_config->flags.if_sta_switch_to_other_network = 0;
                            xSemaphoreGive(context->network_handle->network_config->flags_semaphore);
                        }
                    }
                }
            }
            
        }
        else if(context->network_handle->network_config->flags.is_sta_connected == 0)
        {
            xSemaphoreGive(context->network_handle->network_config->flags_semaphore);
            char num_str[64] = {0};
            char pwd_str[65];
            pwd_str[0] = '\0';
            int coincidence = 0;
            bool if_switched = false;
            slated_message credentials;
            if(buffer == NULL)
            {
                if(xQueueReceive(context->network_handle->server_config->socket_message, &credentials, 10) == pdTRUE)
                {
                    if(credentials.intention == WS_FETCH_WIFI_CREDENTIALS)
                    {
                        if(credentials.text != NULL)
                        {
                            coincidence = sscanf(credentials.text, "connect %63[^:]:%63s", num_str, pwd_str);
                            
                        }
                        
                    }
                    heap_caps_free(credentials.text);
                }
            }
            else
            {
                coincidence = sscanf(buffer, "connect %63[^:]:%63s", num_str, pwd_str);
                heap_caps_free(buffer);
                buffer = NULL;
            }
            
            int network_num = atoi(num_str);
            if(context->network_handle->wifi_sta_config->all_access_points != NULL)
            {
                wifi_ap_record_t connected_access_point = context->network_handle->wifi_sta_config->all_access_points[network_num-1];
            
                if(coincidence == 2)
                {
                    ESP_LOGI("MESSAGE", "Connection to network %s. Password: %s", connected_access_point.ssid, pwd_str);
                    
                }
                else if(coincidence == 1 && *pwd_str == '\0' && context->network_handle->wifi_sta_config->amount_of_nvs_stored > 0)
                {
                    nvs_handle_t nvs_wifi_handle;
                    esp_err_t nvs_err = nvs_open("WiFi", NVS_READONLY, &nvs_wifi_handle);
                    if(nvs_err == ESP_OK)
                    {
                        int nvs_order_num = NETWORK_find_net_in_NVS_list((char*)connected_access_point.ssid, connected_access_point.bssid, nvs_wifi_handle);
                        char pwd_key[16];
                        size_t pwd_size = 65;
                        snprintf(pwd_key, 15, "pwd%d", nvs_order_num);
                        nvs_get_str(nvs_wifi_handle, pwd_key, pwd_str, &pwd_size);
                        nvs_close(nvs_wifi_handle);
                    }
                }
                if(connected_access_point.rssi >= WIFI_CONNECT_SIGNAL_THERSHOLD)
                {

                    esp_err_t err = NETWORK_config_wifi_station(context->network_handle, connected_access_point.ssid, connected_access_point.bssid, pwd_str);
                    if(err == ESP_OK)
                        esp_wifi_connect();
                    else
                    {
                        if(xSemaphoreTake(context->network_handle->wifi_sta_config->wifi_error_semaphore, 10))
                        {
                            if(err == ESP_ERR_WIFI_STATE)
                                context->network_handle->wifi_sta_config->wifi_error = WIFI_REASON_CONNECTING_TO_OTHER_AP;
                            xSemaphoreGive(context->network_handle->wifi_sta_config->wifi_error_semaphore);
                        }
                            if(context->network_handle->server_config->http_server != NULL)
                                httpd_queue_work(context->network_handle->server_config->http_server, reply_network_connection, context->network_handle);
                    }
                }
                else
                {
                    if(xSemaphoreTake(context->network_handle->wifi_sta_config->wifi_error_semaphore, 10))
                    {
                        context->network_handle->wifi_sta_config->wifi_error = WIFI_REASON_LOW_RSSI_DURING_CONNECT;
                        xSemaphoreGive(context->network_handle->wifi_sta_config->wifi_error_semaphore);
                    }
                    if(context->network_handle->server_config->http_server != NULL)
                        httpd_queue_work(context->network_handle->server_config->http_server, reply_network_connection, context->network_handle);
                    if(if_switched == true)
                        ESP_ERROR_CHECK(esp_wifi_connect());
                }
            }
            
        }
        else
        {
            xSemaphoreGive(context->network_handle->network_config->flags_semaphore);
            
        }
            
    }
    
}

//tampered function for freeing session context data
/*esp_err_t open_session_func(httpd_handle_t hd, int sockfd)
{
    size_t sockfds_num;
    httpd_get_client_list(hd, &sockfds_num, NULL);
    if(sockfds_num > 7)
    {
        int sockfds[20];
        size_t max_allowed = 20;
        httpd_get_client_list(hd, &max_allowed, sockfds);
        for(int i = 0; i<sockfds_num; i++)
        {
            if(sockfds[i] != sockfd)
                httpd_sess_trigger_close(hd, sockfds[i]);
        }
    }
    return ESP_OK;
}*/

void free_ctx(void* ctx)
{}

esp_err_t index_uri_handler(httpd_req_t* recv)
{
    httpd_resp_set_type(recv, HTTPD_TYPE_TEXT);
    httpd_resp_send(recv, index_html, strlen(index_html));
    return ESP_OK;
}

void get_state(ContextManager* context, char* buffer, int size)
{
    char mid_buffer[256];
    int global_len = 0;
    if(xSemaphoreTake(context->network_handle->network_config->flags_semaphore, 10))
    {

        if(context->network_handle->network_config->flags.is_sta_connected == 1)
        {
            int len = snprintf(mid_buffer + global_len, sizeof(mid_buffer)-1-global_len, "connected to %s\n", context->network_handle->network_config->wifi_sta_config.sta.ssid);
            global_len += len;
            len = snprintf(mid_buffer + global_len, sizeof(mid_buffer)-1-global_len, "IP:" IPSTR "\n", IP2STR(&context->network_handle->wifi_sta_config->sta_ip_addr));
            global_len += len;
            int rssi;
            esp_wifi_sta_get_rssi(&rssi);
            len = snprintf(mid_buffer + global_len, sizeof(mid_buffer)-1-global_len, "RSSI: %d\n", rssi);
            global_len += len;
            if(xSemaphoreTake(context->network_handle->network_mqtt_vars->mqtt_flags_semaphore, 10))
            {
                if(context->network_handle->network_mqtt_vars->mqtt_flags.mqtt_convey_enabled == 1)
                {
                    xSemaphoreGive(context->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
                    if(sizeof(mid_buffer)-1-global_len > 0)
                    {
                        len = snprintf(mid_buffer + global_len, sizeof(mid_buffer)-1-global_len, "MQTT transfer enabled\n");
                        global_len += len;
                    }
                    
                }
                else
                {
                    xSemaphoreGive(context->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
                    if(sizeof(mid_buffer)-1-global_len > 0)
                    {
                        len = snprintf(mid_buffer + global_len, sizeof(mid_buffer)-1-global_len, "MQTT transfer disabled\n");
                        global_len += len;
                    }
                }
            }
        }
        else if(context->network_handle->network_config->flags.is_sta_connected == 0)
        {
            if(sizeof(mid_buffer)-1-global_len > 0)
            {
                int len = snprintf(mid_buffer + global_len, sizeof(mid_buffer)-1-global_len, "disconnected from any WLAN\n");
                global_len += len;
            }
        }
        if(context->network_handle->server_config->if_http_server_launched == true)
        {
            if(sizeof(mid_buffer)-1-global_len > 0)
            {
                int len = snprintf(mid_buffer + global_len, sizeof(mid_buffer)-1-global_len, "HTTP server is ON\n");
                global_len += len;
            }
            if(context->network_handle->network_config->flags.if_http_server_client_is_connected == 1 && sizeof(mid_buffer)-1-global_len > 0)
            {

                int len = snprintf(mid_buffer + global_len, sizeof(mid_buffer)-1-global_len, "Server client's IP: " IPSTR "\n", IP2STR(&context->network_handle->server_config->client_ip_addr));
                global_len += len;
            }
        }
        else if(context->network_handle->server_config->if_http_server_launched == false)
        {
            if(sizeof(mid_buffer)-1-global_len > 0)
            {
                int len = snprintf(mid_buffer + global_len, sizeof(mid_buffer)-1-global_len, "HTTP server is OFF\n");
                global_len += len;
            }
        }
        xSemaphoreGive(context->network_handle->network_config->flags_semaphore);
    }
    
    snprintf(buffer, size-1, "%s", mid_buffer);
}

esp_err_t connection_uri_handler(httpd_req_t* recv)
{
    ContextManager* casted_ctx = (ContextManager*)recv->user_ctx;
    if(recv->method == HTTP_GET)
    {
        int sockfd = httpd_req_to_sockfd(recv);
        httpd_sess_set_ctx(recv->handle, sockfd, (void*)casted_ctx, free_ctx);
        casted_ctx->network_handle->server_config->cnct_sess_sockfd = sockfd;
        ESP_LOGI("MESSAGE", "CONNECTION handshake went well");
        return ESP_OK;
    }
    httpd_ws_frame_t ws_packet = {0};
    memset(&ws_packet, 0, sizeof(httpd_ws_frame_t));
    esp_err_t receive_err = httpd_ws_recv_frame(recv, &ws_packet, 0);
    if(receive_err != ESP_OK)
    {
       return receive_err;
    }
    else if(ws_packet.len == 0)
    {
        return ESP_OK;
    }
    int buf_size = ws_packet.len + 1;
    ws_packet.payload = (uint8_t*)heap_caps_malloc(buf_size, MALLOC_CAP_8BIT|MALLOC_CAP_INTERNAL);
    memset(ws_packet.payload, 0, buf_size);
    httpd_ws_recv_frame(recv, &ws_packet, buf_size);
    ws_packet.payload[ws_packet.len] = '\0';
    if(ws_packet.type == HTTPD_WS_TYPE_TEXT && ws_packet.payload != NULL)
    {
        ESP_LOGI("MESSAGE", "%s", ws_packet.payload);
        
        if(xQueueSend(casted_ctx->network_handle->server_config->command_queue, (char*)&ws_packet.payload, 0) != pdTRUE)
            heap_caps_free(ws_packet.payload);
        else
        {
            casted_ctx->network_handle->server_config->number_of_commands_queued++;
            xEventGroupSetBits(casted_ctx->network_handle->server_config->server_events, HTTP_COMMAND_QUEUE_NEW_COMMAND);
        }
    }
    
    return ESP_OK;
}

void send_network_scan(void* args)
{
    
    NETWORK_handle_t* casted_args = (NETWORK_handle_t*)args;
    slated_message acquired_message;
    if(xQueueReceive(casted_args->server_config->socket_message, &acquired_message, 10) == pdTRUE)
    {
        if(acquired_message.intention == WS_WIFI_SCAN_PRINT)
        {
            httpd_ws_client_info_t client_info = httpd_ws_get_fd_info(casted_args->server_config->http_server, casted_args->server_config->cnct_sess_sockfd);
            if(client_info == HTTPD_WS_CLIENT_WEBSOCKET && acquired_message.text != NULL)
            {
                httpd_ws_frame_t cnct_ws_packet = {0};
                cnct_ws_packet.type = HTTPD_WS_TYPE_TEXT;
                cnct_ws_packet.payload = (uint8_t*)acquired_message.text;
                cnct_ws_packet.len = strlen(acquired_message.text);
                httpd_ws_send_frame_async(casted_args->server_config->http_server, casted_args->server_config->cnct_sess_sockfd, 
                &cnct_ws_packet);
            }
            
        }
        if(acquired_message.text != NULL)
            heap_caps_free(acquired_message.text);
        
    }
}

void reply_network_connection(void* args)
{
    NETWORK_handle_t* casted_args = (NETWORK_handle_t*)args;
    if(casted_args->server_config->cnct_sess_sockfd != -1)
    {
        httpd_ws_client_info_t client_info = httpd_ws_get_fd_info(casted_args->server_config->http_server, casted_args->server_config->cnct_sess_sockfd);
        if(client_info == HTTPD_WS_CLIENT_WEBSOCKET)
        {
            httpd_ws_frame_t reply_packet = {0};
            reply_packet.type = HTTPD_WS_TYPE_TEXT;
            if(xSemaphoreTake(casted_args->network_config->flags_semaphore, 10))
            {
                if(xSemaphoreTake(casted_args->wifi_sta_config->wifi_error_semaphore, 10))
                {
                    if(casted_args->wifi_sta_config->wifi_error == 0 && casted_args->network_config->flags.is_sta_connected == 1)
                    {
                        xSemaphoreGive(casted_args->network_config->flags_semaphore);
                        casted_args->wifi_sta_config->wifi_error = -1;
                        xSemaphoreGive(casted_args->wifi_sta_config->wifi_error_semaphore);
                        char reply_buf[256];
                        esp_netif_ip_info_t ip_info;
                        esp_netif_get_ip_info(casted_args->network_config->wifi_sta_if, &ip_info);
                        int reply_packet_len = sprintf(reply_buf, "Succesfully connected\n\rGiven IP : " IPSTR, IP2STR(&ip_info.ip));
                        reply_packet.len = reply_packet_len;
                        reply_packet.payload = (uint8_t*)reply_buf;
                        httpd_ws_send_frame_async(casted_args->server_config->http_server, casted_args->server_config->cnct_sess_sockfd, &reply_packet);
                    }
                    else
                    {
                        xSemaphoreGive(casted_args->network_config->flags_semaphore);
                        int8_t error = casted_args->wifi_sta_config->wifi_error;
                        xSemaphoreGive(casted_args->wifi_sta_config->wifi_error_semaphore);
                        char reply_buf[64];
                        int reply_packet_len = 0;
                        if(error == WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT)
                            reply_packet_len = sprintf(reply_buf, "Wrong password was entered");

                        else if(error == WIFI_REASON_AUTH_LEAVE || error == WIFI_REASON_ASSOC_LEAVE || error == WIFI_REASON_STA_LEAVING)
                        {
                            reply_packet_len = sprintf(reply_buf, "Voluntary disconnect completed");
                        }
                        else if(error == WIFI_REASON_ASSOC_TOOMANY)
                            reply_packet_len = sprintf(reply_buf, "AP's client limit exceeded");
                        
                        else if(error == WIFI_REASON_AUTH_EXPIRE)
                            reply_packet_len = sprintf(reply_buf, "Authentication timeout");
                        
                        else if(error == WIFI_REASON_NO_AP_FOUND)
                            reply_packet_len = sprintf(reply_buf, "No such access point was found");
                        
                        else if(error == WIFI_REASON_CONNECTION_FAIL)
                            reply_packet_len = sprintf(reply_buf, "Connection failed");

                        else if(error == WIFI_REASON_LOW_RSSI_DURING_CONNECT)
                            reply_packet_len = sprintf(reply_buf, "Connection rejected due to low RSSI");

                        else if(error == WIFI_REASON_CONNECTING_TO_OTHER_AP)
                            reply_packet_len = sprintf(reply_buf, "Station is already connecting to another AP");
                        
                        else
                            reply_packet_len = sprintf(reply_buf, "Error occured : %d", error);
                        reply_packet.len = reply_packet_len;
                        reply_packet.payload = (uint8_t*)reply_buf;
                        httpd_ws_send_frame_async(casted_args->server_config->http_server, casted_args->server_config->cnct_sess_sockfd, &reply_packet);
                    }
                    
                }

                else
                    xSemaphoreGive(casted_args->network_config->flags_semaphore);
            }
            
        }
            
    }
}

void http_server_send_network_state(void* args)
{
    ContextManager* casted_args = (ContextManager*)args;
    if(casted_args->network_handle->server_config->cnct_sess_sockfd != -1)
    {
        httpd_ws_client_info_t client_info = httpd_ws_get_fd_info(casted_args->network_handle->server_config->http_server, casted_args->network_handle->server_config->cnct_sess_sockfd);
        if(client_info == HTTPD_WS_CLIENT_WEBSOCKET)
        {
            char reply_buffer[256];
            get_state(casted_args, reply_buffer, sizeof(reply_buffer));
            httpd_ws_frame_t ws_packet = {0};
            ws_packet.type = HTTPD_WS_TYPE_TEXT;
            int packet_size = strlen(reply_buffer);
            ws_packet.len = packet_size;
            ws_packet.payload = (uint8_t*)reply_buffer;
            httpd_ws_send_frame_async(casted_args->network_handle->server_config->http_server, 
                casted_args->network_handle->server_config->cnct_sess_sockfd, &ws_packet);
        }
    }
    
}

typedef struct WS_ERASE_REPLY_TYPE
{
    ContextManager* context;
    BaseType_t if_erased;
} WS_ERASE_REPLY_TYPE;



void http_server_send_nvs_erase_reply(void* args)
{
    WS_ERASE_REPLY_TYPE* casted_args = (WS_ERASE_REPLY_TYPE*)args;
    ContextManager* context = casted_args->context;
    BaseType_t if_erased = casted_args->if_erased;
    httpd_ws_client_info_t client_info = httpd_ws_get_fd_info(context->network_handle->server_config->http_server, context->network_handle->server_config->cnct_sess_sockfd);
    if(client_info == HTTPD_WS_CLIENT_WEBSOCKET)
    {
        httpd_ws_frame_t ws_packet = {0};
        ws_packet.type = HTTPD_WS_TYPE_TEXT;
        char answer[40];
        if(if_erased == pdTRUE)
            snprintf(answer, sizeof(answer)-1, "Succesfully erased net from NVS list");
        else if(if_erased == pdFALSE)
            snprintf(answer, sizeof(answer)-1, "Didn't find this net in NVS list");
        ws_packet.payload = (uint8_t*)answer;
        ws_packet.len = strlen(answer);
        httpd_ws_send_frame_async(context->network_handle->server_config->http_server, context->network_handle->server_config->cnct_sess_sockfd, &ws_packet);
    }
    heap_caps_free(args);
}

void http_server_send_nvs_all_nets_reply(void* args)
{
    ContextManager* context = (ContextManager*)args;
    slated_message acquired_message;
    if(xQueueReceive(context->network_handle->server_config->socket_message, &acquired_message, 10) == pdTRUE)
    {
        if(acquired_message.intention == WS_ALL_NVS_NETS)
        {
            httpd_ws_client_info_t client_info = httpd_ws_get_fd_info(context->network_handle->server_config->http_server, context->network_handle->server_config->cnct_sess_sockfd);
            if(client_info == HTTPD_WS_CLIENT_WEBSOCKET && acquired_message.text != NULL)
            {
                httpd_ws_frame_t ws_packet = {0};
                ws_packet.type = HTTPD_WS_TYPE_TEXT;
                if(context->network_handle->wifi_sta_config->amount_of_nvs_stored == 0)
                {
                    char answer[] = "No networks stored in NVS";
                    ws_packet.payload = (uint8_t*)answer;
                    ws_packet.len = strlen(answer);
                }
                else if(context->network_handle->wifi_sta_config->amount_of_nvs_stored > 0)
                {
                    ws_packet.payload = (uint8_t*)acquired_message.text;
                    ws_packet.len = strlen(acquired_message.text);

                }
                httpd_ws_send_frame_async(context->network_handle->server_config->http_server,
                context->network_handle->server_config->cnct_sess_sockfd, &ws_packet);

            }
            
        }
        if(acquired_message.text != NULL)
            heap_caps_free(acquired_message.text);
        
    }
}

esp_err_t logs_display_uri_handler(httpd_req_t* recv)
{
    ContextManager* casted_ctx = (ContextManager*)recv->user_ctx;
    if(recv->method == HTTP_GET)
    {
        int sockfd = httpd_req_to_sockfd(recv);
        casted_ctx->network_handle->server_config->logs_sess_sockfd = sockfd;
        httpd_sess_set_ctx(recv->handle, sockfd, (void*)casted_ctx, free_ctx);
        ESP_LOGI("MESSAGE", "LOGS handshake went well");
        return ESP_OK;
    }
    httpd_ws_frame_t ws_packet = {0};
    memset(&ws_packet, 0, sizeof(httpd_ws_frame_t));
    esp_err_t recv_packet = httpd_ws_recv_frame(recv, &ws_packet, 0);
    if(recv_packet != ESP_OK)
    {
        return recv_packet;
    }
    else if(ws_packet.len == 0)
    {
        return ESP_OK;
    }
    else if(ws_packet.type == HTTPD_WS_TYPE_CLOSE)
    {
        return ESP_FAIL;
    }
    int ws_packet_len = ws_packet.len + 1;
    ws_packet.payload = (uint8_t*)malloc(ws_packet_len);
    httpd_ws_recv_frame(recv, &ws_packet, ws_packet_len);
    ws_packet.payload[ws_packet.len] = '\0';
    if(ws_packet.type == HTTPD_WS_TYPE_TEXT && ws_packet.payload != NULL)
    {
        ESP_LOGI("MESSAGE", "%s", ws_packet.payload);
        if(strcmp((char*)ws_packet.payload, "start") == 0)
        {
            casted_ctx->logs_handle->logs_vars->enabled_ws_client_logs_display = 1;
            logs_post_log(casted_ctx, LOGS_ENABLE_WS_READING);
        }
    }
    free(ws_packet.payload);
    return ESP_OK;
}

void send_logs_to_ws_client(void* args)
{
    ContextManager* casted_args = (ContextManager*)args;
    char buffer[1024];
    buffer[0] = '\0';
    slated_message message;
    message.text = NULL;
    if(xQueueReceive(casted_args->network_handle->server_config->socket_message, &message, 10))
    {
        if(message.intention == WS_SEND_LOGS)
        {
            if(message.text != NULL)
            {
                sprintf(buffer, "%s", message.text);
                
            }
        }
        heap_caps_free(message.text);
        
    }
    else if(message.text == NULL)
    {
        sprintf(buffer, "Mistake occured while sending logs");
    }
        
    httpd_ws_client_info_t client_info = httpd_ws_get_fd_info(casted_args->network_handle->server_config->http_server, casted_args->network_handle->server_config->logs_sess_sockfd);
    if(client_info == HTTPD_WS_CLIENT_WEBSOCKET && *buffer != '\0')
    {
        httpd_ws_frame_t ws_packet = {0};
        memset((void*)&ws_packet, 0, sizeof(httpd_ws_frame_t));
        ws_packet.type = HTTPD_WS_TYPE_TEXT;
        ws_packet.len = strlen(buffer);
        ws_packet.payload = (uint8_t*)buffer;
        httpd_ws_send_frame_async(casted_args->network_handle->server_config->http_server, casted_args->network_handle->server_config->logs_sess_sockfd, &ws_packet);
    }
}

void session_close_handler(httpd_handle_t hd, int sockfd)
{
    ContextManager* user_ctx = (ContextManager*)httpd_sess_get_ctx(hd, sockfd);
    if(user_ctx != NULL)
    {
        if(sockfd == user_ctx->network_handle->server_config->cnct_sess_sockfd)
        {
            logs_post_log(user_ctx, LOGS_WS_CONNECTION_SESSION_CLOSED);
            user_ctx->network_handle->server_config->cnct_sess_sockfd = -1;
        }
        if(sockfd == user_ctx->network_handle->server_config->logs_sess_sockfd)
        {
            logs_post_log(user_ctx, LOGS_WS_LOGS_SESSION_CLOSED);
            user_ctx->network_handle->server_config->logs_sess_sockfd = -1;
        }
        if(xSemaphoreTake(user_ctx->network_handle->network_config->flags_semaphore, 10))
        {
            if(user_ctx->network_handle->network_config->flags.if_switching_to_apsta != 0 || 
                user_ctx->network_handle->network_config->flags.if_switching_to_ap != 0 ||
                user_ctx->network_handle->network_config->flags.if_switching_to_sta != 0 ||
                user_ctx->network_handle->network_config->flags.if_switching_to_null != 0)
                xEventGroupSetBits(user_ctx->network_handle->server_config->server_events, HTTP_SESSION_CLOSED);
            xSemaphoreGive(user_ctx->network_handle->network_config->flags_semaphore);
        }
    }
    close(sockfd);
}

struct CLOSING_FRAME_TYPE
{
    httpd_handle_t hd;
    int sockfd;
    char stop_payload[30];
};

void ws_send_closing_frame_when_switching_mode(void* args)
{
    struct CLOSING_FRAME_TYPE* casted_args = (struct CLOSING_FRAME_TYPE*)args;
    httpd_handle_t hd = casted_args->hd;
    int sockfd = casted_args->sockfd;
    httpd_ws_client_info_t client_info = httpd_ws_get_fd_info(hd, sockfd);
    if(client_info == HTTPD_WS_CLIENT_WEBSOCKET)
    {
        ESP_LOGI("CLOSING HTTP SERVER", "MESSAGE IS SENT" );
        httpd_ws_frame_t ws_packet = {0};
        ws_packet.len = strlen(casted_args->stop_payload);
        ws_packet.type = HTTPD_WS_TYPE_TEXT;
        ws_packet.payload = (uint8_t*)casted_args->stop_payload;
        httpd_ws_send_frame_async(hd, sockfd, &ws_packet);
    }
    heap_caps_free(args);
}

esp_err_t http_server_error_handler(httpd_req_t *req, httpd_err_code_t error)
{
    if(error == HTTPD_404_NOT_FOUND)
    {
        size_t amount_clients = 20;
        int client_sockfds[20];
        httpd_get_client_list(req->handle, &amount_clients, client_sockfds);
        if(amount_clients < 2 || strcmp(req->uri, "/redirect") == 0 || strcmp(req->uri, "/") == 0)
        {
            httpd_resp_set_status(req, "302 Found");
            char link[60];
            snprintf(link, sizeof(link)-1, "http://" IPSTR "/index.html", IP2STR(&current_ap_ip));
            httpd_resp_set_hdr(req, "Location", link);
            httpd_resp_send(req, NULL, 0);
        }
        else
        {
            httpd_resp_set_status(req, "200 OK");
            httpd_resp_send(req, NULL, 0);
        }
        return ESP_OK;
    }
    return ESP_FAIL;
}

esp_err_t msft_connecttest_uri_handler(httpd_req_t* recv)
{
    httpd_resp_set_status(recv, "302 Found");
    char link[60];
    snprintf(link, sizeof(link)-1, "http://" IPSTR "/index.html", IP2STR(&current_ap_ip));
    httpd_resp_set_hdr(recv, "Location", link);
    httpd_resp_send(recv, NULL, 0);
    return ESP_OK;
}

esp_err_t generate_204_uri_handler(httpd_req_t* recv)
{
    httpd_resp_set_status(recv, "302 Found");
    char link[60];
    snprintf(link, sizeof(link)-1, "http://" IPSTR "/index.html", IP2STR(&current_ap_ip));
    httpd_resp_set_hdr(recv, "Location", link);
    httpd_resp_send(recv, NULL, 0);
    return ESP_OK;
}

void NETWORK_server_operation_task(void* args);

void NETWORK_launch_http_server(ContextManager* context)
{
    if(context->network_handle->server_config->http_server == NULL)
    {
        httpd_config_t http_server_config = HTTPD_DEFAULT_CONFIG();
        http_server_config.close_fn = session_close_handler;
        http_server_config.core_id = 1;
        http_server_config.max_open_sockets = 9;
        http_server_config.max_uri_handlers = 9;
        http_server_config.lru_purge_enable = true;
        httpd_start(&context->network_handle->server_config->http_server, &http_server_config);
        httpd_uri_t index_uri = 
        {
            .method = HTTP_GET,
            .uri = "/index.html",
            .user_ctx = NULL,
            .handler = index_uri_handler
        };
        httpd_uri_t msft_connecttest_uri = 
        {
            .method = HTTP_GET,
            .uri = "/connecttest.txt",
            .user_ctx = NULL,
            .handler = msft_connecttest_uri_handler
        };
        httpd_uri_t generate_204_uri = 
        {
            .method = HTTP_GET,
            .uri = "/generate_204",
            .user_ctx = NULL,
            .handler = generate_204_uri_handler
        };
        httpd_uri_t slash_uri =
        {
            .method = HTTP_GET,
            .uri = "/",
            .user_ctx = NULL,
            .handler = generate_204_uri_handler
        };
        httpd_uri_t favicon_uri =
        {
            .method = HTTP_GET,
            .uri = "/favicon.ico",
            .user_ctx = NULL,
            .handler = generate_204_uri_handler
        };
        httpd_uri_t gen_204_uri = 
        {
            .method = HTTP_GET,
            .uri = "/gen_204",
            .user_ctx = NULL,
            .handler = generate_204_uri_handler
        };
        httpd_uri_t connection_uri = 
        {
            .method = HTTP_GET,
            .uri = "/connection",
            .user_ctx = (void*)context,
            .handler = connection_uri_handler,
            .is_websocket = true
            
        };
        httpd_uri_t logs_display_uri = 
        {
            .method = HTTP_GET,
            .uri = "/logs",
            .user_ctx = (void*)context,
            .handler = logs_display_uri_handler,
            .is_websocket = true
        };
        
        
        httpd_register_uri_handler(context->network_handle->server_config->http_server, &index_uri);
        httpd_register_uri_handler(context->network_handle->server_config->http_server, &msft_connecttest_uri);
        httpd_register_uri_handler(context->network_handle->server_config->http_server, &connection_uri);
        httpd_register_uri_handler(context->network_handle->server_config->http_server, &logs_display_uri);
        httpd_register_uri_handler(context->network_handle->server_config->http_server, &generate_204_uri);
        httpd_register_uri_handler(context->network_handle->server_config->http_server, &gen_204_uri);
        httpd_register_uri_handler(context->network_handle->server_config->http_server, &slash_uri);
        httpd_register_uri_handler(context->network_handle->server_config->http_server, &favicon_uri);
        httpd_register_err_handler(context->network_handle->server_config->http_server, HTTPD_404_NOT_FOUND, http_server_error_handler);
    }
}

void NETWORK_stop_http_server(ContextManager* context)
{
    httpd_unregister_uri_handler(context->network_handle->server_config->http_server, "/index.html", HTTP_GET);
    httpd_unregister_uri_handler(context->network_handle->server_config->http_server, "/connecttest.txt", HTTP_GET);
    httpd_unregister_uri_handler(context->network_handle->server_config->http_server, "/connection", HTTP_GET);
    httpd_unregister_uri_handler(context->network_handle->server_config->http_server, "/logs", HTTP_GET);
    httpd_stop(context->network_handle->server_config->http_server);
}

void NETWORK_shutdown_check(ContextManager* context)
{
    
    context->network_handle->network_config->flags.if_connecting_via_nvs_creds = 0;
    context->network_handle->network_config->flags.if_http_server_client_is_connected = 0;
    context->network_handle->network_config->flags.if_in_ap = 0;
    context->network_handle->network_config->flags.if_in_sta = 0;
    context->network_handle->network_config->flags.if_in_steady_state = 0;
    context->network_handle->network_config->flags.if_sta_switch_to_other_network = 0;
    context->network_handle->network_config->flags.if_switching_allowed = 0;
    context->network_handle->network_config->flags.is_sta_connected = 0;
    context->network_handle->network_config->switching_flags.if_in_steady_state = 0;
    context->network_handle->network_config->switching_flags.if_switching_allowed = 0;
    context->network_handle->server_config->if_http_server_launched = false;
    context->network_handle->network_mqtt_vars->mqtt_flags.mqtt_client_started = 0;
    context->network_handle->network_mqtt_vars->mqtt_flags.mqtt_convey_enabled = 0;
    context->network_handle->network_mqtt_vars->mqtt_flags.mqtt_reconnect_to_broker = 0;
    context->network_handle->network_mqtt_vars->mqtt_flags.mqtt_started = 0;
    if(xSemaphoreTake(context->timer_handle->timer_vars->mqtt_reconnect_semaphore, 0) == pdFALSE)
        xSemaphoreGive(context->timer_handle->timer_vars->mqtt_reconnect_semaphore);
    else 
        xSemaphoreGive(context->timer_handle->timer_vars->mqtt_reconnect_semaphore);
    if(xSemaphoreTake(context->network_handle->network_config->flags_semaphore, 0) == pdFALSE)
        xSemaphoreGive(context->network_handle->network_config->flags_semaphore);
    else 
        xSemaphoreGive(context->network_handle->network_config->flags_semaphore);
    if(xSemaphoreTake(context->network_handle->network_mqtt_vars->mqtt_flags_semaphore, 0) == pdFALSE)
        xSemaphoreGive(context->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
    else 
        xSemaphoreGive(context->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
    if(xSemaphoreTake(context->network_handle->wifi_sta_config->wifi_error_semaphore, 0) == pdFALSE)
        xSemaphoreGive(context->network_handle->wifi_sta_config->wifi_error_semaphore);
    else
        xSemaphoreGive(context->network_handle->wifi_sta_config->wifi_error_semaphore);
    xEventGroupClearBits(context->network_handle->network_config->network_events, WIFI_CONNECTED|WIFI_DISCONNECTED|WIFI_SOFT_DISCONNECTION|NETWORK_NVS_ERASE_NET|
        NETWORK_NVS_SHOW_ALL_NETS|WIFI_STA_TRY_CONNECT_TO_AP);
    xEventGroupClearBits(context->network_handle->server_config->server_events, HTTP_ASK_TO_SCAN_NETWORK|
        HTTP_GOT_WIFI_CREDENTIALS|HTTP_NETWORK_GET_STATE|HTTP_COMMAND_QUEUE_NEW_COMMAND);
    xEventGroupClearBits(context->network_handle->network_mqtt_vars->mqtt_event_group,  MQTT_BROKER_FIRST_CONNECTION|TIMER_MQTT_CONVEY_DATA|MQTT_SEND_LOGS|MQTT_RECEIVED_COMMAND|
        MQTT_RECONNECT_TO_BROKER|MQTT_STOP_DUE_TO_BROKER_DISCONNECT|MQTT_RENEW_AFTER_BROKER_RECONNECT|
        MQTT_TASK_DELETE|MQTT_PROCEED);
}

void NETWORK_switch_to_APSTA_mode(ContextManager* context)
{
    bool if_sta_is_on = uxSemaphoreGetCount(context->network_handle->network_config->sta_semaphore);
    bool if_server_is_on = uxSemaphoreGetCount(context->network_handle->network_config->server_semaphore);

    if(if_sta_is_on != 0 || if_server_is_on != 0)
    {
        xTimerStop(context->timer_handle->timer_vars->mqtt_logs_timer, 0);
        xTimerStop(context->timer_handle->timer_vars->mqtt_reconnect_timer, 0);
        if(xSemaphoreTake(context->timer_handle->timer_vars->mqtt_reconnect_semaphore, 0) == pdFALSE)
            xSemaphoreGive(context->timer_handle->timer_vars->mqtt_reconnect_semaphore);
        else 
            xSemaphoreGive(context->timer_handle->timer_vars->mqtt_reconnect_semaphore);
        if(xSemaphoreTake(context->network_handle->network_config->flags_semaphore, 0) == pdFALSE)
            xSemaphoreGive(context->network_handle->network_config->flags_semaphore);
        else 
            xSemaphoreGive(context->network_handle->network_config->flags_semaphore);
        if(xSemaphoreTake(context->network_handle->network_mqtt_vars->mqtt_flags_semaphore, 0) == pdFALSE)
            xSemaphoreGive(context->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
        else 
            xSemaphoreGive(context->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
        if(xSemaphoreTake(context->network_handle->wifi_sta_config->wifi_error_semaphore, 0) == pdFALSE)
            xSemaphoreGive(context->network_handle->wifi_sta_config->wifi_error_semaphore);
        else
            xSemaphoreGive(context->network_handle->wifi_sta_config->wifi_error_semaphore);
        if(context->network_handle->network_interface_operation_task != NULL)
        {
            xEventGroupClearBits(context->network_handle->network_config->network_events, INTERFACE_OPERATION_TASK_WAS_DELETED);
            xEventGroupSetBits(context->network_handle->network_config->network_events, INTERFACE_OPERATION_TASK_DELETE);
            EventBits_t bits = xEventGroupWaitBits(context->network_handle->network_config->network_events, INTERFACE_OPERATION_TASK_WAS_DELETED, pdTRUE, pdTRUE, pdMS_TO_TICKS(5000));
            if((bits & INTERFACE_OPERATION_TASK_WAS_DELETED) == 0 && context->network_handle->network_interface_operation_task != NULL)
            {
                esp_task_wdt_delete(context->network_handle->network_interface_operation_task);
                vTaskDelete(context->network_handle->network_interface_operation_task);
                context->network_handle->network_interface_operation_task = NULL;
            }
            
        }
        if(context->network_handle->server_operation_task != NULL)
        {
            xEventGroupClearBits(context->network_handle->server_config->server_events, SERVER_OPERATION_TASK_WAS_DELETED);
            xEventGroupSetBits(context->network_handle->server_config->server_events, SERVER_OPERATION_TASK_DELETE);
            EventBits_t bits = xEventGroupWaitBits(context->network_handle->server_config->server_events, SERVER_OPERATION_TASK_WAS_DELETED, pdTRUE, pdTRUE, pdMS_TO_TICKS(5000));
            if((bits & SERVER_OPERATION_TASK_WAS_DELETED) == 0 && context->network_handle->server_operation_task != NULL)
            {
                
                esp_task_wdt_delete(context->network_handle->server_operation_task);
                vTaskDelete(context->network_handle->server_operation_task);
                context->network_handle->server_operation_task = NULL;
                char* command;
                while(xQueueReceive(context->network_handle->server_config->command_queue, &command, 10) == pdTRUE)
                {
                    heap_caps_free(command);
                }
                context->network_handle->server_config->number_of_commands_queued = 0;
            }
            
        }
        if(context->network_handle->mqtt_task != NULL)
        {
            xEventGroupClearBits(context->network_handle->network_mqtt_vars->mqtt_event_group, MQTT_TASK_WAS_DELETED);
            xEventGroupSetBits(context->network_handle->network_mqtt_vars->mqtt_event_group, MQTT_TASK_DELETE);
            EventBits_t bits = xEventGroupWaitBits(context->network_handle->network_mqtt_vars->mqtt_event_group, MQTT_TASK_WAS_DELETED, pdTRUE, pdTRUE, pdMS_TO_TICKS(7000));
            if((bits & MQTT_TASK_WAS_DELETED) == 0 && context->network_handle->mqtt_task != NULL)
            {
                
                vTaskDelete(context->network_handle->mqtt_task);
                context->network_handle->mqtt_task = NULL;
                mqtt_destroy(context);
            }
            
        }
        
        if(context->network_handle->wifi_sta_config->all_access_points != NULL)
        {
            heap_caps_free(context->network_handle->wifi_sta_config->all_access_points);
            context->network_handle->wifi_sta_config->all_access_points = NULL;
            context->network_handle->wifi_sta_config->number_of_access_points = 0;
        }
       
        context->network_handle->network_config->flags.if_switching_allowed = 0;
        context->network_handle->network_config->flags.if_in_steady_state = 0;
        context->network_handle->network_config->switching_flags.if_switching_allowed = 0;
        context->network_handle->network_config->switching_flags.if_in_steady_state = 0;
        context->network_handle->network_config->flags.if_switching_to_apsta = 1;
        context->network_handle->wifi_sta_config->number_of_reconnections_done = 0;
        context->network_handle->network_config->flags.if_save_network_settings_for_switching = context->network_handle->network_config->flags.is_sta_connected;

        if(context->network_handle->network_config->flags.if_sta_reconnecting == 1)
        {
            context->network_handle->network_config->flags.if_sta_reconnecting = 0;
            xTimerStop(context->timer_handle->timer_vars->wifi_reconnect_timer, 0);
        }
            
        if(context->network_handle->network_config->flags.if_server_is_on != 0 || 
            context->network_handle->network_config->flags.if_sta_is_on != 0)
        {
            ESP_LOGI("TO APSTA", "SWITCHING");
            if(context->network_handle->server_config->http_server != NULL)
            {
                
                int sockfd = -1;
                if(context->network_handle->server_config->cnct_sess_sockfd != -1)
                    sockfd = context->network_handle->server_config->cnct_sess_sockfd;

                else if(context->network_handle->server_config->logs_sess_sockfd != -1)
                    sockfd = context->network_handle->server_config->logs_sess_sockfd;

                if(sockfd != -1)
                {
                    struct CLOSING_FRAME_TYPE* var = (struct CLOSING_FRAME_TYPE*)heap_caps_malloc(sizeof(struct CLOSING_FRAME_TYPE), MALLOC_CAP_8BIT);
                    var->hd = context->network_handle->server_config->http_server;
                    var->sockfd = sockfd;
                    snprintf(var->stop_payload, 29, "Switching to APSTA mode");
                    httpd_queue_work(context->network_handle->server_config->http_server, ws_send_closing_frame_when_switching_mode, (void*)var);
                    httpd_sess_trigger_close(context->network_handle->server_config->http_server, sockfd);
                    xEventGroupWaitBits(context->network_handle->server_config->server_events, HTTP_SESSION_CLOSED, pdTRUE, pdTRUE, pdMS_TO_TICKS(5000));
                }
                context->network_handle->server_config->cnct_sess_sockfd = -1;
                context->network_handle->server_config->logs_sess_sockfd = -1;
                NETWORK_stop_http_server(context);
                xEventGroupWaitBits(context->network_handle->server_config->server_events, HTTP_SERVER_STOPPED, pdTRUE, pdTRUE, pdMS_TO_TICKS(5000));
                
            }
            if(context->network_handle->network_config->flags.if_save_network_settings_for_switching == 1)
            {
                wifi_second_chan_t second;
                esp_wifi_get_channel(&context->network_handle->network_config->prev_sta_channel, &second);
            }
            
            ESP_LOGI("MESSAGE", "TURNING OFF AP");
            if(context->network_handle->network_config->flags.if_http_server_client_is_connected == 1)
            {
                esp_wifi_deauth_sta(0);
                xEventGroupWaitBits(context->network_handle->network_config->network_events, WIFI_AP_DEAUTH_COMPLETED, pdTRUE, pdTRUE, pdMS_TO_TICKS(5000));
                esp_wifi_stop();
            }
            else
            {
                ESP_LOGI("APSTA", "STOPIING WIFI");
                esp_wifi_stop();
            }
            
        }
        else
            xEventGroupSetBits(context->network_handle->network_config->network_events, WIFI_SWITCH_MODE_AND_START);
        
        NETWORK_shutdown_check(context);
    
    }
    
    else
    {
        if(xSemaphoreTake(context->network_handle->network_mqtt_vars->mqtt_flags_semaphore, 10))
        {
            if(context->network_handle->network_mqtt_vars->mqtt_flags.mqtt_received_command == 1)
            {
                context->network_handle->network_mqtt_vars->mqtt_flags.mqtt_received_command = 0;
                xSemaphoreGive(context->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
                uint8_t reply = CMD_REPLY_AP_WAS_ALREADY_LAUNCHED;
                xQueueSend(context->network_handle->network_mqtt_vars->mqtt_reply_queue, &reply, 10);
                xEventGroupSetBits(context->network_handle->network_mqtt_vars->mqtt_event_group, MQTT_SEND_COMMAND_REPLY);
            }
            else
                xSemaphoreGive(context->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
        }
        ESP_LOGI("MESSAGE", "APSTA was already set");
    }
        
    

}

void NETWORK_switch_to_STA_mode(ContextManager* context)
{
    bool if_sta_is_on = uxSemaphoreGetCount(context->network_handle->network_config->sta_semaphore);
    bool if_server_is_on = uxSemaphoreGetCount(context->network_handle->network_config->server_semaphore);
    if(if_server_is_on == 0 || if_sta_is_on != 0)
    {
        xTimerStop(context->timer_handle->timer_vars->mqtt_logs_timer, 0);
        xTimerStop(context->timer_handle->timer_vars->mqtt_reconnect_timer, 0);
        xTimerStop(context->timer_handle->timer_vars->wifi_ap_switch_off_timer, 0);
        if(xSemaphoreTake(context->timer_handle->timer_vars->mqtt_reconnect_semaphore, 0) == pdFALSE)
            xSemaphoreGive(context->timer_handle->timer_vars->mqtt_reconnect_semaphore);
        else 
            xSemaphoreGive(context->timer_handle->timer_vars->mqtt_reconnect_semaphore);
        if(xSemaphoreTake(context->network_handle->network_config->flags_semaphore, 0) == pdFALSE)
            xSemaphoreGive(context->network_handle->network_config->flags_semaphore);
        else 
            xSemaphoreGive(context->network_handle->network_config->flags_semaphore);
        if(xSemaphoreTake(context->network_handle->network_mqtt_vars->mqtt_flags_semaphore, 0) == pdFALSE)
            xSemaphoreGive(context->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
        else 
            xSemaphoreGive(context->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
        if(xSemaphoreTake(context->network_handle->wifi_sta_config->wifi_error_semaphore, 0) == pdFALSE)
            xSemaphoreGive(context->network_handle->wifi_sta_config->wifi_error_semaphore);
        else
            xSemaphoreGive(context->network_handle->wifi_sta_config->wifi_error_semaphore);
        if(context->network_handle->network_interface_operation_task != NULL)
        {
            xEventGroupClearBits(context->network_handle->network_config->network_events, INTERFACE_OPERATION_TASK_WAS_DELETED);
            xEventGroupSetBits(context->network_handle->network_config->network_events, INTERFACE_OPERATION_TASK_DELETE);
            EventBits_t bits = xEventGroupWaitBits(context->network_handle->network_config->network_events, INTERFACE_OPERATION_TASK_WAS_DELETED, pdTRUE, pdTRUE, pdMS_TO_TICKS(5000));
            if((bits & INTERFACE_OPERATION_TASK_WAS_DELETED) == 0 && context->network_handle->network_interface_operation_task != NULL)
            {
                esp_task_wdt_delete(context->network_handle->network_interface_operation_task);
                vTaskDelete(context->network_handle->network_interface_operation_task);
                context->network_handle->network_interface_operation_task = NULL;
            }
            
        }
        if(context->network_handle->server_operation_task != NULL)
        {
            xEventGroupClearBits(context->network_handle->server_config->server_events, SERVER_OPERATION_TASK_WAS_DELETED);
            xEventGroupSetBits(context->network_handle->server_config->server_events, SERVER_OPERATION_TASK_DELETE);
            EventBits_t bits = xEventGroupWaitBits(context->network_handle->server_config->server_events, SERVER_OPERATION_TASK_WAS_DELETED, pdTRUE, pdTRUE, pdMS_TO_TICKS(5000));
            if((bits & SERVER_OPERATION_TASK_WAS_DELETED) == 0 && context->network_handle->server_operation_task != NULL)
            {
                
                esp_task_wdt_delete(context->network_handle->server_operation_task);
                vTaskDelete(context->network_handle->server_operation_task);
                context->network_handle->server_operation_task = NULL;
                char* command;
                while(xQueueReceive(context->network_handle->server_config->command_queue, &command, 10) == pdTRUE)
                {
                    heap_caps_free(command);
                }
                context->network_handle->server_config->number_of_commands_queued = 0;
            }
            
        }
        if(context->network_handle->mqtt_task != NULL)
        {
            xEventGroupClearBits(context->network_handle->network_mqtt_vars->mqtt_event_group, MQTT_TASK_WAS_DELETED);
            xEventGroupSetBits(context->network_handle->network_mqtt_vars->mqtt_event_group, MQTT_TASK_DELETE);
            EventBits_t bits = xEventGroupWaitBits(context->network_handle->network_mqtt_vars->mqtt_event_group, MQTT_TASK_WAS_DELETED, pdTRUE, pdTRUE, pdMS_TO_TICKS(7000));
            if((bits & MQTT_TASK_WAS_DELETED) == 0 && context->network_handle->mqtt_task != NULL)
            {
                
                vTaskDelete(context->network_handle->mqtt_task);
                context->network_handle->mqtt_task = NULL;
                mqtt_destroy(context);
            }
            
        }
        
        
        if(context->network_handle->wifi_sta_config->all_access_points != NULL)
        {
            heap_caps_free(context->network_handle->wifi_sta_config->all_access_points);
            context->network_handle->wifi_sta_config->all_access_points = NULL;
            context->network_handle->wifi_sta_config->number_of_access_points = 0;
        }
         
        context->network_handle->network_config->flags.if_switching_allowed = 0;
        context->network_handle->network_config->flags.if_in_steady_state = 0;
        context->network_handle->network_config->switching_flags.if_switching_allowed = 0;
        context->network_handle->network_config->switching_flags.if_in_steady_state = 0;
        context->network_handle->network_config->flags.if_switching_to_sta = 1;
        context->network_handle->network_config->flags.if_save_network_settings_for_switching = context->network_handle->network_config->flags.is_sta_connected;
        ESP_LOGI("TO STA", "SWITCHING");
        if(context->network_handle->network_config->flags.if_server_is_on != 0 || 
            context->network_handle->network_config->flags.if_sta_is_on != 0)
        {
            if(context->network_handle->server_config->http_server != NULL)
            {
                
                int sockfd = -1;
                if(context->network_handle->server_config->cnct_sess_sockfd != -1)
                    sockfd = context->network_handle->server_config->cnct_sess_sockfd;

                else if(context->network_handle->server_config->logs_sess_sockfd != -1)
                    sockfd = context->network_handle->server_config->logs_sess_sockfd;

                if(sockfd != -1)
                {
                    struct CLOSING_FRAME_TYPE* var = (struct CLOSING_FRAME_TYPE*)heap_caps_malloc(sizeof(struct CLOSING_FRAME_TYPE), MALLOC_CAP_8BIT);
                    var->hd = context->network_handle->server_config->http_server;
                    var->sockfd = sockfd;
                    snprintf(var->stop_payload, 29, "Switching to STA mode");
                    httpd_queue_work(context->network_handle->server_config->http_server, ws_send_closing_frame_when_switching_mode, (void*)var);
                    httpd_sess_trigger_close(context->network_handle->server_config->http_server, sockfd);
                    xEventGroupWaitBits(context->network_handle->server_config->server_events, HTTP_SESSION_CLOSED, pdTRUE, pdTRUE, pdMS_TO_TICKS(5000));
                }
                context->network_handle->server_config->cnct_sess_sockfd = -1;
                context->network_handle->server_config->logs_sess_sockfd = -1;
                NETWORK_stop_http_server(context);
                xEventGroupWaitBits(context->network_handle->server_config->server_events, HTTP_SERVER_STOPPED, pdTRUE, pdTRUE, pdMS_TO_TICKS(1000));
                
            }
            ESP_LOGI("MESSAGE", "TURNING OFF AP");
            if(context->network_handle->network_config->flags.if_save_network_settings_for_switching == 1)
            {
                wifi_second_chan_t second;
                esp_wifi_get_channel(&context->network_handle->network_config->prev_sta_channel, &second);
            }
            if(context->network_handle->network_config->flags.if_http_server_client_is_connected == 1)
            {
                esp_wifi_deauth_sta(0);
                xEventGroupWaitBits(context->network_handle->network_config->network_events, WIFI_AP_DEAUTH_COMPLETED, pdTRUE, pdTRUE, pdMS_TO_TICKS(5000));
                esp_wifi_stop();
            }
            else
            {
                esp_wifi_stop();
            }
                
        }

        else
        {
            ESP_LOGI("IN STA", "ELSE");     
            xEventGroupSetBits(context->network_handle->network_config->network_events, WIFI_SWITCH_MODE_AND_START);
        }

        NETWORK_shutdown_check(context);

    }
    else
    {
        if(xSemaphoreTake(context->network_handle->network_mqtt_vars->mqtt_flags_semaphore, 10))
        {
            if(context->network_handle->network_mqtt_vars->mqtt_flags.mqtt_received_command == 1)
            {
                context->network_handle->network_mqtt_vars->mqtt_flags.mqtt_received_command = 0;
                xSemaphoreGive(context->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
                uint8_t reply = CMD_REPLY_AP_WAS_ALREADY_STOPPED;
                xQueueSend(context->network_handle->network_mqtt_vars->mqtt_reply_queue, &reply, 10);
                xEventGroupSetBits(context->network_handle->network_mqtt_vars->mqtt_event_group, MQTT_SEND_COMMAND_REPLY);
            }
            else
                xSemaphoreGive(context->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
        }
        ESP_LOGI("MESSAGE", "STA was already set");
    } 
}

void NETWORK_switch_to_AP_mode(ContextManager* context)
{
    bool if_sta_is_on = uxSemaphoreGetCount(context->network_handle->network_config->sta_semaphore);
    bool if_server_is_on = uxSemaphoreGetCount(context->network_handle->network_config->server_semaphore);
    if(if_sta_is_on == 0 || if_server_is_on != 0)
    {
        xTimerStop(context->timer_handle->timer_vars->mqtt_logs_timer, 0);
        xTimerStop(context->timer_handle->timer_vars->mqtt_reconnect_timer, 0);
        xTimerStop(context->timer_handle->timer_vars->wifi_ap_switch_off_timer, 0);
        if(xSemaphoreTake(context->timer_handle->timer_vars->mqtt_reconnect_semaphore, 0) == pdFALSE)
            xSemaphoreGive(context->timer_handle->timer_vars->mqtt_reconnect_semaphore);
        else 
            xSemaphoreGive(context->timer_handle->timer_vars->mqtt_reconnect_semaphore);
        if(xSemaphoreTake(context->network_handle->network_config->flags_semaphore, 0) == pdFALSE)
            xSemaphoreGive(context->network_handle->network_config->flags_semaphore);
        else 
            xSemaphoreGive(context->network_handle->network_config->flags_semaphore);
        if(xSemaphoreTake(context->network_handle->network_mqtt_vars->mqtt_flags_semaphore, 0) == pdFALSE)
            xSemaphoreGive(context->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
        else 
            xSemaphoreGive(context->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
        if(xSemaphoreTake(context->network_handle->wifi_sta_config->wifi_error_semaphore, 0) == pdFALSE)
            xSemaphoreGive(context->network_handle->wifi_sta_config->wifi_error_semaphore);
        else
            xSemaphoreGive(context->network_handle->wifi_sta_config->wifi_error_semaphore);
        if(context->network_handle->network_interface_operation_task != NULL)
        {
            xEventGroupClearBits(context->network_handle->network_config->network_events, INTERFACE_OPERATION_TASK_WAS_DELETED);
            xEventGroupSetBits(context->network_handle->network_config->network_events, INTERFACE_OPERATION_TASK_DELETE);
            EventBits_t bits = xEventGroupWaitBits(context->network_handle->network_config->network_events, INTERFACE_OPERATION_TASK_WAS_DELETED, pdTRUE, pdTRUE, pdMS_TO_TICKS(5000));
            if((bits & INTERFACE_OPERATION_TASK_WAS_DELETED) == 0 && context->network_handle->network_interface_operation_task != NULL)
            {
                esp_task_wdt_delete(context->network_handle->network_interface_operation_task);
                vTaskDelete(context->network_handle->network_interface_operation_task);
                context->network_handle->network_interface_operation_task = NULL;
            }
            
        }
        if(context->network_handle->server_operation_task != NULL)
        {
            xEventGroupClearBits(context->network_handle->server_config->server_events, SERVER_OPERATION_TASK_WAS_DELETED);
            xEventGroupSetBits(context->network_handle->server_config->server_events, SERVER_OPERATION_TASK_DELETE);
            EventBits_t bits = xEventGroupWaitBits(context->network_handle->server_config->server_events, SERVER_OPERATION_TASK_WAS_DELETED, pdTRUE, pdTRUE, pdMS_TO_TICKS(5000));
            if((bits & SERVER_OPERATION_TASK_WAS_DELETED) == 0 && context->network_handle->server_operation_task != NULL)
            {
                
                esp_task_wdt_delete(context->network_handle->server_operation_task);
                vTaskDelete(context->network_handle->server_operation_task);
                context->network_handle->server_operation_task = NULL;
                char* command;
                while(xQueueReceive(context->network_handle->server_config->command_queue, &command, 10) == pdTRUE)
                {
                    heap_caps_free(command);
                }
                context->network_handle->server_config->number_of_commands_queued = 0;
            }
            
        }
        if(context->network_handle->mqtt_task != NULL)
        {
            xEventGroupClearBits(context->network_handle->network_mqtt_vars->mqtt_event_group, MQTT_TASK_WAS_DELETED);
            xEventGroupSetBits(context->network_handle->network_mqtt_vars->mqtt_event_group, MQTT_TASK_DELETE);
            EventBits_t bits = xEventGroupWaitBits(context->network_handle->network_mqtt_vars->mqtt_event_group, MQTT_TASK_WAS_DELETED, pdTRUE, pdTRUE, pdMS_TO_TICKS(7000));
            if((bits & MQTT_TASK_WAS_DELETED) == 0 && context->network_handle->mqtt_task != NULL)
            {
                
                vTaskDelete(context->network_handle->mqtt_task);
                context->network_handle->mqtt_task = NULL;
                mqtt_destroy(context);
            }
            
        }
        
        
        if(context->network_handle->wifi_sta_config->all_access_points != NULL)
        {
            heap_caps_free(context->network_handle->wifi_sta_config->all_access_points);
            context->network_handle->wifi_sta_config->all_access_points = NULL;
            context->network_handle->wifi_sta_config->number_of_access_points = 0;
        }
         xEventGroupClearBits(context->network_handle->network_config->network_events, 0x00FFFFFF);
        context->network_handle->network_config->flags.if_switching_allowed = 0;
        context->network_handle->network_config->flags.if_in_steady_state = 0;
        context->network_handle->network_config->switching_flags.if_switching_allowed = 0;
        context->network_handle->network_config->switching_flags.if_in_steady_state = 0;
        context->network_handle->network_config->flags.if_switching_to_ap = 1;
        context->network_handle->network_config->flags.if_save_network_settings_for_switching = context->network_handle->network_config->flags.is_sta_connected;
        if(context->network_handle->network_config->flags.if_server_is_on != 0 || 
            context->network_handle->network_config->flags.if_sta_is_on != 0)
        {
            ESP_LOGI("TO AP", "SWITCHING");
            if(context->network_handle->server_config->http_server != NULL)
            {
                int sockfd = -1;
                if(context->network_handle->server_config->cnct_sess_sockfd != -1)
                    sockfd = context->network_handle->server_config->cnct_sess_sockfd;
                
                else if(context->network_handle->server_config->logs_sess_sockfd != -1)
                    sockfd = context->network_handle->server_config->logs_sess_sockfd;
                if(sockfd != -1)
                {
                    struct CLOSING_FRAME_TYPE* var = (struct CLOSING_FRAME_TYPE*)heap_caps_malloc(sizeof(struct CLOSING_FRAME_TYPE), MALLOC_CAP_8BIT);
                    var->hd = context->network_handle->server_config->http_server;
                    var->sockfd = sockfd;
                    snprintf(var->stop_payload, 29, "Switching to AP mode");
                    httpd_queue_work(context->network_handle->server_config->http_server, ws_send_closing_frame_when_switching_mode, (void*)var);
                    httpd_sess_trigger_close(context->network_handle->server_config->http_server, sockfd);
                    xEventGroupWaitBits(context->network_handle->server_config->server_events, HTTP_SESSION_CLOSED, pdTRUE, pdTRUE, pdMS_TO_TICKS(5000));
                }
                context->network_handle->server_config->cnct_sess_sockfd = -1;
                context->network_handle->server_config->logs_sess_sockfd = -1;
                NETWORK_stop_http_server(context);
                xEventGroupWaitBits(context->network_handle->server_config->server_events, HTTP_SERVER_STOPPED, pdTRUE, pdTRUE, pdMS_TO_TICKS(5000));
            }
            if(context->network_handle->network_config->flags.if_save_network_settings_for_switching == 1)
            {
                wifi_second_chan_t second;
                esp_wifi_get_channel(&context->network_handle->network_config->prev_sta_channel, &second);
            }
            if(context->network_handle->network_config->flags.if_http_server_client_is_connected == 1)
            {
                esp_wifi_deauth_sta(0);
                xEventGroupWaitBits(context->network_handle->network_config->network_events, WIFI_AP_DEAUTH_COMPLETED, pdTRUE, pdTRUE, pdMS_TO_TICKS(5000));
                esp_wifi_stop();
            }
            else
            {
                ESP_LOGI("AP", "STOPPING WIFI");
                esp_wifi_stop();
            }
        }
        else
        {
            xEventGroupSetBits(context->network_handle->network_config->network_events, WIFI_SWITCH_MODE_AND_START);
        }

        NETWORK_shutdown_check(context);
    }
    else
    {
        ESP_LOGI("MESSAGE", "AP was already set");
    }
}

void NETWORK_switch_to_NULL_mode(ContextManager* context)
{
    bool if_sta_is_on = uxSemaphoreGetCount(context->network_handle->network_config->sta_semaphore);
    bool if_server_is_on = uxSemaphoreGetCount(context->network_handle->network_config->server_semaphore);
    if(if_sta_is_on == 0 || if_server_is_on == 0)
    {
        xTimerStop(context->timer_handle->timer_vars->mqtt_logs_timer, 0);
        xTimerStop(context->timer_handle->timer_vars->mqtt_reconnect_timer, 0);
        xTimerStop(context->timer_handle->timer_vars->wifi_ap_switch_off_timer, 0);
        if(xSemaphoreTake(context->timer_handle->timer_vars->mqtt_reconnect_semaphore, 0) == pdFALSE)
            xSemaphoreGive(context->timer_handle->timer_vars->mqtt_reconnect_semaphore);
        else 
            xSemaphoreGive(context->timer_handle->timer_vars->mqtt_reconnect_semaphore);
        if(xSemaphoreTake(context->network_handle->network_config->flags_semaphore, 0) == pdFALSE)
            xSemaphoreGive(context->network_handle->network_config->flags_semaphore);
        else 
            xSemaphoreGive(context->network_handle->network_config->flags_semaphore);
        if(xSemaphoreTake(context->network_handle->network_mqtt_vars->mqtt_flags_semaphore, 0) == pdFALSE)
            xSemaphoreGive(context->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
        else 
            xSemaphoreGive(context->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
        if(xSemaphoreTake(context->network_handle->wifi_sta_config->wifi_error_semaphore, 0) == pdFALSE)
            xSemaphoreGive(context->network_handle->wifi_sta_config->wifi_error_semaphore);
        else
            xSemaphoreGive(context->network_handle->wifi_sta_config->wifi_error_semaphore);
        if(context->network_handle->network_interface_operation_task != NULL)
        {
            xEventGroupClearBits(context->network_handle->network_config->network_events, INTERFACE_OPERATION_TASK_WAS_DELETED);
            xEventGroupSetBits(context->network_handle->network_config->network_events, INTERFACE_OPERATION_TASK_DELETE);
            EventBits_t bits = xEventGroupWaitBits(context->network_handle->network_config->network_events, INTERFACE_OPERATION_TASK_WAS_DELETED, pdTRUE, pdTRUE, pdMS_TO_TICKS(5000));
            if((bits & INTERFACE_OPERATION_TASK_WAS_DELETED) == 0 && context->network_handle->network_interface_operation_task != NULL)
            {
                esp_task_wdt_delete(context->network_handle->network_interface_operation_task);
                vTaskDelete(context->network_handle->network_interface_operation_task);
                context->network_handle->network_interface_operation_task = NULL;
            }
            
        }
        if(context->network_handle->server_operation_task != NULL)
        {
            xEventGroupClearBits(context->network_handle->server_config->server_events, SERVER_OPERATION_TASK_WAS_DELETED);
            xEventGroupSetBits(context->network_handle->server_config->server_events, SERVER_OPERATION_TASK_DELETE);
            EventBits_t bits = xEventGroupWaitBits(context->network_handle->server_config->server_events, SERVER_OPERATION_TASK_WAS_DELETED, pdTRUE, pdTRUE, pdMS_TO_TICKS(5000));
            if((bits & SERVER_OPERATION_TASK_WAS_DELETED) == 0 && context->network_handle->server_operation_task != NULL)
            {
                
                esp_task_wdt_delete(context->network_handle->server_operation_task);
                vTaskDelete(context->network_handle->server_operation_task);
                context->network_handle->server_operation_task = NULL;
                char* command;
                while(xQueueReceive(context->network_handle->server_config->command_queue, &command, 10) == pdTRUE)
                {
                    heap_caps_free(command);
                }
                context->network_handle->server_config->number_of_commands_queued = 0;
            }
            
        }
        if(context->network_handle->mqtt_task != NULL)
        {
            xEventGroupClearBits(context->network_handle->network_mqtt_vars->mqtt_event_group, MQTT_TASK_WAS_DELETED);
            xEventGroupSetBits(context->network_handle->network_mqtt_vars->mqtt_event_group, MQTT_TASK_DELETE);
            EventBits_t bits = xEventGroupWaitBits(context->network_handle->network_mqtt_vars->mqtt_event_group, MQTT_TASK_WAS_DELETED, pdTRUE, pdTRUE, pdMS_TO_TICKS(7000));
            if((bits & MQTT_TASK_WAS_DELETED) == 0 && context->network_handle->mqtt_task != NULL)
            {
                
                vTaskDelete(context->network_handle->mqtt_task);
                context->network_handle->mqtt_task = NULL;
                mqtt_destroy(context);
            }
            
        }
        
        
        if(context->network_handle->wifi_sta_config->all_access_points != NULL)
        {
            heap_caps_free(context->network_handle->wifi_sta_config->all_access_points);
            context->network_handle->wifi_sta_config->all_access_points = NULL;
            context->network_handle->wifi_sta_config->number_of_access_points = 0;
        }
        xEventGroupClearBits(context->network_handle->network_config->network_events, 0x00FFFFFF);
        context->network_handle->network_config->flags.if_switching_allowed = 0;
        context->network_handle->network_config->flags.if_in_steady_state = 0;
        context->network_handle->network_config->switching_flags.if_switching_allowed = 0;
        context->network_handle->network_config->switching_flags.if_in_steady_state = 0;
        context->network_handle->network_config->flags.if_save_network_settings_for_switching = context->network_handle->network_config->flags.is_sta_connected;
        context->network_handle->network_config->flags.if_switching_to_null = 1;
        if(context->network_handle->network_config->flags.if_sta_reconnecting == 1 || context->network_handle->network_config->flags.if_sta_soft_disconnect == 0)
        {
            context->network_handle->network_config->flags.if_sta_reconnecting = 1;
            xTimerReset(context->timer_handle->timer_vars->wifi_reconnect_timer, 0);
        }
            
        if(context->network_handle->network_config->flags.if_server_is_on != 0 || 
            context->network_handle->network_config->flags.if_sta_is_on != 0)
        {
            ESP_LOGI("TO NULL", "SWITCHING");
            if(context->network_handle->server_config->http_server != NULL)
            {
                
                int sockfd = -1;
                if(context->network_handle->server_config->cnct_sess_sockfd != -1)
                    sockfd = context->network_handle->server_config->cnct_sess_sockfd;

                else if(context->network_handle->server_config->logs_sess_sockfd != -1)
                    sockfd = context->network_handle->server_config->logs_sess_sockfd;

                if(sockfd != -1)
                {
                    struct CLOSING_FRAME_TYPE* var = (struct CLOSING_FRAME_TYPE*)heap_caps_malloc(sizeof(struct CLOSING_FRAME_TYPE), MALLOC_CAP_8BIT);
                    var->hd = context->network_handle->server_config->http_server;
                    var->sockfd = sockfd;
                    snprintf(var->stop_payload, 29, "Switching to NULL mode");
                    httpd_queue_work(context->network_handle->server_config->http_server, ws_send_closing_frame_when_switching_mode, (void*)var);
                    httpd_sess_trigger_close(context->network_handle->server_config->http_server, sockfd);
                    xEventGroupWaitBits(context->network_handle->server_config->server_events, HTTP_SESSION_CLOSED, pdTRUE, pdTRUE, pdMS_TO_TICKS(5000));
                }
                context->network_handle->server_config->cnct_sess_sockfd = -1;
                context->network_handle->server_config->logs_sess_sockfd = -1;
                NETWORK_stop_http_server(context);
                xEventGroupWaitBits(context->network_handle->server_config->server_events, HTTP_SERVER_STOPPED, pdTRUE, pdTRUE, pdMS_TO_TICKS(5000));
                
            }
            ESP_LOGI("MESSAGE", "Setting NULL");
            if(context->network_handle->network_config->flags.if_save_network_settings_for_switching == 1)
            {
                wifi_second_chan_t second;
                esp_wifi_get_channel(&context->network_handle->network_config->prev_sta_channel, &second);
            }
            if(context->network_handle->network_config->flags.if_http_server_client_is_connected == 1)
            {
                esp_wifi_deauth_sta(0);
                xEventGroupWaitBits(context->network_handle->network_config->network_events, WIFI_AP_DEAUTH_COMPLETED, pdTRUE, pdTRUE, pdMS_TO_TICKS(5000));
                esp_wifi_stop();
            }
            else
            {
                esp_wifi_stop();
            }
            
        }
        else
        {
            xEventGroupSetBits(context->network_handle->network_config->network_events, WIFI_SWITCH_MODE_AND_START);
        }

        NETWORK_shutdown_check(context);

    }
    else
    {
        ESP_LOGI("MESSAGE", "NULL was already set");
    } 
}


BaseType_t NETWORK_connect_to_NVS_net(ContextManager* context)
{
    static bool if_first_time = true;
    nvs_handle_t nvs_wifi_handle;
    esp_err_t nvs_err = nvs_open("WiFi", NVS_READONLY, &nvs_wifi_handle);
    if(nvs_err != ESP_OK)
    {
        ESP_LOGI("NVS_ERROR", "Can't open NVS");
        return pdFALSE;
    }
    size_t nvs_count;
    nvs_err = nvs_get_used_entry_count(nvs_wifi_handle, &nvs_count);
    if(nvs_err != ESP_OK)
    {
        nvs_close(nvs_wifi_handle);
        ESP_LOGI("NVS_ERROR", "Can't get count NVS");
        return pdFALSE;
    }
    bool if_matched = false;
    if(nvs_count > 1)
    {
        nvs_iterator_t nvs_iter;
        nvs_err = nvs_entry_find_in_handle(nvs_wifi_handle, NVS_TYPE_BLOB, &nvs_iter);
        char key[16];
        while(nvs_err == ESP_OK && nvs_iter != NULL)
        {
            nvs_entry_info_t entry_info;
            nvs_entry_info(nvs_iter, &entry_info);
            if(strstr(entry_info.key, "bssid") == entry_info.key)
            {
                if(if_first_time)
                    context->network_handle->wifi_sta_config->amount_of_nvs_stored++;
                int network_num = 0;
                sscanf(entry_info.key, "bssid%d", &network_num);
                if(if_first_time)
                    context->network_handle->wifi_sta_config->all_occupied_nvs_numbers[network_num-1] = 1;
                if(if_matched == false)
                {    
                    uint8_t bssid[6];
                    size_t bssid_size = 6;
                    nvs_get_blob(nvs_wifi_handle, entry_info.key, bssid, &bssid_size);
                    if(context->network_handle->wifi_sta_config->all_access_points != NULL)
                    {
                        for(int i = 0; i<context->network_handle->wifi_sta_config->number_of_access_points; i++)
                        {
                            
                            if(memcmp(bssid, context->network_handle->wifi_sta_config->all_access_points[i].bssid, 6) == 0 && context->network_handle->wifi_sta_config->all_access_points[i].rssi > WIFI_CONNECT_SIGNAL_THERSHOLD)
                            {
                                snprintf(key, 15, "ssid%d", network_num);
                                char ssid[33];
                                size_t ssid_size = 33;
                                nvs_get_str(nvs_wifi_handle, key, ssid, &ssid_size);
                                if(strcmp(ssid, (char*)context->network_handle->wifi_sta_config->all_access_points[i].ssid) == 0)
                                {
                                    if_matched = true;
                                    snprintf(key, 15, "pwd%d", network_num);
                                    char pwd[65];
                                    size_t pwd_size = 65;
                                    nvs_get_str(nvs_wifi_handle, key, pwd, &pwd_size);
                                    esp_err_t err = NETWORK_config_wifi_station(context->network_handle, (uint8_t*)ssid, bssid, pwd);
                                    if(err == ESP_OK)
                                    {
                                        ESP_ERROR_CHECK(esp_wifi_connect());
                                        if(!if_first_time)
                                        break;
                                    }
                                    else
                                        if_matched = false; 
                                    
                                }
                            }
                        }
                    }
                    
                }
            }
            nvs_err = nvs_entry_next(&nvs_iter);

        }
        nvs_release_iterator(nvs_iter);
    }
    nvs_close(nvs_wifi_handle);
    if_first_time = false;
    if(context->network_handle->wifi_sta_config->all_access_points == NULL)
        return pdFALSE;
    if(if_matched == true)
        return pdTRUE;
    else
        return pdFALSE;
}
int NETWORK_find_net_in_NVS_list(char* net_ssid, uint8_t* net_bssid, nvs_handle_t nvs_handle)
{
    nvs_iterator_t nvs_iter = NULL;
    esp_err_t nvs_err = nvs_entry_find_in_handle(nvs_handle, NVS_TYPE_BLOB, &nvs_iter);
    while(nvs_err == ESP_OK && nvs_iter != NULL)
    {
        nvs_entry_info_t entry_info;
        nvs_entry_info(nvs_iter, &entry_info);
        if(strstr(entry_info.key, "bssid") == entry_info.key)
        {
            int order_num = 0;
            sscanf(entry_info.key, "bssid%d", &order_num);
            uint8_t bssid[6];
            size_t bssid_size = 6;
            nvs_get_blob(nvs_handle, entry_info.key, bssid, &bssid_size);
            if(net_bssid == NULL || memcmp(net_bssid, bssid, 6) == 0)
            {
                char ssid_key[16];
                snprintf(ssid_key, 15, "ssid%d", order_num);
                char ssid[33];
                size_t ssid_size = 33;
                nvs_get_str(nvs_handle, ssid_key, ssid, &ssid_size);
                if(strcmp(net_ssid, ssid) == 0)
                {
                    nvs_release_iterator(nvs_iter);
                    return order_num;
                }
            }

        }
        nvs_err = nvs_entry_next(&nvs_iter);
    }
    if(nvs_iter != NULL)
        nvs_release_iterator(nvs_iter);
    return 0;
}

void NETWORK_increase_nvs_counter(ContextManager* context, nvs_handle_t nvs_handle, int nvs_order_num)
{
    char cnt_key[16];
    snprintf(cnt_key, 15, "cnt%d", nvs_order_num);
    uint8_t cnt_val;
    esp_err_t nvs_err = nvs_get_u8(nvs_handle, cnt_key, &cnt_val);
    if(nvs_err != ESP_OK && nvs_err != ESP_ERR_NVS_NOT_FOUND)
    {
        ESP_LOGI("NVS ERROR", "Error in counter");
        return;
    }
    else if(nvs_err == ESP_ERR_NVS_NOT_FOUND)
        cnt_val = 1;
    else if(nvs_err == ESP_OK)
    {
        if(cnt_val<255)
            cnt_val++;
        else
            cnt_val = 255;
    }
        
    nvs_set_u8(nvs_handle, cnt_key, cnt_val);
    ESP_LOGI("NVS", "NVS counter of current network : %d", cnt_val);
}

uint8_t NETWORK_find_available_network_num_in_NVS(ContextManager* context)
{
    for(uint8_t i = 0; i<9; i++)
    {
        if(context->network_handle->wifi_sta_config->all_occupied_nvs_numbers[i] == 0)
            return i+1;
    }
    return 0;
}

void NETWORK_write_network_to_NVS(ContextManager* context)
{
    if(context->network_handle->wifi_sta_config->amount_of_nvs_stored < 9)
    {
        nvs_handle_t nvs_wifi_handle;
        esp_err_t nvs_err = nvs_open("WiFi", NVS_READWRITE, &nvs_wifi_handle);
        if(nvs_err != ESP_OK)
        {
            ESP_LOGI("NVS_ERROR", "Can't open NVS to write");
            return;
        }
        int nvs_order_num = NETWORK_find_net_in_NVS_list((char*)context->network_handle->network_config->wifi_sta_config.sta.ssid, 
        context->network_handle->network_config->wifi_sta_config.sta.bssid ,nvs_wifi_handle);
        uint8_t order_num = NETWORK_find_available_network_num_in_NVS(context);
        if(nvs_order_num == 0 && order_num != 0)
        {
            nvs_order_num = order_num;
            context->network_handle->wifi_sta_config->all_occupied_nvs_numbers[order_num-1] = 1;
            context->network_handle->wifi_sta_config->amount_of_nvs_stored++;
            char bssid_key[16];
            snprintf(bssid_key, 15, "bssid%d", order_num);
            nvs_set_blob(nvs_wifi_handle, bssid_key, context->network_handle->network_config->wifi_sta_config.sta.bssid, 6);
            char ssid_key[16];
            snprintf(ssid_key, 15, "ssid%d", order_num);
            nvs_set_str(nvs_wifi_handle, ssid_key, (char*)context->network_handle->network_config->wifi_sta_config.sta.ssid);
            char pwd_key[16];
            snprintf(pwd_key, 15, "pwd%d", order_num);
            nvs_set_str(nvs_wifi_handle, pwd_key, (char*)context->network_handle->network_config->wifi_sta_config.sta.password);
            nvs_commit(nvs_wifi_handle);
        }
        if(nvs_order_num > 0)
            NETWORK_increase_nvs_counter(context, nvs_wifi_handle, nvs_order_num);
        nvs_close(nvs_wifi_handle);
    }
}

BaseType_t NETWORK_erase_net_from_NVS(ContextManager* context, int nvs_order_num, nvs_handle_t nvs_wifi_handle)
{
    if(nvs_order_num != 0)
    {
        char bssid_key[16];
        snprintf(bssid_key, 15, "bssid%d", nvs_order_num);
        char ssid_key[16];
        snprintf(ssid_key, 15, "ssid%d", nvs_order_num);
        char pwd_key[16];
        snprintf(pwd_key, 15, "pwd%d", nvs_order_num);
        char cnt_key[16];
        snprintf(cnt_key, 15, "cnt%d", nvs_order_num);
        nvs_erase_key(nvs_wifi_handle, bssid_key);
        nvs_erase_key(nvs_wifi_handle, ssid_key);
        nvs_erase_key(nvs_wifi_handle, pwd_key);
        nvs_erase_key(nvs_wifi_handle, cnt_key);
        nvs_commit(nvs_wifi_handle);
        context->network_handle->wifi_sta_config->amount_of_nvs_stored--;
        context->network_handle->wifi_sta_config->all_occupied_nvs_numbers[nvs_order_num-1] = 0;
        *context->network_handle->network_config->wifi_sta_config.sta.ssid = '\0';
        return pdTRUE;
    }
    return pdFALSE;
}

void NETWORK_WS_req_erase_net_from_NVS(ContextManager* context)
{
    slated_message command;
    if(xQueueReceive(context->network_handle->server_config->socket_message, &command, 10) == pdTRUE)
    {
        if(command.intention == WS_ERASE_NVS_NET)
        {
            if(command.text != NULL)
            {
                int nvs_order_num;
                sscanf(command.text, "nvs erase %d", &nvs_order_num);
                
                if(nvs_order_num >= 0)
                {
                    nvs_handle_t nvs_wifi_handle;
                    
                    esp_err_t nvs_err = nvs_open("WiFi", NVS_READWRITE, &nvs_wifi_handle);
                    if(nvs_err != ESP_OK)
                    {
                        ESP_LOGI("NVS ERROR", "Error occured in NETWORK_WS_req_erase_net_from_NVS");
                        return;
                    }
                    BaseType_t if_erased = pdFALSE;
                    if(nvs_order_num == 0)
                    {
                        nvs_order_num = NETWORK_find_net_in_NVS_list((char*)context->network_handle->network_config->wifi_sta_config.sta.ssid,
                        context->network_handle->network_config->wifi_sta_config.sta.bssid, nvs_wifi_handle);
                        if_erased = NETWORK_erase_net_from_NVS(context, nvs_order_num, nvs_wifi_handle);
                        ESP_LOGI("NVS", "NVS %d", nvs_order_num);
                    }
                    else
                    {
                        if_erased = NETWORK_erase_net_from_NVS(context, nvs_order_num, nvs_wifi_handle);   
                    }
                    nvs_close(nvs_wifi_handle);
                    WS_ERASE_REPLY_TYPE* erase_var = (WS_ERASE_REPLY_TYPE*)heap_caps_malloc(sizeof(WS_ERASE_REPLY_TYPE), MALLOC_CAP_8BIT);
                    erase_var->context = context;
                    erase_var->if_erased = if_erased;
                    if(context->network_handle->server_config->http_server != NULL)
                        httpd_queue_work(context->network_handle->server_config->http_server, http_server_send_nvs_erase_reply, (void*)erase_var);
                    else
                        heap_caps_free(erase_var);
                    
                }
                heap_caps_free(command.text);
            }
        }
        
    }

}

void NETWORK_WS_req_show_all_nets(ContextManager* context)
{
    if(context->network_handle->wifi_sta_config->amount_of_nvs_stored > 0)
    {
        nvs_handle_t nvs_wifi_handle;
        esp_err_t nvs_err = nvs_open("WiFi", NVS_READONLY, &nvs_wifi_handle);
        nvs_iterator_t nvs_iter;
        nvs_err = nvs_entry_find_in_handle(nvs_wifi_handle, NVS_TYPE_BLOB, &nvs_iter);
        if(nvs_err != ESP_OK)
        {
            nvs_close(nvs_wifi_handle);
        }
            
        int global_len = 0;
        slated_message all_nets;
        all_nets.intention = WS_ALL_NVS_NETS;
        all_nets.text = (char*)heap_caps_malloc(1024, MALLOC_CAP_8BIT);
        while(nvs_err == ESP_OK && nvs_iter != NULL)
        {
            nvs_entry_info_t entry_info;
            nvs_entry_info(nvs_iter, &entry_info);
            if(strstr(entry_info.key, "bssid") == entry_info.key)
            {
                int order_num;
                sscanf(entry_info.key, "bssid%d", &order_num);
                char ssid_key[16];
                snprintf(ssid_key, 15, "ssid%d", order_num);
                char ssid[33];
                size_t ssid_size = 33;
                nvs_get_str(nvs_wifi_handle, ssid_key, ssid, &ssid_size);
                int len = snprintf(all_nets.text + global_len, 1023, "%d) %s\n", order_num, ssid);
                global_len += len;
            }
            nvs_err = nvs_entry_next(&nvs_iter);
        }
        if(xQueueSend(context->network_handle->server_config->socket_message, &all_nets, 10) != pdTRUE)
        {
            heap_caps_free(all_nets.text);
            all_nets.text = NULL;
        }
        if(context->network_handle->server_config->http_server != NULL)
        {
            if(httpd_queue_work(context->network_handle->server_config->http_server, http_server_send_nvs_all_nets_reply, (void*)context) != ESP_OK)
            {
                if(xQueueReceive(context->network_handle->server_config->socket_message, &all_nets, 10) == pdTRUE)
                {
                    heap_caps_free(all_nets.text);
                }
                    
            }
        }
        
        else
        {
            if(xQueueReceive(context->network_handle->server_config->socket_message, &all_nets, 10) == pdTRUE)
            {
                heap_caps_free(all_nets.text);
            }
        }
        nvs_release_iterator(nvs_iter);
        nvs_close(nvs_wifi_handle);
    }

}


void ws_send_message_via_sock_ctx(void* args)
{
    ContextManager* context = (ContextManager*)args;
    slated_message acquired_message;
    if(xQueueReceive(context->network_handle->server_config->socket_message, &acquired_message, 10) == pdTRUE)
    {
        if(acquired_message.intention == WS_SEND_VIA_SOCK_CTX)
        {
            httpd_ws_client_info_t client_info = httpd_ws_get_fd_info(context->network_handle->server_config->http_server, context->network_handle->server_config->cnct_sess_sockfd);
            if(client_info == HTTPD_WS_CLIENT_WEBSOCKET && acquired_message.text != NULL)
            {
                httpd_ws_frame_t ws_packet = {0};
                ws_packet.type = HTTPD_WS_TYPE_TEXT;
                ws_packet.len = strlen(acquired_message.text);
                ws_packet.payload = (uint8_t*)acquired_message.text;
                httpd_ws_send_frame_async(context->network_handle->server_config->http_server, context->network_handle->server_config->cnct_sess_sockfd, &ws_packet);
            }
            
        }
        if(acquired_message.text != NULL)
            heap_caps_free(acquired_message.text);
        
    }
}

void save_ledtrack_mode_in_nvs(ContextManager* context, char* mode)
{
    nvs_handle_t nvs_track_handle;
    esp_err_t nvs_err = nvs_open("ledtrack", NVS_READWRITE, &nvs_track_handle);
    char current_mode[4];
    size_t size = 4;
    nvs_err = nvs_get_str(nvs_track_handle, "mode", current_mode, &size);
    current_mode[3] = '\0';
    if(nvs_err != ESP_OK || strcmp(mode, current_mode) != 0)
    {
        nvs_set_str(nvs_track_handle, "mode", mode);
        nvs_commit(nvs_track_handle);
    }
    nvs_close(nvs_track_handle);
}

int get_ledtrack_mode_from_nvs(ContextManager* context)
{
    nvs_handle_t nvs_track_handle;
    esp_err_t nvs_err = nvs_open("ledtrack", NVS_READONLY, &nvs_track_handle);
    if(nvs_err != ESP_OK)
    {
        return 0;
    }
    char mode[4];
    size_t size = 4;
    nvs_err = nvs_get_str(nvs_track_handle, "mode", mode, &size);
    ESP_LOGI("LEDTRACK", "%s", mode);
    if(nvs_err == ESP_OK)
    {
        mode[3] = '\0';
        nvs_close(nvs_track_handle);
        if(strcmp(mode, "lbm") == 0)
            return LOWER_BLYNK_MODE;
        if(strcmp(mode, "ubm") == 0)
            return UPPER_BLYNK_MODE;
        return 0;
    }
    else
    {
        nvs_close(nvs_track_handle);
        return 0;
    }
    
}

void NETWORK_server_operation_task(void* server_task_args)
{
    esp_task_wdt_add(NULL);
    ContextManager* casted_args = (ContextManager*)server_task_args;
    EventBits_t server_event_bits = 0;
    while(1)
    {
        server_event_bits = xEventGroupWaitBits(casted_args->network_handle->server_config->server_events, HTTP_ASK_TO_SCAN_NETWORK|
            HTTP_GOT_WIFI_CREDENTIALS|HTTP_NETWORK_GET_STATE|HTTP_COMMAND_QUEUE_NEW_COMMAND|SERVER_OPERATION_TASK_DELETE, pdTRUE, pdFALSE, pdMS_TO_TICKS(5000));
        esp_task_wdt_reset();
        if((server_event_bits & SERVER_OPERATION_TASK_DELETE) != 0)
        {
            break;
        }

        if((server_event_bits & HTTP_ASK_TO_SCAN_NETWORK) != 0)
        {
            NETWORK_scan_net(casted_args->network_handle);
            NETWORK_print_all_access_points(casted_args->network_handle);
            
        }

        

        if((server_event_bits & HTTP_GOT_WIFI_CREDENTIALS) != 0)
        {
            if(casted_args->network_handle->wifi_sta_config->all_access_points != NULL)
            {
                NETWORK_connect_to_chosen_access_point(casted_args);
                ESP_LOGI("SERVER OPERATIOM", "HERE");
            }
                
            else if(casted_args->network_handle->server_config->http_server != NULL)
            {
                slated_message reply;
                reply.intention = WS_SEND_VIA_SOCK_CTX;
                reply.text = (char*)heap_caps_malloc(20 * sizeof(char), MALLOC_CAP_8BIT);
                sprintf(reply.text, "Incomplete scan");
                if(xQueueSend(casted_args->network_handle->server_config->socket_message, &reply, 10) != pdTRUE)
                {
                    heap_caps_free(reply.text);
                    reply.text = NULL;
                }
                if(casted_args->network_handle->server_config->http_server != NULL)
                {
                    if(httpd_queue_work(casted_args->network_handle->server_config->http_server, ws_send_message_via_sock_ctx, (void*)casted_args) != ESP_OK)
                    {
                        if(xQueueReceive(casted_args->network_handle->server_config->socket_message, &reply, 10) == pdTRUE)
                        {
                            if(reply.text != NULL)
                                heap_caps_free(reply.text);
                        }
                            
                    }
                }
                
                else
                {
                    if(xQueueReceive(casted_args->network_handle->server_config->socket_message, &reply, 10) == pdTRUE)
                    {
                        if(reply.text != NULL)
                            heap_caps_free(reply.text);
                    }
                }
            }
        }

        if((server_event_bits & HTTP_NETWORK_GET_STATE) != 0)
        {
            if(casted_args->network_handle->server_config->http_server != NULL)
                httpd_queue_work(casted_args->network_handle->server_config->http_server, http_server_send_network_state, (void*)casted_args);
        }
        if((server_event_bits & HTTP_COMMAND_QUEUE_NEW_COMMAND) != 0)
        {
            char* buffer = NULL;
            if(xQueueReceive(casted_args->network_handle->server_config->command_queue, &buffer, 10))
            {
                if(strcmp(buffer, "scan") == 0)
                {
                    xEventGroupSetBits(casted_args->network_handle->server_config->server_events, HTTP_ASK_TO_SCAN_NETWORK);
                }
                else if(strcmp(buffer, "disconnect") == 0)
                {
                    xEventGroupSetBits(casted_args->network_handle->network_config->network_events, WIFI_SOFT_DISCONNECTION);
                }
                else if(strcmp(buffer, "state") == 0)
                {
                    xEventGroupSetBits(casted_args->network_handle->server_config->server_events, HTTP_NETWORK_GET_STATE);
                }
                else if(strstr(buffer, "connect") == (char*)buffer)
                {
                    slated_message reply;
                    reply.intention = WS_FETCH_WIFI_CREDENTIALS;
                    reply.text = (char*)heap_caps_malloc(200 * sizeof(char), MALLOC_CAP_8BIT);
                    sprintf(reply.text, "%s", buffer);
                    
                    if(xQueueSend(casted_args->network_handle->server_config->socket_message, &reply, 10) == pdTRUE)
                    {
                        ESP_LOGI("IN CONNECT", "YES");
                        xEventGroupSetBits(casted_args->network_handle->server_config->server_events, HTTP_GOT_WIFI_CREDENTIALS);
                    }
                    else
                    {
                        heap_caps_free(reply.text);
                    }
                
                }
                else if(strstr(buffer, "nvs erase") == (char*)buffer)
                {
                    slated_message reply;
                    reply.intention = WS_ERASE_NVS_NET;
                    reply.text = (char*)heap_caps_malloc(100 * sizeof(char), MALLOC_CAP_8BIT);
                    sprintf(reply.text, "%s", buffer);
                    if(xQueueSend(casted_args->network_handle->server_config->socket_message, &reply, 10) == pdTRUE)
                    {
                        xEventGroupSetBits(casted_args->network_handle->network_config->network_events, NETWORK_NVS_ERASE_NET);
                    }
                    else
                    {
                        heap_caps_free(reply.text);
                    }
                
                }
                else if(strstr(buffer, "nvs all") == (char*)buffer)
                {
                    xEventGroupSetBits(casted_args->network_handle->network_config->network_events, NETWORK_NVS_SHOW_ALL_NETS);
                }
                else if(strstr(buffer, "reset reason") == (char*)buffer && casted_args->network_handle->server_config->http_server != NULL)
                {
                    esp_reset_reason_t reset_reason = esp_reset_reason();
                    slated_message reply;
                    reply.intention = WS_SEND_VIA_SOCK_CTX;
                    reply.text = (char*)heap_caps_malloc(50 * sizeof(char), MALLOC_CAP_8BIT);
                    sprintf(reply.text, "reset reason:%d", reset_reason);
                    if(xQueueSend(casted_args->network_handle->server_config->socket_message, &reply, 10) != pdTRUE)
                    {
                        heap_caps_free(reply.text);
                        reply.text = NULL;
                    }
                    if(casted_args->network_handle->server_config->http_server != NULL)
                    {
                        if(httpd_queue_work(casted_args->network_handle->server_config->http_server, ws_send_message_via_sock_ctx, (void*)casted_args) != ESP_OK)
                        {
                            if(xQueueReceive(casted_args->network_handle->server_config->socket_message, &reply, 10) == pdTRUE)
                            {
                                if(reply.text != NULL)
                                {
                                    heap_caps_free(reply.text);
                                }
                            }
                                
                        }
                    }
                    
                    else
                    {
                        if(xQueueReceive(casted_args->network_handle->server_config->socket_message, &reply, 10) == pdTRUE)
                        {
                            if(reply.text != NULL)
                            {
                                heap_caps_free(reply.text);
                            }
                        }
                    }
                }
                else if(strcmp(buffer, "worktime") == 0 && casted_args->network_handle->server_config->http_server != NULL)
                {
                    int64_t time_since_boot = esp_timer_get_time()/1000000;

                    slated_message reply;
                    reply.intention = WS_SEND_VIA_SOCK_CTX;
                    reply.text = (char*)heap_caps_malloc(100 * sizeof(char), MALLOC_CAP_8BIT);
                    sprintf(reply.text, "time since boot:%" PRId64, time_since_boot);
                    if(xQueueSend(casted_args->network_handle->server_config->socket_message, &reply, 10) != pdTRUE)
                    {
                        heap_caps_free(reply.text);
                        reply.text = NULL;
                    }
                    if(casted_args->network_handle->server_config->http_server != NULL)
                    {
                        if(httpd_queue_work(casted_args->network_handle->server_config->http_server, ws_send_message_via_sock_ctx, (void*)casted_args) != ESP_OK)
                        {
                            if(xQueueReceive(casted_args->network_handle->server_config->socket_message, &reply, 10) == pdTRUE)
                            {
                                if(reply.text != NULL)
                                {
                                    heap_caps_free(reply.text);
                                }
                            }
                                
                        }
                    }
                    
                    else
                    {
                        if(xQueueReceive(casted_args->network_handle->server_config->socket_message, &reply, 10) == pdTRUE)
                        {
                            if(reply.text != NULL)
                            {
                                heap_caps_free(reply.text);
                            }
                        }
                    }
                        
                }
                else if(strcmp(buffer, "ledtrack state") == 0 && casted_args->network_handle->server_config->http_server != NULL)
                {
                    char message[21];
                    *message = '\0';
                    if((casted_args->sensor_handle->vars->trand & LOWER_BLYNK_MODE) != 0)
                    {
                        snprintf(message, 20, "STARTED & mode:lbm");
                    }
                    else if((casted_args->sensor_handle->vars->trand & UPPER_BLYNK_MODE) != 0)
                    {
                        snprintf(message, 20, "STARTED & mode:ubm");
                    }

                    
                    else
                    {
                        int nvs_tracker_mode = get_ledtrack_mode_from_nvs(casted_args);
                        if(nvs_tracker_mode == LOWER_BLYNK_MODE)
                        {
                            snprintf(message, 20, "SAVED mode:lbm");
                        }
                        else if(nvs_tracker_mode == UPPER_BLYNK_MODE)
                        {
                            snprintf(message, 20, "SAVED mode:ubm");
                        }
                        else if(nvs_tracker_mode == 0)
                        {
                            snprintf(message, 20, "SAVED mode:invalid");
                        }
                    }
                    
                    slated_message reply;
                    reply.intention = WS_SEND_VIA_SOCK_CTX;
                    reply.text = (char*)heap_caps_malloc(sizeof(message)+1, MALLOC_CAP_8BIT);
                    if(reply.text != NULL)
                    {
                        sprintf(reply.text, "%s", message);
                        if(xQueueSend(casted_args->network_handle->server_config->socket_message, &reply, 10) != pdTRUE)
                        {
                            heap_caps_free(reply.text);
                            reply.text = NULL;
                        }
                        if(casted_args->network_handle->server_config->http_server != NULL)
                        {
                            if(httpd_queue_work(casted_args->network_handle->server_config->http_server, ws_send_message_via_sock_ctx, (void*)casted_args) != ESP_OK)
                            {
                                if(xQueueReceive(casted_args->network_handle->server_config->socket_message, &reply, 10) == pdTRUE)
                                {
                                    if(reply.text != NULL)
                                    {
                                        heap_caps_free(reply.text);
                                    }
                                }
                                    
                            }
                        }
                        
                        else
                        {
                            if(xQueueReceive(casted_args->network_handle->server_config->socket_message, &reply, 10) == pdTRUE)
                            {
                                if(reply.text != NULL)
                                {
                                    heap_caps_free(reply.text);
                                }
                            }
                        }
                        
                    }
                        
                }
                else if(strstr(buffer, "ledtrack start") == buffer && (casted_args->sensor_handle->vars->trand & STARTED) == 0 &&
                     (casted_args->sensor_handle->vars->trand & STARTED) == 0)
                {
                    char mode[4];
                    int matches = sscanf(buffer, "ledtrack start -%3s", mode);
                    mode[3] = '\0';
                    if(matches == 1)
                    {
                        if(strcmp(mode, "lbm") == 0)
                        {
                            casted_args->sensor_handle->vars->trand = START|LOWER_BLYNK_MODE;
                        }
                        else if(strcmp(mode, "ubm") == 0)
                        {
                            casted_args->sensor_handle->vars->trand = START|UPPER_BLYNK_MODE;
                        }
                        save_ledtrack_mode_in_nvs(casted_args, mode);
                    }
                    else
                    {
                        uint8_t current_mode = get_ledtrack_mode_from_nvs(casted_args);
                        if(current_mode != 0)
                            casted_args->sensor_handle->vars->trand = START|current_mode;
                    }
                    
                }

                else if(strcmp(buffer, "ledtrack stop") == 0 && ((casted_args->sensor_handle->vars->trand & STARTED) != 0 || (casted_args->sensor_handle->vars->trand & STARTED) != 0))
                {
                    casted_args->sensor_handle->vars->trand = 0;
                }

                if(buffer != NULL)
                    heap_caps_free(buffer);

                casted_args->network_handle->server_config->number_of_commands_queued--;

                if(casted_args->network_handle->server_config->number_of_commands_queued > 0)
                {
                    xEventGroupSetBits(casted_args->network_handle->server_config->server_events, HTTP_COMMAND_QUEUE_NEW_COMMAND);
                }
            }
        }
    }

    char* command;
    while(xQueueReceive(casted_args->network_handle->server_config->command_queue, &command, 10) == pdTRUE)
    {
        heap_caps_free(command);
    }
    casted_args->network_handle->server_config->number_of_commands_queued = 0;
    esp_task_wdt_delete(NULL);
    casted_args->network_handle->server_operation_task = NULL;
    xEventGroupSetBits(casted_args->network_handle->server_config->server_events, SERVER_OPERATION_TASK_WAS_DELETED);
    vTaskDelete(NULL);
}

void NETWORK_interface_operation_task(void* network_task_args)
{
    ESP_LOGI("CREATED TASK", "NETWORK_interface_operation_task");
    esp_task_wdt_add(NULL);
    ContextManager* casted_args = (ContextManager*)network_task_args;
    EventBits_t network_notification_bits = 0;
    while(1)
    {
        
        network_notification_bits = xEventGroupWaitBits(casted_args->network_handle->network_config->network_events, 
            WIFI_CONNECTED|WIFI_DISCONNECTED|WIFI_SOFT_DISCONNECTION|NETWORK_NVS_ERASE_NET|
            NETWORK_NVS_SHOW_ALL_NETS|WIFI_STA_TRY_CONNECT_TO_AP|INTERFACE_OPERATION_TASK_DELETE, pdTRUE, pdFALSE, pdMS_TO_TICKS(5000));
        esp_task_wdt_reset();

        if((network_notification_bits & INTERFACE_OPERATION_TASK_DELETE) != 0)
        {
            break;
        }

        if((network_notification_bits & WIFI_CONNECTED) != 0)
        {
            num_connection_retries = 0;
            casted_args->network_handle->wifi_sta_config->number_of_reconnections_done = 0;
            if(xSemaphoreTake(casted_args->network_handle->network_config->flags_semaphore, 10))
            {
                casted_args->network_handle->network_config->flags.is_sta_connected = 1;
                casted_args->network_handle->network_config->flags.if_sta_soft_disconnect = 0;
                
                if(casted_args->network_handle->network_config->flags.if_sta_reconnecting == 1)
                {
                    xTimerStop(casted_args->timer_handle->timer_vars->wifi_reconnect_timer, 0);
                    casted_args->network_handle->network_config->flags.if_sta_reconnecting = 0;
                    if(casted_args->network_handle->network_config->flags.if_in_ap == 1 && casted_args->network_handle->network_config->flags.if_in_sta == 1 && 
                        casted_args->network_handle->network_config->flags.if_http_server_client_is_connected == 0)
                        xTimerReset(casted_args->timer_handle->timer_vars->wifi_ap_switch_off_timer, 0);
                    xSemaphoreGive(casted_args->network_handle->network_config->flags_semaphore);
                    
                    
                }
                else
                    xSemaphoreGive(casted_args->network_handle->network_config->flags_semaphore);
    
                ESP_LOGI("DOING THIS", "HELLO");
            }
            if(xSemaphoreTake(casted_args->network_handle->wifi_sta_config->wifi_error_semaphore, 10))
            {
                casted_args->network_handle->wifi_sta_config->wifi_error = 0;
                xSemaphoreGive(casted_args->network_handle->wifi_sta_config->wifi_error_semaphore);
            }
            if(xSemaphoreTake(casted_args->network_handle->network_config->flags_semaphore, 10))
            {
                if(casted_args->network_handle->network_config->flags.if_sta_switch_to_other_network == 0)
                {
                    if(casted_args->network_handle->network_config->flags.if_connecting_via_nvs_creds == 0)
                    {
                        xSemaphoreGive(casted_args->network_handle->network_config->flags_semaphore);
                        NETWORK_write_network_to_NVS(casted_args);
                    }
                    else 
                    {
                        casted_args->network_handle->network_config->flags.if_connecting_via_nvs_creds = 0;
                        xSemaphoreGive(casted_args->network_handle->network_config->flags_semaphore);
                        nvs_handle_t nvs_wifi_handle;
                        esp_err_t nvs_err = nvs_open("WiFi", NVS_READWRITE, &nvs_wifi_handle);
                        if(nvs_err != ESP_OK)
                        {
                            ESP_LOGI("NVS ERROR", "Error happend in NVS in NETWORK_operation_task");
                        }
                        else
                        {
                            int nvs_order_num = NETWORK_find_net_in_NVS_list((char*)casted_args->network_handle->network_config->wifi_sta_config.sta.ssid,
                            casted_args->network_handle->network_config->wifi_sta_config.sta.bssid, nvs_wifi_handle);
                            NETWORK_increase_nvs_counter(casted_args, nvs_wifi_handle, nvs_order_num);
                            nvs_close(nvs_wifi_handle);
                        }
                        
                    }
                    if(casted_args->network_handle->mqtt_task == NULL)
                        xTaskCreatePinnedToCore(NETWORK_mqtt_task, "NETWORK_mqtt_task", 4096, casted_args, 8, &casted_args->network_handle->mqtt_task, 1);
                    ESP_LOGI("CONNECTING", "CONNECTING ....");
                }

                else if(casted_args->network_handle->network_config->flags.if_sta_switch_to_other_network == 1)
                {
                    casted_args->network_handle->network_config->flags.if_sta_switch_to_other_network = 0;
                    xSemaphoreGive(casted_args->network_handle->network_config->flags_semaphore);
                    if(casted_args->network_handle->mqtt_task == NULL)
                        xTaskCreatePinnedToCore(NETWORK_mqtt_task, "NETWORK_mqtt_task", 4096, casted_args, 9, &casted_args->network_handle->mqtt_task, 1);
                    ESP_LOGI("SWITCHING", "SWITCHING ....");
                }
                else
                    xSemaphoreGive(casted_args->network_handle->network_config->flags_semaphore);
                
            }
            ESP_LOGI("ERROR", "AFTER SEMAPHORE");
            if(casted_args->network_handle->server_config->http_server != NULL)
                httpd_queue_work(casted_args->network_handle->server_config->http_server, reply_network_connection, casted_args->network_handle);
            xEventGroupSetBits(casted_args->gpio_interface_handle->gpio_interface_events, BUTTON_NETSTATE_PRESSED);
            
        }

        

        if((network_notification_bits & WIFI_SOFT_DISCONNECTION) != 0)
        {
            num_connection_retries = 0;
            casted_args->network_handle->wifi_sta_config->number_of_reconnections_done = 0;
            if(casted_args->network_handle->mqtt_task != NULL)
            {
                xEventGroupClearBits(casted_args->network_handle->network_mqtt_vars->mqtt_event_group, MQTT_TASK_WAS_DELETED);
                xEventGroupSetBits(casted_args->network_handle->network_mqtt_vars->mqtt_event_group, MQTT_TASK_DELETE);
                EventBits_t bits = xEventGroupWaitBits(casted_args->network_handle->network_mqtt_vars->mqtt_event_group, MQTT_TASK_WAS_DELETED, pdTRUE, pdTRUE, pdMS_TO_TICKS(7000));
                if((bits & MQTT_TASK_WAS_DELETED) == 0 && casted_args->network_handle->mqtt_task != NULL)
                {
                    mqtt_destroy(casted_args);
                    vTaskDelete(casted_args->network_handle->mqtt_task);
                    casted_args->network_handle->mqtt_task = NULL;
                }
                
            }
            if(xSemaphoreTake(casted_args->network_handle->network_config->flags_semaphore, 10))
            {
                casted_args->network_handle->network_config->flags.if_sta_soft_disconnect = 1;
                if(casted_args->network_handle->network_config->flags.is_sta_connected == 1)
                {
                    xSemaphoreGive(casted_args->network_handle->network_config->flags_semaphore);
                    esp_wifi_disconnect();
                }
                else if(casted_args->network_handle->network_config->flags.if_sta_reconnecting == 1)
                {
                    casted_args->network_handle->network_config->flags.if_sta_reconnecting = 0;
                    xSemaphoreGive(casted_args->network_handle->network_config->flags_semaphore);
                    xTimerStop(casted_args->timer_handle->timer_vars->wifi_reconnect_timer, 0);
                }
                else
                    xSemaphoreGive(casted_args->network_handle->network_config->flags_semaphore);
                
            }
            
            
        }

        if((network_notification_bits & WIFI_STA_TRY_CONNECT_TO_AP) != 0)
        {
            casted_args->network_handle->wifi_sta_config->number_of_reconnections_done++;
            if(xSemaphoreTake(casted_args->network_handle->network_config->flags_semaphore, 10))
            {
                if(casted_args->network_handle->network_config->flags.if_save_network_settings_for_switching == 1)
                {
                    ESP_LOGI("NOW IN", "AUTO CONNECT");
                    casted_args->network_handle->network_config->flags.if_save_network_settings_for_switching = 0;
                    xSemaphoreGive(casted_args->network_handle->network_config->flags_semaphore);
                    esp_wifi_connect();
                }
                else
                {
                    xSemaphoreGive(casted_args->network_handle->network_config->flags_semaphore);
                    NETWORK_scan_net(casted_args->network_handle);
                    if(NETWORK_connect_to_NVS_net(casted_args) == pdFALSE)
                    {
                        bool if_found = false;
                        if(*casted_args->network_handle->network_config->wifi_sta_config.sta.ssid != '\0')
                        {
                            for(int i = 0; i<casted_args->network_handle->wifi_sta_config->number_of_access_points; i++)
                            {
                                if(strcmp((char*)casted_args->network_handle->network_config->wifi_sta_config.sta.ssid, (char*)casted_args->network_handle->wifi_sta_config->all_access_points[i].ssid) == 0 && 
                                    casted_args->network_handle->wifi_sta_config->all_access_points[i].rssi > WIFI_CONNECT_SIGNAL_THERSHOLD)
                                {
                                    esp_wifi_connect();
                                    if_found = true;
                                }
                                    
                            }
                            
                        }
                        if(if_found == false && *casted_args->network_handle->network_config->wifi_sta_config.sta.ssid != '\0')
                        {
                            if(xSemaphoreTake(casted_args->network_handle->network_config->flags_semaphore, 10))
                            {
                                //casted_args->network_handle->network_config->flags.if_sta_rude_disconnect = 1;
                                casted_args->network_handle->network_config->flags.if_sta_reconnecting = 1;
                                xTimerReset(casted_args->timer_handle->timer_vars->wifi_reconnect_timer, 0);
                                ESP_LOGI("if_in_sta", "%d", casted_args->network_handle->network_config->flags.if_in_sta);
                                ESP_LOGI("if_in_ap", "%d", casted_args->network_handle->network_config->flags.if_in_ap);
                                if((casted_args->network_handle->wifi_sta_config->number_of_reconnections_done > 3 && casted_args->network_handle->network_config->flags.if_in_sta == 1 &&
                                casted_args->network_handle->network_config->flags.if_in_ap == 1) || casted_args->network_handle->network_config->flags.if_in_ap == 0)
                                    xEventGroupSetBits(casted_args->network_handle->network_config->network_events, WIFI_SWITCH_TO_NULL_MODE);
                                xSemaphoreGive(casted_args->network_handle->network_config->flags_semaphore);
                            }
                        }
                            
                    }
                }
            }
            logs_post_log(casted_args, LOGS_WIFI_TRY_TO_CONNECT);
            
        }

        if((network_notification_bits & WIFI_DISCONNECTED) != 0)
        {   
            if(casted_args->network_handle->mqtt_task != NULL)
            {
                
                xEventGroupClearBits(casted_args->network_handle->network_mqtt_vars->mqtt_event_group, MQTT_TASK_WAS_DELETED);
                xEventGroupSetBits(casted_args->network_handle->network_mqtt_vars->mqtt_event_group, MQTT_TASK_DELETE);
                EventBits_t bits = xEventGroupWaitBits(casted_args->network_handle->network_mqtt_vars->mqtt_event_group, MQTT_TASK_WAS_DELETED, pdTRUE, pdTRUE, pdMS_TO_TICKS(7000));
                if((bits & MQTT_TASK_WAS_DELETED) == 0 && casted_args->network_handle->mqtt_task != NULL)
                {
                    mqtt_destroy(casted_args);
                    vTaskDelete(casted_args->network_handle->mqtt_task);
                    casted_args->network_handle->mqtt_task = NULL;
                }
                
            }
            if(xSemaphoreTake(casted_args->network_handle->network_config->flags_semaphore, 10))
            {
                if(casted_args->network_handle->network_config->flags.if_sta_soft_disconnect == 0 && 
                    casted_args->network_handle->network_config->flags.if_sta_reconnecting == 0 &&
                    casted_args->network_handle->network_config->flags.if_sta_switch_to_other_network == 0 &&
                    casted_args->network_handle->network_config->flags.if_switching_to_apsta == 0 &&
                    casted_args->network_handle->network_config->flags.if_switching_to_sta == 0 &&
                    casted_args->network_handle->network_config->flags.if_switching_to_ap == 0 &&
                    casted_args->network_handle->network_config->flags.if_switching_to_null == 0)
                {
                    if(xSemaphoreTake(casted_args->network_handle->wifi_sta_config->wifi_error_semaphore, 10))
                    {
                        if(casted_args->network_handle->wifi_sta_config->wifi_error == WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT)
                        {
                            xSemaphoreGive(casted_args->network_handle->wifi_sta_config->wifi_error_semaphore);
                            casted_args->network_handle->wifi_sta_config->number_of_reconnections_done = 0;
                            if(casted_args->network_handle->network_config->flags.if_connecting_via_nvs_creds == 1)
                            {
                                casted_args->network_handle->network_config->flags.if_connecting_via_nvs_creds = 0;
                                xSemaphoreGive(casted_args->network_handle->network_config->flags_semaphore);
                                nvs_handle_t nvs_wifi_handle;
                                esp_err_t nvs_err = nvs_open("WiFi", NVS_READONLY, &nvs_wifi_handle);
                                if(nvs_err != ESP_OK)
                                {
                                    ESP_LOGI("NVS ERROR", "Error occured in NETWORK_WS_req_erase_net_from_NVS");
                                }
                                else
                                {
                                    int nvs_order_num = NETWORK_find_net_in_NVS_list((char*)casted_args->network_handle->network_config->wifi_sta_config.sta.ssid,
                                    casted_args->network_handle->network_config->wifi_sta_config.sta.bssid, nvs_wifi_handle);
                                    NETWORK_erase_net_from_NVS(casted_args, nvs_order_num, nvs_wifi_handle);
                                }
                                
                            }
                            else
                            {
                                xSemaphoreGive(casted_args->network_handle->network_config->flags_semaphore);
                            }
                            *casted_args->network_handle->network_config->wifi_sta_config.sta.ssid = '\0';
                        }
                        else
                        {
                            xSemaphoreGive(casted_args->network_handle->wifi_sta_config->wifi_error_semaphore);
                            casted_args->network_handle->network_config->flags.if_sta_reconnecting = 1;
                            if(casted_args->network_handle->network_config->flags.if_in_ap == 1 && casted_args->network_handle->network_config->flags.if_in_sta == 1 && 
                                casted_args->network_handle->network_config->flags.if_http_server_client_is_connected == 0)
                                xTimerStop(casted_args->timer_handle->timer_vars->wifi_ap_switch_off_timer, 0);
                            xSemaphoreGive(casted_args->network_handle->network_config->flags_semaphore);
                            xEventGroupSetBits(casted_args->network_handle->network_config->network_events, WIFI_STA_TRY_CONNECT_TO_AP);
                            xTimerReset(casted_args->timer_handle->timer_vars->wifi_reconnect_timer, 0);
                            logs_post_log(casted_args, LOGS_WIFI_TRY_TO_RECONNECT);
                        }
                    }
                    
                    else
                        xSemaphoreGive(casted_args->network_handle->network_config->flags_semaphore);
                }
                
                else if(casted_args->network_handle->network_config->flags.if_sta_reconnecting == 1)
                {
                    
                    if((casted_args->network_handle->wifi_sta_config->number_of_reconnections_done > 3 && casted_args->network_handle->network_config->flags.if_in_sta == 1 &&
                        casted_args->network_handle->network_config->flags.if_in_ap == 1) || casted_args->network_handle->network_config->flags.if_in_ap == 0)
                        xEventGroupSetBits(casted_args->network_handle->network_config->network_events, WIFI_SWITCH_TO_NULL_MODE);
                    xSemaphoreGive(casted_args->network_handle->network_config->flags_semaphore);
                    xTimerReset(casted_args->timer_handle->timer_vars->wifi_reconnect_timer, 0);
                    
                    ESP_LOGI("TIMER", "TURNING BACK TO NULL");
                }
                    //else
                     //   xSemaphoreGive(casted_args->network_handle->network_config->flags_semaphore);
                //}
                else if(casted_args->network_handle->network_config->flags.if_sta_switch_to_other_network == 1)
                {
                    casted_args->network_handle->network_config->flags.if_sta_switch_to_other_network = 0;
                    xSemaphoreGive(casted_args->network_handle->network_config->flags_semaphore);
                    NETWORK_connect_to_chosen_access_point(casted_args);
                }
                else
                    xSemaphoreGive(casted_args->network_handle->network_config->flags_semaphore);
                      
            }
            if(casted_args->network_handle->server_config->http_server != NULL)
                httpd_queue_work(casted_args->network_handle->server_config->http_server, reply_network_connection, casted_args->network_handle);
            xEventGroupSetBits(casted_args->gpio_interface_handle->gpio_interface_events, BUTTON_NETSTATE_PRESSED);

        }
        
        
          
        else if((network_notification_bits & NETWORK_NVS_ERASE_NET) != 0)
        {
            NETWORK_WS_req_erase_net_from_NVS(casted_args);
        }
        else if((network_notification_bits & NETWORK_NVS_SHOW_ALL_NETS) != 0)
        {
            NETWORK_WS_req_show_all_nets(casted_args);
        }

        
    }
    esp_task_wdt_delete(NULL);
    casted_args->network_handle->network_interface_operation_task = NULL;
    xEventGroupSetBits(casted_args->network_handle->network_config->network_events, INTERFACE_OPERATION_TASK_WAS_DELETED);
    vTaskDelete(NULL);
}

void NETWORK_switching_modes_task(void* switching_task_args)
{
    esp_task_wdt_add(NULL);
    ContextManager* casted_args = (ContextManager*)switching_task_args;
    NETWORK_setup_wifi(casted_args);
    EventBits_t network_notification_bits = 0;
    while(1)
    {
        network_notification_bits = xEventGroupWaitBits(casted_args->network_handle->network_config->network_events, 
            WIFI_STA_STARTED|WIFI_AP_START|SERVER_START|WIFI_SWITCH_TO_STA_MODE|
            WIFI_SWITCH_TO_APSTA_MODE|WIFI_STA_STOPPED|SERVER_STOPPED|WIFI_SWITCH_MODE_AND_START|
            WIFI_SWITCH_TO_AP_MODE|WIFI_SWITCH_TO_NULL_MODE, pdTRUE, pdFALSE, pdMS_TO_TICKS(5000));
        esp_task_wdt_reset();
        if((network_notification_bits & WIFI_STA_STARTED) != 0)
        {
            esp_wifi_set_rssi_threshold(WIFI_SIGNAL_THERSHOLD);
            wifi_mode_t wifi_mod;
            esp_wifi_get_mode(&wifi_mod);
            EventBits_t bits = xEventGroupGetBits(casted_args->network_handle->network_config->network_events);
            if(bits & WIFI_STA_TRY_CONNECT_TO_AP)
                ESP_LOGI("IN SWITCH TASK", "YES");
            xEventGroupSetBits(casted_args->network_handle->network_config->network_events, WIFI_STA_TRY_CONNECT_TO_AP);
            if(xSemaphoreTake(casted_args->network_handle->network_config->flags_semaphore, 10))
            {
                if(casted_args->network_handle->network_config->flags.if_switching_to_sta != 0 ||
                   casted_args->network_handle->network_config->flags.if_switching_to_apsta != 0)
                {

                    if(wifi_mod == WIFI_MODE_APSTA)
                    {
                        if(casted_args->network_handle->network_config->flags.if_server_is_on == 1)
                        {
                            if(casted_args->network_handle->server_operation_task == NULL)
                                xTaskCreatePinnedToCore(NETWORK_server_operation_task, "Server_Operation_Task", 8192, (void*)casted_args, 8, &casted_args->network_handle->server_operation_task, 1);
                            if(casted_args->network_handle->network_interface_operation_task == NULL)
                                xTaskCreatePinnedToCore(NETWORK_interface_operation_task, "Interface_Operation_Task", 8192, (void*)casted_args, 8, &casted_args->network_handle->network_interface_operation_task, 1);
                            xTimerStart(casted_args->timer_handle->timer_vars->wifi_switching_permition_timer, 0);
                            casted_args->network_handle->network_config->flags.if_switching_to_apsta = 0;
                            casted_args->network_handle->network_config->flags.if_in_steady_state = 1;
                            casted_args->network_handle->network_config->switching_flags.if_in_steady_state = 1;
                            if(casted_args->network_handle->network_config->flags.if_sta_reconnecting == 1)
                                xTimerReset(casted_args->timer_handle->timer_vars->wifi_reconnect_timer, 0);
                        }
                            
                    }
                    else if(wifi_mod == WIFI_MODE_STA)
                    {
                        if(casted_args->network_handle->network_interface_operation_task == NULL)
                            xTaskCreatePinnedToCore(NETWORK_interface_operation_task, "Interface_Operation_Task", 8192, (void*)casted_args, 8, &casted_args->network_handle->network_interface_operation_task, 1);
                        xTimerStart(casted_args->timer_handle->timer_vars->wifi_switching_permition_timer, 0);
                        casted_args->network_handle->network_config->flags.if_switching_to_sta = 0;
                        casted_args->network_handle->network_config->flags.if_in_steady_state = 1;
                        casted_args->network_handle->network_config->switching_flags.if_in_steady_state = 1;
                        if(casted_args->network_handle->network_config->flags.if_sta_reconnecting == 1)
                            xTimerReset(casted_args->timer_handle->timer_vars->wifi_reconnect_timer, 0);
                        
                    }
                        
                    
                }
                xSemaphoreGive(casted_args->network_handle->network_config->flags_semaphore);
                
            }
            
        }

        else if((network_notification_bits & WIFI_STA_STOPPED) != 0)
        {
            ESP_LOGI("HERE", "IN WIFI_STA_STOPPED");
            if(xSemaphoreTake(casted_args->network_handle->network_config->flags_semaphore, pdMS_TO_TICKS(5000)))
            {
                
                if(casted_args->network_handle->network_config->flags.if_switching_to_sta == 1 || 
                    casted_args->network_handle->network_config->flags.if_switching_to_apsta == 1 ||
                    casted_args->network_handle->network_config->flags.if_switching_to_ap == 1 ||
                    casted_args->network_handle->network_config->flags.if_switching_to_null == 1)
                {
                    ESP_LOGI("WIFI AP STOPPED", "HERE IN SEMAPHORE");  
                    xEventGroupSetBits(casted_args->network_handle->network_config->network_events, WIFI_SWITCH_MODE_AND_START);
                }
                ESP_LOGI("STA", "station is OFF");
                xSemaphoreGive(casted_args->network_handle->network_config->flags_semaphore);
            }
            
        }

        if((network_notification_bits & WIFI_AP_START) != 0)
        {
            NETWORK_launch_http_server(casted_args);
        }

        else if((network_notification_bits & SERVER_START) != 0)
        {
            wifi_mode_t wifi_mod;
            esp_wifi_get_mode(&wifi_mod);
            if(xSemaphoreTake(casted_args->network_handle->network_config->flags_semaphore, 10))
            {
                if(casted_args->network_handle->network_config->flags.if_switching_to_apsta != 0 ||
                   casted_args->network_handle->network_config->flags.if_switching_to_ap != 0)
                {
                    if(wifi_mod == WIFI_MODE_APSTA)
                    {
                        if(casted_args->network_handle->network_config->flags.if_sta_is_on == 1)
                        {
                            if(casted_args->network_handle->server_operation_task == NULL)
                                xTaskCreatePinnedToCore(NETWORK_server_operation_task, "Server_Operation_Task", 8192, (void*)casted_args, 8, &casted_args->network_handle->server_operation_task, 1);
                            if(casted_args->network_handle->network_interface_operation_task == NULL)
                                xTaskCreatePinnedToCore(NETWORK_interface_operation_task, "Interface_Operation_Task", 8192, (void*)casted_args, 8, &casted_args->network_handle->network_interface_operation_task, 1);
                            xTimerStart(casted_args->timer_handle->timer_vars->wifi_switching_permition_timer, 0);
                            casted_args->network_handle->network_config->flags.if_switching_to_apsta = 0;
                            casted_args->network_handle->network_config->flags.if_in_steady_state = 1;
                            casted_args->network_handle->network_config->switching_flags.if_in_steady_state = 1;
                            if(casted_args->network_handle->network_config->flags.if_sta_reconnecting == 1)
                                xTimerReset(casted_args->timer_handle->timer_vars->wifi_reconnect_timer, 0);
                        }
                            
                    }
                    else if(wifi_mod == WIFI_MODE_AP)
                    {
                        if(casted_args->network_handle->server_operation_task == NULL)
                            xTaskCreatePinnedToCore(NETWORK_server_operation_task, "Server_Operation_Task", 8192, (void*)casted_args, 8, &casted_args->network_handle->server_operation_task, 1);
                        if(casted_args->network_handle->network_interface_operation_task == NULL)
                            xTaskCreatePinnedToCore(NETWORK_interface_operation_task, "Interface_Operation_Task", 8192, (void*)casted_args, 8, &casted_args->network_handle->network_interface_operation_task, 1);
                        xTimerStart(casted_args->timer_handle->timer_vars->wifi_switching_permition_timer, 0);
                        casted_args->network_handle->network_config->flags.if_switching_to_ap = 0;
                        casted_args->network_handle->network_config->flags.if_in_steady_state = 1;
                        casted_args->network_handle->network_config->switching_flags.if_in_steady_state = 1;
                        
                    }   
                       
                    
                }
                xSemaphoreGive(casted_args->network_handle->network_config->flags_semaphore);
                
            }
            
            
        }
        else if((network_notification_bits & SERVER_STOPPED))
        {
            ESP_LOGI("HERE", "IN WIFI_AP_STOPPED");
            if(xSemaphoreTake(casted_args->network_handle->network_config->flags_semaphore, pdMS_TO_TICKS(5000)))
            {
                if(casted_args->network_handle->network_config->flags.if_switching_to_sta == 1 || 
                    casted_args->network_handle->network_config->flags.if_switching_to_apsta == 1 ||
                    casted_args->network_handle->network_config->flags.if_switching_to_ap == 1 ||
                    casted_args->network_handle->network_config->flags.if_switching_to_null == 1)
                {
                    ESP_LOGI("WIFI AP STOPPED", "HERE IN SEMAPHORE");
                    xEventGroupSetBits(casted_args->network_handle->network_config->network_events, WIFI_SWITCH_MODE_AND_START);
                }
                xSemaphoreGive(casted_args->network_handle->network_config->flags_semaphore);
            }
            xEventGroupSetBits(casted_args->gpio_interface_handle->gpio_interface_events, BUTTON_NETSTATE_PRESSED);

        }

        if((network_notification_bits & WIFI_SWITCH_TO_APSTA_MODE) != 0 || (network_notification_bits & WIFI_SWITCH_TO_STA_MODE) != 0 ||
        (network_notification_bits & WIFI_SWITCH_TO_AP_MODE) != 0 || (network_notification_bits & WIFI_SWITCH_TO_NULL_MODE) != 0)
        {
            EventBits_t bits = xEventGroupGetBits(casted_args->network_handle->network_config->network_events);
            if(bits & WIFI_STA_TRY_CONNECT_TO_AP)
                ESP_LOGI("IN SWITCHingntjf", "YES");
            EventBits_t check_bits = network_notification_bits & (WIFI_SWITCH_TO_APSTA_MODE|WIFI_SWITCH_TO_STA_MODE|WIFI_SWITCH_TO_AP_MODE|WIFI_SWITCH_TO_NULL_MODE);
            void (*SWITCH_FUNC)(ContextManager*) = NULL;
            switch (check_bits)
            {
                case WIFI_SWITCH_TO_APSTA_MODE:
                {
                    SWITCH_FUNC = SWITCH_WIFI_MODE(APSTA);
                    break;
                }
                case WIFI_SWITCH_TO_STA_MODE:
                {
                    SWITCH_FUNC = SWITCH_WIFI_MODE(STA);
                    break;
                }
                case WIFI_SWITCH_TO_AP_MODE:
                {
                    SWITCH_FUNC = SWITCH_WIFI_MODE(AP);
                    break;
                }
                case WIFI_SWITCH_TO_NULL_MODE:
                {
                    SWITCH_FUNC = SWITCH_WIFI_MODE(NULL);
                    break;
                }
            }
        

            if(SWITCH_FUNC != NULL)
            {
                wifi_mode_t wifi_mod;
                esp_wifi_get_mode(&wifi_mod);
                if(casted_args->network_handle->network_config->switching_flags.if_in_steady_state == 1 && casted_args->network_handle->network_config->switching_flags.if_switching_allowed == 1)
                {
                    SWITCH_FUNC(casted_args);
                    xEventGroupClearBits(casted_args->network_handle->network_config->network_events, check_bits);
                }
                else
                {
                    xEventGroupSetBits(casted_args->network_handle->network_config->network_events, check_bits);
                }
            }
        }

        if((network_notification_bits & WIFI_SWITCH_MODE_AND_START) != 0)
        {
            ESP_LOGI("HERE", "WIFI_SWITCH_MODE_AND_START");
            if(xSemaphoreTake(casted_args->network_handle->network_config->sta_semaphore, pdMS_TO_TICKS(10000)))
            {
                xSemaphoreGive(casted_args->network_handle->network_config->sta_semaphore);
                ESP_LOGI("IN MIDDEL FIGNYA", "DOING");
                if (xSemaphoreTake(casted_args->network_handle->network_config->server_semaphore, pdMS_TO_TICKS(10000)))
                {
                    xSemaphoreGive(casted_args->network_handle->network_config->server_semaphore);
                    ESP_LOGI("IN FIGNYA", "DOING");
                    esp_wifi_deinit();
                    wifi_init_config_t wifi_config = WIFI_INIT_CONFIG_DEFAULT();
                    wifi_config.wifi_task_core_id = 1;
                    esp_wifi_init(&wifi_config);
                    ESP_LOGI("Relevant WIFI channel", "%d", casted_args->network_handle->network_config->prev_sta_channel);
                    if(casted_args->network_handle->network_config->flags.if_switching_to_apsta == 1)
                    {
                        casted_args->network_handle->network_config->flags.if_in_ap = 1;
                        casted_args->network_handle->network_config->flags.if_in_sta = 1;
                        casted_args->network_handle->network_config->wifi_sta_config.sta.channel = casted_args->network_handle->network_config->prev_sta_channel;
                        casted_args->network_handle->network_config->wifi_ap_config.ap.channel = casted_args->network_handle->network_config->prev_sta_channel;
                        esp_wifi_set_mode(WIFI_MODE_APSTA);
                        esp_wifi_set_config(WIFI_IF_STA, &casted_args->network_handle->network_config->wifi_sta_config);
                        esp_wifi_set_config(WIFI_IF_AP, &casted_args->network_handle->network_config->wifi_ap_config);
                        esp_wifi_start();
                        
                    }
                    else if(casted_args->network_handle->network_config->flags.if_switching_to_sta == 1)
                    {
                        casted_args->network_handle->network_config->flags.if_in_ap = 0;
                        casted_args->network_handle->network_config->flags.if_in_sta = 1;
                        casted_args->network_handle->network_config->wifi_sta_config.sta.channel = casted_args->network_handle->network_config->prev_sta_channel;
                        esp_wifi_set_mode(WIFI_MODE_STA);
                        esp_wifi_set_config(WIFI_IF_STA, &casted_args->network_handle->network_config->wifi_sta_config);
                        esp_wifi_start();
                        
                    }
                    else if(casted_args->network_handle->network_config->flags.if_switching_to_ap == 1)
                    {
                        casted_args->network_handle->network_config->flags.if_in_ap = 1;
                        casted_args->network_handle->network_config->flags.if_in_sta = 0;
                        casted_args->network_handle->network_config->wifi_ap_config.ap.channel = casted_args->network_handle->network_config->prev_sta_channel;
                        esp_wifi_set_mode(WIFI_MODE_AP);
                        esp_wifi_set_config(WIFI_IF_AP, &casted_args->network_handle->network_config->wifi_ap_config);
                        esp_wifi_start();
                    }
                    else if(casted_args->network_handle->network_config->flags.if_switching_to_null == 1)
                    {
                        
                        casted_args->network_handle->network_config->flags.if_in_ap = 0;
                        casted_args->network_handle->network_config->flags.if_in_sta = 0;
                        esp_wifi_set_mode(WIFI_MODE_NULL);
                        xTimerStart(casted_args->timer_handle->timer_vars->wifi_switching_permition_timer, 0);
                        casted_args->network_handle->network_config->flags.if_switching_to_null = 0;
                        casted_args->network_handle->network_config->flags.if_in_steady_state = 1;
                        casted_args->network_handle->network_config->switching_flags.if_in_steady_state = 1;
                        
                    }
                    
                }
                else
                    esp_restart();

                xEventGroupClearBits(casted_args->network_handle->network_config->network_events, WIFI_SWITCH_MODE_AND_START);
            }

            else
                esp_restart();
        }
        
    }

    esp_task_wdt_delete(casted_args->network_handle->server_operation_task);
    vTaskDelete(casted_args->network_handle->server_operation_task);
    casted_args->network_handle->server_operation_task = NULL;
    nvs_flash_erase();
    nvs_flash_deinit();

}

bool NETWORK_DNS_check_if_AAAA_request(char* query, int packet_len)
{
    if(packet_len < 16) return false;
    int pos = 12;
    bool done = false;
    while (pos < packet_len && !done)
    {
        if (query[pos] == 0)                { pos++; done = true; }
        else if ((query[pos] & 0xC0) == 0xC0) { pos += 2; done = true; }
        else                                 pos += (uint8_t)query[pos] + 1;
    }
    if (!done || pos + 2 > packet_len) return false;
    uint16_t QTYPE = ((uint8_t)query[pos] << 8) | (uint8_t)query[pos + 1];
    return (QTYPE == 28);
}

void NETWORK_DNS_task(void* network_task_args)
{
    ContextManager* context = (ContextManager*)network_task_args;
    char buffer[512];
    while(1)
    {
        struct sockaddr_in from;
        size_t from_size = sizeof(from);
        int packet_len = recvfrom(context->network_handle->server_config->dns_socket, buffer, sizeof(buffer), 0, (struct sockaddr*)&from, (socklen_t*)&from_size);
        if(packet_len<0)
        {
            break;
        }
        else if(packet_len>0)
        {
            if(NETWORK_DNS_check_if_AAAA_request(buffer, packet_len) == false)
            {
                buffer[2] = 0x81;
                buffer[3] = 0x80;
                buffer[6]  = 0x00;
                buffer[7]  = 0x01;  // ANCOUNT = 1
                buffer[8]  = 0x00;
                buffer[9]  = 0x00;  // NSCOUNT = 0
                buffer[10] = 0x00;
                buffer[11] = 0x00;  // ARCOUNT = 0  ← важно!
                char* cursor = buffer + 12;
                while(*cursor != 0x00)
                {
                    cursor++;
                }
                cursor++;
                cursor += 4;
                *cursor = 0xC0;
                cursor++;
                *cursor = 0x0C;
                cursor++;
                *cursor = 0x00;
                cursor++;
                *cursor = 0x01;
                cursor++;
                *cursor = 0x00; cursor++;
                *cursor = 0x01; cursor++;
                *cursor = 0x00;
                cursor++;
                *cursor = 0x00;
                cursor++;
                *cursor = 0x00;
                cursor++;
                *cursor = 0x3C;
                cursor++;
                *cursor = 0x00;
                cursor++;
                *cursor = 0x04;
                cursor++;
                memcpy(cursor, &context->network_handle->server_config->host_ip_addr.addr, sizeof(uint32_t));
                cursor += 4;
                size_t packet_size = cursor-buffer;
                sendto(context->network_handle->server_config->dns_socket, buffer, packet_size, 0, (struct sockaddr*)&from, from_size);
            }
            else
            {
                buffer[2] = (buffer[2] & 0x01) | 0x80;

                buffer[3] = 0x80;

                buffer[6]  = 0x00;
                buffer[7]  = 0x00;
                buffer[8]  = 0x00;
                buffer[9]  = 0x00;
                buffer[10] = 0x00;
                buffer[11] = 0x00;
                sendto(context->network_handle->server_config->dns_socket, buffer, packet_len, 0, (struct sockaddr*)&from, from_size);
            }
            
        }
        
    }
    context->network_handle->dns_task = NULL;
    vTaskDelete(NULL);
}

void context_NETWORK_init(ContextManager* context)
{
    context->network_handle = (NETWORK_handle_t*)heap_caps_malloc(sizeof(NETWORK_handle_t), MALLOC_CAP_8BIT);
    context->network_handle->network_config = (NETWORK_variables*)heap_caps_malloc(sizeof(NETWORK_variables), MALLOC_CAP_8BIT);
    context->network_handle->wifi_sta_config = (STATION_variables*)heap_caps_malloc(sizeof(STATION_variables), MALLOC_CAP_8BIT);
    context->network_handle->server_config = (SERVER_variables*)heap_caps_malloc(sizeof(SERVER_variables), MALLOC_CAP_8BIT);
    context->network_handle->network_mqtt_vars = (NETWORK_mqtt_variables*)heap_caps_malloc(sizeof(NETWORK_mqtt_variables), MALLOC_CAP_8BIT);
    context->network_handle->wifi_sta_config->all_access_points = NULL;
    context->network_handle->wifi_sta_config->number_of_access_points = 0;
    context->network_handle->wifi_sta_config->amount_of_nvs_stored = 0;
    memset(context->network_handle->wifi_sta_config->all_occupied_nvs_numbers, 0, 9);
    context->network_handle->network_config->network_events = xEventGroupCreate();
    context->network_handle->server_config->if_http_server_launched = false;
    context->network_handle->server_config->command_queue = xQueueCreate(10, sizeof(char*));
    xQueueReset(context->network_handle->server_config->command_queue);
    context->network_handle->server_config->number_of_commands_queued = 0;
    context->network_handle->server_config->server_events = xEventGroupCreate();
    context->network_handle->server_config->socket_message = xQueueCreate(1, sizeof(slated_message));
    context->network_handle->server_config->http_server = NULL;
    context->network_handle->server_config->dns_socket = -1;
    context->network_handle->server_config->cnct_sess_sockfd = -1;
    context->network_handle->server_config->logs_sess_sockfd = -1;
    context->network_handle->wifi_sta_config->wifi_error = -1;
    memset(&context->network_handle->network_config->wifi_sta_config, 0, sizeof(context->network_handle->network_config->wifi_sta_config));
    *context->network_handle->network_config->wifi_sta_config.sta.ssid = '\0';
    context->network_handle->wifi_sta_config->wifi_error_semaphore = xSemaphoreCreateBinary();
    if(context->network_handle->wifi_sta_config->wifi_error_semaphore != NULL)
        xSemaphoreGive(context->network_handle->wifi_sta_config->wifi_error_semaphore);
    context->network_handle->network_config->flags_semaphore = xSemaphoreCreateBinary();
    if(context->network_handle->network_config->flags_semaphore != NULL)
        xSemaphoreGive(context->network_handle->network_config->flags_semaphore);
    memset(&context->network_handle->network_config->flags, 0, sizeof(context->network_handle->network_config->flags));
    memset(&context->network_handle->network_config->switching_flags, 0, sizeof(context->network_handle->network_config->switching_flags));
    context->network_handle->network_config->flags.if_in_ap = 1;
    context->network_handle->network_config->flags.if_in_sta = 1;
    context->network_handle->network_config->flags.if_switching_to_apsta = 1;
    context->network_handle->wifi_sta_config->number_of_reconnections_done = 0;
    memset(&context->network_handle->network_mqtt_vars->mqtt_flags, 0, sizeof(context->network_handle->network_mqtt_vars->mqtt_flags));
    context->network_handle->network_mqtt_vars->mqtt_message = xQueueCreate(1, sizeof(char*));
    context->network_handle->network_mqtt_vars->mqtt_flags_semaphore = xSemaphoreCreateBinary();
    if(context->network_handle->network_mqtt_vars->mqtt_flags_semaphore != NULL)
        xSemaphoreGive(context->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
    context->network_handle->mqtt_task = NULL;
    context->network_handle->network_interface_operation_task = NULL;
    context->network_handle->dns_task = NULL;
    context->network_handle->server_operation_task = NULL;
    context->network_handle->network_config->server_semaphore = xSemaphoreCreateBinary();
    context->network_handle->network_config->sta_semaphore = xSemaphoreCreateBinary();
    if(context->network_handle->network_config->server_semaphore != NULL)
        xSemaphoreGive(context->network_handle->network_config->server_semaphore);
    if(context->network_handle->network_config->sta_semaphore != NULL)
        xSemaphoreGive(context->network_handle->network_config->sta_semaphore);
    context->network_handle->network_mqtt_vars->mqtt_event_group = xEventGroupCreate();
    context->network_handle->network_mqtt_vars->mqtt_command_queue = xQueueCreate(10, sizeof(char*));
    context->network_handle->network_mqtt_vars->mqtt_reply_queue = xQueueCreate(10, sizeof(uint8_t));
    context->network_handle->network_mqtt_vars->mqtt_client = NULL;
}

void NETWORK_start(ContextManager* context)
{
    
    xTaskCreatePinnedToCore(NETWORK_switching_modes_task, "Switching_Modes_Task", 8192, (void*)context, 10, &context->network_handle->switching_modes_task, 1);
}

void logs_post_log(ContextManager* context, logs_event_t event)
{
    esp_event_post_to(context->logs_handle->logs_vars->logs_event_loop, LOG_SYSTEM_EVENT, event, NULL, 0, 0);
}
void logs_put_in_respect_to_code(ContextManager* context, char* code)
{
    if(strcmp(code, "n01/") == 0)
        ESP_LOGI("SMART LOG", "WiFi station launched");
    else if(strcmp(code, "n02/") == 0)
        ESP_LOGI("SMART LOG", "WiFi access point launched. Host IP : " IPSTR, IP2STR(&context->network_handle->server_config->host_ip_addr));
    else if(strcmp(code, "n03/") == 0)
        ESP_LOGI("SMART LOG", "HTTP server launched");
    else if(strcmp(code, "n04/") == 0)
        ESP_LOGI("SMART LOG", "Websocket logs session launched");
    else if(strcmp(code, "n05/") == 0)
        ESP_LOGI("SMART LOG", "Websocket connection session closed");
    else if(strcmp(code, "n06/") == 0)
        ESP_LOGI("SMART LOG", "Websocket logs session closed");
    else if(strcmp(code, "n07/") == 0)
        ESP_LOGI("SMART LOG", "MQTT data is sending");
    else if(strcmp(code, "n08/") == 0)
        ESP_LOGI("SMART LOG", "MQTT logs are sending");
    else if(strcmp(code, "n11/") == 0)
        ESP_LOGI("SMART LOG", "HTTP server stopped");
    else if(strcmp(code, "n12/") == 0)
        ESP_LOGI("SMART LOG", "WiFi access point stopped");
    else if(strcmp(code, "n13/") == 0)
        ESP_LOGI("SMART LOG", "MQTT TLS error occured");
    else if(strcmp(code, "n14/") == 0)
        ESP_LOGI("SMART LOG", "MQTT connection refuse");
    else if(strcmp(code, "n15/") == 0)
        ESP_LOGI("SMART LOG", "MQTT can't subscribe topic");
    else if(strcmp(code, "n16/") == 0)
        ESP_LOGI("SMART LOG", "MQTT data is sent");
    else if(strcmp(code, "n17/") == 0)
        ESP_LOGI("SMART LOG", "MQTT subsribed the topic");
    else if(strcmp(code, "n18/") == 0)
        ESP_LOGI("SMART LOG", "WiFi STA try to reconnect to assigned network");
    else if(strcmp(code, "n19/") == 0)
        ESP_LOGI("SMART LOG", "MQTT try to reconnect to broker");
    else if(strcmp(code, "n20/") == 0)
        ESP_LOGI("SMART LOG", "MQTT broker reconnect completed");
    else if(strcmp(code, "n21/") == 0)
        ESP_LOGI("SMART LOG", "MQTT resources released");
    else if(strcmp(code, "n23/") == 0)
        ESP_LOGI("SMART LOG", "WIFI disconnected due to low rssi");
    else if(strstr(code, "n10") == code)
        ESP_LOGI("SMART LOG", "%S", code);
    else if(strcmp(code, "l/") == 0)
        ESP_LOGI("SMART LOG", "LED blink registered");
    else if(strlen(code)>4)
    {
        char add_buf[40];
        int num = 0;
        if(sscanf(code, "n09(%s)/", add_buf) == 1)
        {
            ESP_LOGI("SMART LOG", "Connected to WLAN : %s", add_buf);
        }
        else if(sscanf(code, "n10(%s:%d)/", add_buf, &num) == 2)
        {
            ESP_LOGI("SMART LOG", "Disconnected from the WLAN : %s due to error %d", add_buf, num);
        }
    }
}
void decoding_logs_task(void* args)
{
    ContextManager* context = (ContextManager*)args;
    char* cursor = context->logs_handle->logs_vars->console_cursor;
    bool already_in_proc = false;
    while(1)
    {
        if(already_in_proc == false)
        {
            ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
            already_in_proc = true;
            ESP_LOGI("MESSAGE", "SIZE: %d", strlen(context->logs_handle->logs_vars->console_cursor));
        }
        if(xSemaphoreTake(context->logs_handle->logs_vars->logs_semaphore, portMAX_DELAY))
        {
            cursor = context->logs_handle->logs_vars->console_cursor;
            if(*cursor == '\0')
            {
                already_in_proc = false;
                xSemaphoreGive(context->logs_handle->logs_vars->logs_semaphore);
                continue;
            }
            
            else
            {
                char* delimiter = strchr(cursor, '/');
                int spaned_size = delimiter-cursor+1;
                char* message = (char*)heap_caps_malloc(spaned_size+1, MALLOC_CAP_8BIT);
                memcpy(message, cursor, spaned_size);
                message[spaned_size] = '\0';
                cursor = delimiter+1;
                context->logs_handle->logs_vars->console_cursor = cursor;
                if(*cursor == '\0')
                {
                    already_in_proc = false;
                }
                xSemaphoreGive(context->logs_handle->logs_vars->logs_semaphore);
                logs_put_in_respect_to_code(context, message);
                heap_caps_free(message);
            }
            
        }
        
    }
}

void logs_event_handler_func(void* event_handler_arg, esp_event_base_t event_base, int32_t event_id, void* event_data)
{
    ContextManager* casted_user_args = (ContextManager*)event_handler_arg;
    if(xSemaphoreTake(casted_user_args->logs_handle->logs_vars->logs_semaphore, 10))
    {
        
        if(event_id == LOGS_WIFI_STATION_LAUNCHED)
        {
            strcat(casted_user_args->logs_handle->logs_vars->logs, "n01/");
            xEventGroupSetBits(casted_user_args->logs_handle->logs_vars->logs_event_group, LOGS_NEW_LOG);
        }
        if(event_id == LOGS_WIFI_ACCESS_POINT_LAUNCHED)
        {
            strcat(casted_user_args->logs_handle->logs_vars->logs, "n02/");
            xEventGroupSetBits(casted_user_args->logs_handle->logs_vars->logs_event_group, LOGS_NEW_LOG);
        }
        if(event_id == LOGS_HTTP_SERVER_STARTED)
        {
            strcat(casted_user_args->logs_handle->logs_vars->logs, "n03/");
            xEventGroupSetBits(casted_user_args->logs_handle->logs_vars->logs_event_group, LOGS_NEW_LOG);
        }

        else if(event_id == LOGS_HTTP_SERVER_STOPPED)
        {
            strcat(casted_user_args->logs_handle->logs_vars->logs, "n11/");
            xEventGroupSetBits(casted_user_args->logs_handle->logs_vars->logs_event_group, LOGS_NEW_LOG);
        }

        if(event_id == LOGS_ENABLE_WS_READING)
        {
            strcat(casted_user_args->logs_handle->logs_vars->logs, "n04/");
            xEventGroupSetBits(casted_user_args->logs_handle->logs_vars->logs_event_group, LOGS_NEW_LOG);
        }
        if(event_id == LOGS_WS_CONNECTION_SESSION_CLOSED)
        {
            strcat(casted_user_args->logs_handle->logs_vars->logs, "n05/");
            xEventGroupSetBits(casted_user_args->logs_handle->logs_vars->logs_event_group, LOGS_NEW_LOG);
        }
        if(event_id == LOGS_WS_LOGS_SESSION_CLOSED)
        {
            casted_user_args->logs_handle->logs_vars->enabled_ws_client_logs_display = 0;
            strcat(casted_user_args->logs_handle->logs_vars->logs, "n06/");
            xEventGroupSetBits(casted_user_args->logs_handle->logs_vars->logs_event_group, LOGS_NEW_LOG);
        }

        if(event_id == LOGS_MQTT_DATA_NEED_TO_SEND)
        {
            strcat(casted_user_args->logs_handle->logs_vars->logs, "n07/");
            xEventGroupSetBits(casted_user_args->logs_handle->logs_vars->logs_event_group, LOGS_NEW_LOG);
        }

        if(event_id == LOGS_MQTT_LOGS_NEED_TO_SEND)
        {
            strcat(casted_user_args->logs_handle->logs_vars->logs, "n08/");
            xEventGroupSetBits(casted_user_args->logs_handle->logs_vars->logs_event_group, LOGS_NEW_LOG);
        }

        if(event_id == LOGS_WIFI_STATION_CONNECTION_COMPLETED)
        {
            char log[50];
            int log_len = sprintf(log, "n09(%s)/", casted_user_args->network_handle->wifi_sta_config->latest_ssid);
            strcat(casted_user_args->logs_handle->logs_vars->logs, log);
            xEventGroupSetBits(casted_user_args->logs_handle->logs_vars->logs_event_group, LOGS_NEW_LOG);
        }

        if(event_id == LOGS_WIFI_STATION_DISCONNECTED)
        {
            char log[50];
            int log_len = sprintf(log, "n10(%s:%d)/", casted_user_args->network_handle->wifi_sta_config->latest_ssid, casted_user_args->network_handle->wifi_sta_config->wifi_error);
            strcat(casted_user_args->logs_handle->logs_vars->logs, log);
            xEventGroupSetBits(casted_user_args->logs_handle->logs_vars->logs_event_group, LOGS_NEW_LOG);
        }


        if(event_id == LOGS_WIFI_ACCESS_POINT_STOPPED)
        {
            strcat(casted_user_args->logs_handle->logs_vars->logs, "n12/");
            xEventGroupSetBits(casted_user_args->logs_handle->logs_vars->logs_event_group, LOGS_NEW_LOG);
        }

        else if(event_id == LOGS_MQTT_DISCONNECTED_DUE_TO_TLS)
        {
            strcat(casted_user_args->logs_handle->logs_vars->logs, "n13/");
            xEventGroupSetBits(casted_user_args->logs_handle->logs_vars->logs_event_group, LOGS_NEW_LOG);
        }

        else if(event_id == LOGS_MQTT_DISCONNECTED_DUE_TO_CONNECTION_REFUSE)
        {
            strcat(casted_user_args->logs_handle->logs_vars->logs, "n14/");
            xEventGroupSetBits(casted_user_args->logs_handle->logs_vars->logs_event_group, LOGS_NEW_LOG);
        }

        if(event_id == LOGS_MQTT_SENT)
        {
            strcat(casted_user_args->logs_handle->logs_vars->logs, "n16/");
            xEventGroupSetBits(casted_user_args->logs_handle->logs_vars->logs_event_group, LOGS_NEW_LOG);
        }

        if(event_id == LOGS_MQTT_SUBSCRIBED)
        {
            strcat(casted_user_args->logs_handle->logs_vars->logs, "n17/");
            xEventGroupSetBits(casted_user_args->logs_handle->logs_vars->logs_event_group, LOGS_NEW_LOG);
        }

        else if(event_id == LOGS_MQTT_CANT_SUBSCRIBE)
        {
            strcat(casted_user_args->logs_handle->logs_vars->logs, "n15/");
            xEventGroupSetBits(casted_user_args->logs_handle->logs_vars->logs_event_group, LOGS_NEW_LOG);
        }

        if(event_id == LOGS_WIFI_TRY_TO_RECONNECT)
        {
            strcat(casted_user_args->logs_handle->logs_vars->logs, "n18/");
            xEventGroupSetBits(casted_user_args->logs_handle->logs_vars->logs_event_group, LOGS_NEW_LOG);
        }

        if(event_id == LOGS_MQTT_TRY_TO_RECONNECT_TO_BROKER)
        {
            strcat(casted_user_args->logs_handle->logs_vars->logs, "n19/");
            xEventGroupSetBits(casted_user_args->logs_handle->logs_vars->logs_event_group, LOGS_NEW_LOG);
        }
        
        if(event_id == LOGS_MQTT_BROKER_RECONNECT_COMPLETED)
        {
            strcat(casted_user_args->logs_handle->logs_vars->logs, "n20/");
            xEventGroupSetBits(casted_user_args->logs_handle->logs_vars->logs_event_group, LOGS_NEW_LOG);
        }
        
        if(event_id == LOGS_MQTT_RESOURCES_RELEASED)
        {
            strcat(casted_user_args->logs_handle->logs_vars->logs, "n21/");
            xEventGroupSetBits(casted_user_args->logs_handle->logs_vars->logs_event_group, LOGS_NEW_LOG);
        }

        if(event_id == LOGS_WIFI_SCAN_COMPLETED)
        {
            strcat(casted_user_args->logs_handle->logs_vars->logs, "n22/");
            xEventGroupSetBits(casted_user_args->logs_handle->logs_vars->logs_event_group, LOGS_NEW_LOG);
        }

        if(event_id == LOGS_WIFI_DISCONNECT_DUE_TO_LOW_RSSI)
        {
            strcat(casted_user_args->logs_handle->logs_vars->logs, "n23/");
            xEventGroupSetBits(casted_user_args->logs_handle->logs_vars->logs_event_group, LOGS_NEW_LOG);
        }

        if(event_id == LOGS_WIFI_TRY_TO_CONNECT)
        {
            strcat(casted_user_args->logs_handle->logs_vars->logs, "n24/");
            xEventGroupSetBits(casted_user_args->logs_handle->logs_vars->logs_event_group, LOGS_NEW_LOG);
        }

        if(event_id == LOGS_TEMPERATURE_RECORD)
        {
            char log[10];
            if(xSemaphoreTake(casted_user_args->temp_control_handle->temp_semaphore, 10))
            {
                snprintf(log, 9, "t%.1f/", casted_user_args->temp_control_handle->temp_val);
                xSemaphoreGive(casted_user_args->temp_control_handle->temp_semaphore);
            }
            strcat(casted_user_args->logs_handle->logs_vars->logs, log);
            xEventGroupSetBits(casted_user_args->logs_handle->logs_vars->logs_event_group, LOGS_NEW_LOG);
        }

        if(event_id == LOGS_LED_BLINK_REGISTERED)
        {
            strcat(casted_user_args->logs_handle->logs_vars->logs, "l/\0");
            xEventGroupSetBits(casted_user_args->logs_handle->logs_vars->logs_event_group, LOGS_NEW_LOG);
        }
        
        xSemaphoreGive(casted_user_args->logs_handle->logs_vars->logs_semaphore);
    }
    
}

void shift_logs_buffer(LOGS_handle_t* logs_handle)
{
    if(xSemaphoreTake(logs_handle->logs_vars->logs_semaphore, pdMS_TO_TICKS(5000)))
    {
        char* cursor = logs_handle->logs_vars->logs + MAX_LOG_BUFFER_SIZE/2;
        while((strlen(logs_handle->logs_vars->logs)-strlen(cursor)) < MAX_LOG_BUFFER_SIZE/2 || *cursor != '/')
            cursor++;
        if(*cursor == '/')
            cursor++;
        size_t encompased_size = strlen(logs_handle->logs_vars->logs)-strlen(cursor);
        size_t remaining_len = strlen(cursor);
        memmove(logs_handle->logs_vars->logs, cursor, remaining_len+1);
        if(logs_handle->logs_vars->console_cursor - logs_handle->logs_vars->logs > encompased_size)
            logs_handle->logs_vars->console_cursor -= encompased_size;
        else
            logs_handle->logs_vars->console_cursor = logs_handle->logs_vars->logs;
        if(logs_handle->logs_vars->ws_cursor - logs_handle->logs_vars->logs > encompased_size)
            logs_handle->logs_vars->ws_cursor -= encompased_size;
        else
            logs_handle->logs_vars->ws_cursor = logs_handle->logs_vars->logs;
        if(logs_handle->logs_vars->mqtt_cursor - logs_handle->logs_vars->logs > encompased_size)
            logs_handle->logs_vars->mqtt_cursor -= encompased_size;
        else
            logs_handle->logs_vars->mqtt_cursor = logs_handle->logs_vars->logs;
        xSemaphoreGive(logs_handle->logs_vars->logs_semaphore);
    }
    
}

BaseType_t logs_mqtt_check_if_needed_to_send(ContextManager* context)
{
    if(xSemaphoreTake(context->logs_handle->logs_vars->logs_semaphore, pdMS_TO_TICKS(5000)))
    {
        if(*context->logs_handle->logs_vars->mqtt_cursor == '\0')
        {
            xSemaphoreGive(context->logs_handle->logs_vars->logs_semaphore);
            return pdFALSE;
        }
        char* cursor = context->logs_handle->logs_vars->mqtt_cursor;
        char* text_buffer = (char*)heap_caps_malloc(900 * sizeof(char), MALLOC_CAP_8BIT);
        if(text_buffer != NULL)
        {
            text_buffer[0] = '\0';
            while(*cursor != '\0')
            {
                char* delimiter = strchr(cursor, '/');
                int spaned_size = delimiter-cursor+1;
                char* message = (char*)heap_caps_malloc(spaned_size+1, MALLOC_CAP_8BIT);
                memcpy(message, cursor, spaned_size);
                message[spaned_size] = '\0';
                if(strcmp(message, "l/")!=0)
                {
                    if(strlen(text_buffer) > 800)
                    {
                        text_buffer[0] = '\0';
                    }
                    strcat(text_buffer, message);
                }
                cursor = delimiter+1;
                ESP_LOGI("MQTT", "%s", message);
                heap_caps_free(message);
            }
            context->logs_handle->logs_vars->mqtt_cursor = cursor;
            xSemaphoreGive(context->logs_handle->logs_vars->logs_semaphore);
            if(strlen(text_buffer) == 0 || context->network_handle->network_mqtt_vars->mqtt_flags.mqtt_convey_enabled == 0)
            {
                heap_caps_free(text_buffer);
                return pdFALSE;
            }
            if(xQueueSend(context->network_handle->network_mqtt_vars->mqtt_message, &text_buffer, 10) == pdTRUE)
            {
                return pdTRUE;
            }
            else
                heap_caps_free(text_buffer);
            
        }
        else
            xSemaphoreGive(context->logs_handle->logs_vars->logs_semaphore);

        
    }
    return pdFALSE;
}

void LOGS_task_func(void* args)
{
    ContextManager* casted_args = (ContextManager*)args;
    EventBits_t logs_event_bits;
    esp_task_wdt_add(NULL);
    while(1)
    {
        logs_event_bits = xEventGroupWaitBits(casted_args->logs_handle->logs_vars->logs_event_group, 
        LOGS_NEW_LOG|LOGS_MQTT_NEED_TO_SEND_LOGS, pdTRUE, pdFALSE, pdMS_TO_TICKS(5000));
        esp_task_wdt_reset();
        if((logs_event_bits & LOGS_NEW_LOG) != 0)
        {
            if(casted_args->logs_handle->logs_vars->enabled_console_logs_display == 1)
            {
                xTaskNotifyGive(casted_args->logs_handle->logs_decode_task);
            }
            if(casted_args->logs_handle->logs_vars->enabled_ws_client_logs_display == 1)
            {
                if(xSemaphoreTake(casted_args->logs_handle->logs_vars->logs_semaphore, pdMS_TO_TICKS(5000)))
                {
                    slated_message message;
                    message.intention = WS_SEND_LOGS;
                    message.text = heap_caps_malloc(1024 * sizeof(char), MALLOC_CAP_8BIT);
                    snprintf(message.text, 1023, "%s", casted_args->logs_handle->logs_vars->ws_cursor);
                    casted_args->logs_handle->logs_vars->ws_cursor = casted_args->logs_handle->logs_vars->logs + strlen(casted_args->logs_handle->logs_vars->logs);
                    xSemaphoreGive(casted_args->logs_handle->logs_vars->logs_semaphore);
                    if(xQueueSend(casted_args->network_handle->server_config->socket_message, &message, 10) != pdTRUE)
                    {
                        heap_caps_free(message.text);
                        message.text = NULL;
                    }
                        
                    if(casted_args->network_handle->server_config->http_server != NULL )
                    {
                        if(httpd_queue_work(casted_args->network_handle->server_config->http_server, send_logs_to_ws_client, (void*)casted_args) != ESP_OK)
                        {
                            if(xQueueReceive(casted_args->network_handle->server_config->socket_message, &message, 10) == pdTRUE)
                            {
                                if(message.text != NULL)
                                {
                                    heap_caps_free(message.text);
                                }
                                    
                            }
                                
                        }
                    }
                    else if(xQueueReceive(casted_args->network_handle->server_config->socket_message, &message, 10) == pdTRUE)
                    {
                        if(message.text != NULL)
                        {
                            heap_caps_free(message.text);
                        }

                    }
                    
                }
                
            }
        }
        if((logs_event_bits & LOGS_MQTT_NEED_TO_SEND_LOGS) != 0 && casted_args->logs_handle->logs_vars->enabled_mqtt_client_logs_display == 1 )
        {
            if(logs_mqtt_check_if_needed_to_send(casted_args))
            {
                xEventGroupSetBits(casted_args->network_handle->network_mqtt_vars->mqtt_event_group, MQTT_SEND_LOGS);
                ESP_LOGI("FULL", "SENDING LOGS TO MQTT CLIENT");
            }
            else
            {
                ESP_LOGI("EMPTY", "LOGS TO MQTT CLIENT EMPTY");
            }
        }
        if(xSemaphoreTake(casted_args->logs_handle->logs_vars->logs_semaphore, pdMS_TO_TICKS(5000)))
        {
            if(strlen(casted_args->logs_handle->logs_vars->logs) > MAX_LOG_BUFFER_SIZE)
            {
                xSemaphoreGive(casted_args->logs_handle->logs_vars->logs_semaphore);
                shift_logs_buffer(casted_args->logs_handle);
                ESP_LOGI("MESSAGE", "LOGS BUFFER SHIFTED. Current size: %d", strlen(casted_args->logs_handle->logs_vars->logs));
            }
            else
                xSemaphoreGive(casted_args->logs_handle->logs_vars->logs_semaphore);
        }
    }
}

void LOGS_start(ContextManager* context)
{
    xTaskCreatePinnedToCore(decoding_logs_task, "decoding_logs", 4096, (void*)context, 3, &context->logs_handle->logs_decode_task, 0);
    xTaskCreatePinnedToCore(LOGS_task_func, "LOGS_task_func", 4096, (void*)context, 4, &context->logs_handle->logs_task, 0);
}

void context_LOGS_init(ContextManager* context)
{
    context->logs_handle = (LOGS_handle_t*)malloc(sizeof(LOGS_handle_t));
    context->logs_handle->logs_vars = (LOGS_variables*)malloc(sizeof(LOGS_variables));
    esp_event_loop_args_t event_loop_args = 
    {
        .queue_size = 15,
        .task_name = "logs_event_loop",
        .task_priority = 8,
        .task_core_id = 0,
        .task_stack_size = 8192
    };
    esp_event_loop_create(&event_loop_args, &context->logs_handle->logs_vars->logs_event_loop);
    esp_event_handler_instance_register_with(context->logs_handle->logs_vars->logs_event_loop, LOG_SYSTEM_EVENT, ESP_EVENT_ANY_ID, logs_event_handler_func, 
        (void*)context, &context->logs_handle->logs_vars->logs_event_handler_instance);
    context->logs_handle->logs_vars->logs_semaphore = xSemaphoreCreateMutex();
    context->logs_handle->logs_vars->logs_event_group = xEventGroupCreate();
    context->logs_handle->logs_vars->logs[0] = '\0';
    context->logs_handle->logs_vars->enabled_console_logs_display = 1;
    context->logs_handle->logs_vars->enabled_ws_client_logs_display = 0;
    context->logs_handle->logs_vars->enabled_mqtt_client_logs_display = 0;
    context->logs_handle->logs_vars->ws_cursor = context->logs_handle->logs_vars->logs;
    context->logs_handle->logs_vars->console_cursor = context->logs_handle->logs_vars->logs;
    context->logs_handle->logs_vars->mqtt_cursor = context->logs_handle->logs_vars->logs;
    
}

enum button_state_t
{
    BUTTON_PRESSED = BIT1,
    BUTTON_RELEASED = BIT0,
    BUTTON_OCCUPIED = BIT2
};



typedef struct BUTTON_handle_t
{
   uint8_t state;
} BUTTON_handle_t;

typedef struct MARKING_LED_handle_t
{
    uint8_t state;
} MARKING_LED_handle_t;

void gpio_button_switch_ap_limiting_timer_callback(TimerHandle_t xTimer)
{
    ContextManager* context = pvTimerGetTimerID(xTimer);
    context->gpio_interface_handle->switch_ap_button->state &= ~BUTTON_OCCUPIED;
}

void gpio_button_netstate_limiting_timer_callback(TimerHandle_t xTimer)
{
    ContextManager* context = pvTimerGetTimerID(xTimer);
    context->gpio_interface_handle->netstate_button->state &= ~BUTTON_OCCUPIED;
}

void gpio_button_netstate_exec_timer_callback(TimerHandle_t xTimer)
{
    ContextManager* context = pvTimerGetTimerID(xTimer);
    xSemaphoreGive(context->timer_handle->timer_vars->gpio_button_netstate_exec_semaphore);
    gpio_set_level(STA_CONNECTED_LED_PIN, 0);
    gpio_set_level(AP_RUN_LED_PIN, 0);
}

void IRAM_ATTR switch_ap_but_isr(void* args)
{
    ContextManager* context = (ContextManager*)args;
    BaseType_t if_higher_prior = pdFALSE;
    if((context->gpio_interface_handle->switch_ap_button->state & BUTTON_OCCUPIED) == 0)
    {
        int pin_level = gpio_get_level(SWITCH_AP_BUTTON_PIN);
        if(pin_level == 1 && context->gpio_interface_handle->switch_ap_button->state == BUTTON_RELEASED)
        {
            context->gpio_interface_handle->switch_ap_button->state = BUTTON_PRESSED;
            if(context->network_handle->network_config->flags.if_switching_allowed == 1 && context->network_handle->network_config->flags.if_in_steady_state == 1)
            {
                if(context->network_handle->network_config->flags.is_sta_connected == 0 && context->network_handle->network_config->flags.if_save_network_settings_for_switching == 0)
                {
                    if(context->network_handle->network_config->flags.if_in_sta == 1)
                    {
                        xEventGroupSetBitsFromISR(context->network_handle->network_config->network_events, WIFI_SWITCH_TO_NULL_MODE, &if_higher_prior);
                    }
                    else if(context->network_handle->network_config->flags.if_in_sta == 0 && 
                        context->network_handle->network_config->flags.if_in_ap == 0)
                    {
                        xEventGroupSetBitsFromISR(context->network_handle->network_config->network_events, WIFI_SWITCH_TO_APSTA_MODE, &if_higher_prior);
                    }
                }
                else if(context->network_handle->network_config->flags.if_in_sta == 1 && context->network_handle->network_config->flags.if_in_ap == 1)
                {
                    xEventGroupSetBitsFromISR(context->network_handle->network_config->network_events, WIFI_SWITCH_TO_STA_MODE, &if_higher_prior);
                }
                else if(context->network_handle->network_config->flags.if_in_sta == 1 && context->network_handle->network_config->flags.if_in_ap == 0)
                {
                    xEventGroupSetBitsFromISR(context->network_handle->network_config->network_events, WIFI_SWITCH_TO_APSTA_MODE, &if_higher_prior);
                }
            }
            
        }
        else if(pin_level == 0 && context->gpio_interface_handle->switch_ap_button->state == BUTTON_PRESSED)
        {
            context->gpio_interface_handle->switch_ap_button->state = BUTTON_RELEASED|BUTTON_OCCUPIED;
            xEventGroupSetBitsFromISR(context->gpio_interface_handle->gpio_interface_events, BUTTON_SWITCH_AP_TURN_ON_LIMITING_TIMER, &if_higher_prior);
        }
    }
    
        
    portYIELD_FROM_ISR(if_higher_prior);
}

void IRAM_ATTR netstate_but_isr(void* args)
{
    ContextManager* context = (ContextManager*)args;
    BaseType_t if_higher_prior = pdFALSE;
    if((context->gpio_interface_handle->netstate_button->state & BUTTON_OCCUPIED) == 0)
    {
        int pin_level = gpio_get_level(NETSTATE_BUTTON_PIN);
        if(pin_level == 1 && context->gpio_interface_handle->netstate_button->state == BUTTON_RELEASED)
        {
            context->gpio_interface_handle->netstate_button->state = BUTTON_PRESSED;
            xEventGroupSetBitsFromISR(context->gpio_interface_handle->gpio_interface_events, BUTTON_NETSTATE_PRESSED,
            &if_higher_prior);
        }
        else if(pin_level == 0 && context->gpio_interface_handle->netstate_button->state == BUTTON_PRESSED)
        {
            context->gpio_interface_handle->netstate_button->state = BUTTON_RELEASED|BUTTON_OCCUPIED;
            xEventGroupSetBitsFromISR(context->gpio_interface_handle->gpio_interface_events, BUTTON_NETSTATE_TURN_ON_LIMITING_TIMER,
            &if_higher_prior);
        }
    }
    portYIELD_FROM_ISR(if_higher_prior);
}



void GPIO_interface_task(void* args)
{
    ContextManager* context = (ContextManager*)args;
    gpio_install_isr_service(0);
    gpio_isr_handler_add(SWITCH_AP_BUTTON_PIN, switch_ap_but_isr, (void*)context);
    gpio_isr_handler_add(NETSTATE_BUTTON_PIN, netstate_but_isr, (void*)context);
    EventBits_t gpio_bits = 0;
    while(1)
    {
        gpio_bits = xEventGroupWaitBits(context->gpio_interface_handle->gpio_interface_events, BUTTON_SWITCH_AP_TURN_ON_LIMITING_TIMER|
        BUTTON_NETSTATE_PRESSED|BUTTON_NETSTATE_TURN_ON_LIMITING_TIMER|MARKING_LED_CHANGE_LEVEL, pdTRUE, pdFALSE, portMAX_DELAY);

        if((gpio_bits & BUTTON_SWITCH_AP_TURN_ON_LIMITING_TIMER) != 0)
        {
            xTimerReset(context->timer_handle->timer_vars->gpio_button_switch_ap_limiting_timer, 0);
        }

        if((gpio_bits & BUTTON_NETSTATE_TURN_ON_LIMITING_TIMER) != 0)
        {
            xTimerReset(context->timer_handle->timer_vars->gpio_button_netstate_limiting_timer, 0);
        }

        if((gpio_bits & BUTTON_NETSTATE_PRESSED) != 0)
        {
            if(xSemaphoreTake(context->timer_handle->timer_vars->gpio_button_netstate_exec_semaphore, 0))
            {
                xTimerReset(context->timer_handle->timer_vars->gpio_button_netstate_exec_timer, 0);
            }   
            xEventGroupSetBits(context->gpio_interface_handle->gpio_interface_events, MARKING_LED_CHANGE_LEVEL);
        }

        if((gpio_bits & MARKING_LED_CHANGE_LEVEL) != 0)
        {
            if(xSemaphoreTake(context->network_handle->network_config->flags_semaphore, 10))
            {
                context->gpio_interface_handle->sta_connected_led->state = context->network_handle->network_config->flags.is_sta_connected;
                context->gpio_interface_handle->ap_run_led->state = context->network_handle->network_config->flags.if_server_is_on;
                xSemaphoreGive(context->network_handle->network_config->flags_semaphore);
            }    
            if(xSemaphoreTake(context->timer_handle->timer_vars->gpio_button_netstate_exec_semaphore, 0) == pdFALSE)
            {
                gpio_set_level(STA_CONNECTED_LED_PIN, context->gpio_interface_handle->sta_connected_led->state);
                gpio_set_level(AP_RUN_LED_PIN, context->gpio_interface_handle->ap_run_led->state);
            }
            else
            {
                xSemaphoreGive(context->timer_handle->timer_vars->gpio_button_netstate_exec_semaphore);
            }
        }


    }
}

void context_GPIO_interface_init(ContextManager* context)
{
    context->gpio_interface_handle = (GPIO_interface_handle_t*)heap_caps_malloc(sizeof(GPIO_interface_handle_t), MALLOC_CAP_8BIT);
    context->gpio_interface_handle->switch_ap_button = (BUTTON_handle_t*)heap_caps_malloc(sizeof(BUTTON_handle_t), MALLOC_CAP_8BIT);
    context->gpio_interface_handle->netstate_button = (BUTTON_handle_t*)heap_caps_malloc(sizeof(BUTTON_handle_t), MALLOC_CAP_8BIT);
    context->gpio_interface_handle->sta_connected_led = (MARKING_LED_handle_t*)heap_caps_malloc(sizeof(MARKING_LED_handle_t), MALLOC_CAP_8BIT);
    context->gpio_interface_handle->ap_run_led = (MARKING_LED_handle_t*)heap_caps_malloc(sizeof(MARKING_LED_handle_t), MALLOC_CAP_8BIT);
    context->gpio_interface_handle->switch_ap_button->state = BUTTON_RELEASED;
    context->gpio_interface_handle->netstate_button->state = BUTTON_RELEASED;
    context->gpio_interface_handle->sta_connected_led->state = 0;
    context->gpio_interface_handle->ap_run_led->state = 0;
    gpio_config_t but_gpio_config = 
    {
        .intr_type = GPIO_INTR_ANYEDGE,
        .mode = GPIO_MODE_INPUT,
        .pin_bit_mask = (1ULL << SWITCH_AP_BUTTON_PIN) | (1ULL << NETSTATE_BUTTON_PIN),
        .pull_down_en = GPIO_PULLDOWN_ENABLE,
        .pull_up_en = GPIO_PULLUP_DISABLE
    };
    gpio_config(&but_gpio_config);
    gpio_config_t marking_leds_gpio_config = 
    {
        .intr_type = GPIO_INTR_DISABLE,
        .mode = GPIO_MODE_OUTPUT,
        .pin_bit_mask = (1ULL << STA_CONNECTED_LED_PIN) | (1ULL << AP_RUN_LED_PIN)
    };
    gpio_config(&marking_leds_gpio_config);
    context->gpio_interface_handle->gpio_interface_events = xEventGroupCreate();
    xTaskCreatePinnedToCore(GPIO_interface_task, "gpio_interface_task", 4096, (void*)context, 5, &context->gpio_interface_handle->gpio_interface_task, 0);
}
#ifdef __cplusplus
}
#endif