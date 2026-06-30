#include "System_Setup.h"
#include "index_html.h"
#ifdef __cplusplus
extern "C" {
#endif
ESP_EVENT_DEFINE_BASE(MY_NETWORK_EVENT);
ESP_EVENT_DEFINE_BASE(LOG_SYSTEM_EVENT);
static int num_connection_retries = 0;
const char* convey_data_topic = "BuildingPulse_data";
const char* mqtt_logs_topic = "BuildingPulse_logs";
const char* mqtt_manage_recv_topic = "BuildingPulse_manage_recv";
const char* mqtt_manage_send_topic = "BuildingPulse_manage_send";

typedef struct TIMER_variables
{
    gptimer_handle_t data_convey_timer;
    gptimer_handle_t mqtt_logs_timer;
    gptimer_handle_t wifi_reconnect_timer;
    gptimer_handle_t mqtt_reconnect_timer;
    SemaphoreHandle_t mqtt_reconnect_semaphore;
} TIMER_variables;


typedef struct LEDsensor_variables
{
    adc_continuous_handle_t adc_handle;
    adc_continuous_evt_cbs_t adc_event_conv;
    bool if_LED_is_ON;
    TaskHandle_t LEDtaskHandler;
    EventGroupHandle_t timer_events;
    
} LEDsensor_variables;

typedef struct UARTtransmiter_variables
{
    TaskHandle_t uart_transmission_task;
    uart_port_t uart_port;
    QueueHandle_t uart_events_queue;
    QueueHandle_t uart_transmitter_queue;
    uart_event_t uart_event;
    UARTmessage uart_message;
    bool uart_enter_enabled;
} UARTtransmiter_variables;

typedef struct NETWORK_variables
{
    esp_netif_t* wifi_ap_if;
    esp_netif_t* wifi_sta_if;
    esp_event_handler_instance_t wifi_event_handler_instance;
    esp_event_handler_instance_t ip_event_handler_instance;
    wifi_config_t wifi_sta_config;
    wifi_config_t wifi_ap_config;
    wifi_ap_record_t* all_access_points;
    int number_of_access_points;
    EventGroupHandle_t network_events;
    SemaphoreHandle_t soft_ap_switch_semaphore; //is taken when Soft AP turns on and will be given when it turns off. Plays role
    // of a tracker for switching on and off Soft AP. Don't deal with actual WiFi Soft AP MODE.
    SemaphoreHandle_t sta_switch_semaphore; //is taken when STA turns on and will be given when it turns off. Plays role
    // of a tracker for switching on and off STA. Don't deal with actual WiFi STA MODE.
    SemaphoreHandle_t sta_semaphore; //is taken when STA turns on and will be given when it turns off
    SemaphoreHandle_t ap_semaphore;
    SemaphoreHandle_t wifi_error_semaphore;
    SemaphoreHandle_t flags_semaphore;
    int amount_of_nvs_stored;  
    int8_t wifi_error; //initialy equals -1, when sta is connected - it is set to 0.
    union
    {
        uint16_t byte;
        struct 
        {
            uint8_t is_sta_connected : 1;
            uint8_t if_sta_restarting : 1;
            uint8_t if_sta_soft_disconnect : 1;
            uint8_t if_sta_rude_disconnect : 1;
            uint8_t if_sta_switch_to_other_network : 1;
            uint8_t if_ap_is_on : 1;
            uint8_t if_sta_is_on : 1;
            uint8_t if_http_server_client_is_connected : 1;
            uint8_t if_connecting_via_nvs_creds : 1;
            uint8_t if_switching_to_sta : 1;
            uint8_t if_switching_to_apsta : 1;
            uint8_t if_switching_to_ap : 1;
        };
    } flags;
} NETWORK_variables;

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
    SemaphoreHandle_t sock_ctx_semaphore;
    char* sock_ctx;
} SERVER_variables;

typedef struct NETWORK_mqtt_variables
{
    esp_mqtt_client_handle_t mqtt_client;
    char text_buffer[1024];
    EventBits_t mqtt_event_bits_when_start;
    SemaphoreHandle_t mqtt_buffer_semaphore;
    QueueHandle_t mqtt_command_queue;
    EventGroupHandle_t mqtt_event_group;
    SemaphoreHandle_t mqtt_flags_semaphore;
    union 
    {
        uint8_t flags;
        struct
        {
            uint8_t mqtt_convey_enabled : 1;
            uint8_t mqtt_received_command : 1;
            uint8_t mqtt_first_reconnect_to_broker : 1;
            uint8_t mqtt_reconnect_to_broker : 1;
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
    temperature_sensor_handle_t temp_sens_handle;
} TEMPERATURE_control_variables;

typedef enum network_event_t
{
    //Events regarding WiFi interfaces
    WIFI_STA_STARTED = BIT0,
    WIFI_CONNECTED = BIT1, 
    WIFI_DISCONNECTED = BIT2,
    WIFI_AP_START = BIT4,
    WIFI_SWITCH_TO_STA_MODE = BIT8,
    WIFI_SWITCH_TO_APSTA_MODE = BIT9,
    WIFI_SOFT_DISCONNECTION = BIT10,
    WIFI_STA_RECONNECT = BIT11,
    WIFI_STA_STOPPED = BIT18,
    WIFI_AP_DEAUTH_COMPLETED = BIT19,
    WIFI_AP_STOPPED = BIT20,
    WIFI_SWITCH_MODE_AND_START = BIT21,
    //Events regarding HTTP server
    HTTP_ASK_TO_SCAN_NETWORK = BIT4,
    HTTP_GOT_WIFI_CREDENTIALS = BIT5,
    HTTP_START_LOGS_SESSION = BIT6,
    HTTP_SERVER_LAUNCHED = BIT7,
    HTTP_SERVER_NEW_CLIENT = BIT12,
    HTTP_SERVER_CLIENT_DISCONNECTED = BIT13,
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
    MQTT_RELEASE_RESOURCES = BIT16,
    //Special events
    HTTP_NETWORK_GET_STATE = BIT14,
    NETWORK_NVS_ERASE_NET = BIT15,
    NETWORK_NVS_SHOW_ALL_NETS = BIT17,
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
    LOGS_WIFI_CLIENT_CONNECTED_TO_ACCESS_POINT = BIT20,
    LOGS_WIFI_CLIENT_DISCONNECTED_TO_ACCESS_POINT = BIT21,
    LOGS_WIFI_TRY_TO_RECONNECT = BIT22,
    LOGS_MQTT_TRY_TO_RECONNECT_TO_BROKER = BIT23,
    LOGS_MQTT_BROKER_RECONNECT_COMPLETED = BIT24,
    LOGS_MQTT_RESOURCES_RELEASED = BIT25,
    //LED sensor logs
    LOGS_LED_IS_ON = BIT6,
    LOGS_LED_IS_OFF = BIT7,
    LOGS_ENABLE_CONSOLE_READING = BIT5,
   
    LOGS_NEW_LOG = BIT6

} logs_event_t;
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
        vTaskDelay(pdMS_TO_TICKS(10000));
    }

}

void context_TEMPERATURE_control_init(ContextManager* context)
{
    context->temp_control_handle = (TEMPERATURE_control_sys*)heap_caps_malloc(sizeof(TEMPERATURE_control_sys), MALLOC_CAP_8BIT);
}

void TEMPERATURE_control_start(ContextManager* context)
{
    xTaskCreatePinnedToCore(TEMPRATURE_control_task, "TEMPRATURE_control_task", 4096, context, 7, &context->temp_control_handle->temp_control_task, 0);
}

void context_LEDsensor_init(ContextManager* context)
{
    context->sensor_handle = (LEDsensor*)malloc(sizeof(LEDsensor));
    context->sensor_handle->vars = (LEDsensor_variables*)malloc(sizeof(LEDsensor_variables));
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
    for(int i = 0; i<edata->size/SOC_ADC_DIGI_RESULT_BYTES; i++)
    {
        adc_digi_output_data_t* p = (adc_digi_output_data_t*)(edata->conv_frame_buffer) + i;
        if(p->type1.data>210 && casted_user_data->vars->if_LED_is_ON == false)
        {
            vTaskNotifyGiveFromISR(casted_user_data->vars->LEDtaskHandler, &higher_prior_task);
            break;
        }
        else if(p->type1.data<200 && casted_user_data->vars->if_LED_is_ON == true)
        {
            vTaskNotifyGiveFromISR(casted_user_data->vars->LEDtaskHandler, &higher_prior_task);
            break;
        }
    }
    return higher_prior_task == pdTRUE;
}

void Task_func(void* LED_sensor_data)
{
    ContextManager* context = (ContextManager*)LED_sensor_data;
    LEDsensor_variables* casted_LEDdata = context->sensor_handle->vars;
    while(1)
    {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        if(!casted_LEDdata->if_LED_is_ON)
        {
            logs_post_log(context, LOGS_LED_IS_ON);
            if(xSemaphoreTake(context->general->led_counter_semaphore, portMAX_DELAY))
            {
                context->general->active_led_blynk_counter++;
                xSemaphoreGive(context->general->led_counter_semaphore);
            }
            casted_LEDdata->if_LED_is_ON = true;
        }
        else if(casted_LEDdata->if_LED_is_ON)
        {
            logs_post_log(context, LOGS_LED_IS_OFF);
            casted_LEDdata->if_LED_is_ON = false;
        }
    }
}

void LEDsensor_start(ContextManager* context)
{
    xTaskCreatePinnedToCore(Task_func, "Task", 2048, (void*)context, 5, &context->sensor_handle->vars->LEDtaskHandler, 0);
    context->sensor_handle->vars->adc_event_conv.on_conv_done = CheckADCvalueMore;
    context->sensor_handle->vars->adc_event_conv.on_pool_ovf = NULL;
    adc_continuous_register_event_callbacks(context->sensor_handle->vars->adc_handle, &context->sensor_handle->vars->adc_event_conv, (void*)context->sensor_handle);
    adc_continuous_start(context->sensor_handle->vars->adc_handle);
}


bool IRAM_ATTR convey_timer_callback(gptimer_handle_t timer, const gptimer_alarm_event_data_t *edata, void *user_ctx)
{
    ContextManager* casted_args = (ContextManager*)user_ctx;
    BaseType_t higher_prior_task_woken = pdFALSE;
    /*if(casted_args->network_handle->network_mqtt_vars->mqtt_convey_enabled == 1)
    {
        xEventGroupSetBitsFromISR(casted_args->network_handle->network_config->network_events, TIMER_MQTT_CONVEY_DATA, &higher_prior_task_woken);
    }*/
    //xEventGroupSetBitsFromISR(casted_args->sensor_handle->vars->timer_events, CONVEY_TIMER_DISPLAY_DATA, &higher_prior_task_woken);
    vTaskNotifyGiveFromISR(casted_args->timer_handle->timer_task_handle, &higher_prior_task_woken);
    return higher_prior_task_woken;
}

bool IRAM_ATTR mqtt_logs_timer_callback(gptimer_handle_t timer, const gptimer_alarm_event_data_t *edata, void *user_ctx)
{
    ContextManager* context = (ContextManager*)user_ctx;
    BaseType_t if_high_prior_task = pdFALSE;
    xEventGroupSetBitsFromISR(context->logs_handle->logs_vars->logs_event_group, LOGS_MQTT_NEED_TO_SEND_LOGS, &if_high_prior_task);
    return if_high_prior_task;
}

bool IRAM_ATTR wifi_reconnect_timer_callback(gptimer_handle_t timer, const gptimer_alarm_event_data_t *edata, void *user_ctx)
{
    ContextManager* context = (ContextManager*)user_ctx;
    BaseType_t if_high_prior_task = pdFALSE;
    BaseType_t simple = pdFALSE;
    if(xSemaphoreTakeFromISR(context->network_handle->network_config->flags_semaphore, &simple))
    {
        if(context->network_handle->network_config->flags.if_sta_rude_disconnect == 1)
        {
            xSemaphoreGiveFromISR(context->network_handle->network_config->flags_semaphore, &simple);
            xEventGroupSetBitsFromISR(context->network_handle->network_config->network_events, WIFI_STA_RECONNECT, &if_high_prior_task);
        }
        else
            xSemaphoreGiveFromISR(context->network_handle->network_config->flags_semaphore, &simple);
        
    }
    return if_high_prior_task;
}

bool IRAM_ATTR mqtt_reconnect_timer_callback(gptimer_handle_t timer, const gptimer_alarm_event_data_t *edata, void *user_ctx)
{
    ContextManager* context = (ContextManager*)user_ctx;
    BaseType_t higher_prior_task = pdFALSE;
    xEventGroupSetBitsFromISR(context->network_handle->network_mqtt_vars->mqtt_event_group, MQTT_RECONNECT_TO_BROKER, &higher_prior_task);
    if(xSemaphoreTakeFromISR(context->timer_handle->convey_timer_vars->mqtt_reconnect_semaphore, &higher_prior_task) == pdFALSE)
        xSemaphoreGiveFromISR(context->timer_handle->convey_timer_vars->mqtt_reconnect_semaphore, &higher_prior_task);
    else
        xSemaphoreGiveFromISR(context->timer_handle->convey_timer_vars->mqtt_reconnect_semaphore, &higher_prior_task);
    return higher_prior_task;
}

void TIMER_create(ContextManager* context)
{
    
    gptimer_alarm_cb_t data_convey_alarm_cb_cfg = convey_timer_callback;
    gptimer_event_callbacks_t data_convey_alarm_cbs = 
    {
        .on_alarm = data_convey_alarm_cb_cfg
    };
    gptimer_register_event_callbacks(context->timer_handle->convey_timer_vars->data_convey_timer, &data_convey_alarm_cbs,
    (void*)context);
    gptimer_alarm_cb_t mqtt_logs_alarm_cb_cfg = mqtt_logs_timer_callback;
    gptimer_event_callbacks_t mqtt_logs_cbs = 
    {
        .on_alarm = mqtt_logs_alarm_cb_cfg
    };
    gptimer_register_event_callbacks(context->timer_handle->convey_timer_vars->mqtt_logs_timer, &mqtt_logs_cbs, (void*)context);
    gptimer_alarm_cb_t wifi_reconnect_cb_cfg = wifi_reconnect_timer_callback;
    gptimer_event_callbacks_t wifi_reconnect_cbs = 
    {
        .on_alarm = wifi_reconnect_cb_cfg
    };
    
    gptimer_register_event_callbacks(context->timer_handle->convey_timer_vars->wifi_reconnect_timer, &wifi_reconnect_cbs, (void*)context);
    gptimer_alarm_cb_t mqtt_reconnect_cb_cfg = mqtt_reconnect_timer_callback;
    gptimer_event_callbacks_t mqtt_reconnect_cbs = 
    {
        .on_alarm = mqtt_reconnect_cb_cfg
    };
    gptimer_register_event_callbacks(context->timer_handle->convey_timer_vars->mqtt_reconnect_timer, &mqtt_reconnect_cbs, (void*)context);
    ESP_ERROR_CHECK(gptimer_enable(context->timer_handle->convey_timer_vars->data_convey_timer));
    ESP_ERROR_CHECK(gptimer_enable(context->timer_handle->convey_timer_vars->mqtt_logs_timer));
    ESP_ERROR_CHECK(gptimer_enable(context->timer_handle->convey_timer_vars->wifi_reconnect_timer));
    ESP_ERROR_CHECK(gptimer_enable(context->timer_handle->convey_timer_vars->mqtt_reconnect_timer));
    ESP_ERROR_CHECK(gptimer_start(context->timer_handle->convey_timer_vars->data_convey_timer));
}


void TIMER_task(void* args)
{
    
    ContextManager* casted_args = (ContextManager*)args;
    //EventBits_t timer_event_bits = NULL;
    while(1)
    {
        //timer_event_bits = xEventGroupWaitBits(casted_args->sensor_handle->vars->timer_events, CONVEY_TIMER_DISPLAY_DATA, pdTRUE, pdFALSE, portMAX_DELAY);
        //if((timer_event_bits & CONVEY_TIMER_DISPLAY_DATA) != 0)
        //{
        //    ESP_LOGI("REPORT", "LED Counter : %d", casted_args->sensor_handle->vars->last_led_count);
        //}
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        if(xSemaphoreTake(casted_args->general->led_counter_semaphore, portMAX_DELAY))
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
        
        //if(convey_timer_args.network_handle->network_mqtt_vars->mqtt_convey_enabled == 1)
        //{
         //  xEventGroupSetBits(convey_timer_args.network_handle->network_config->network_events, TIMER_MQTT_CONVEY_DATA);
        //}
        ESP_LOGI("REPORT", "LED Counter : %d", casted_args->general->result_led_blynk_counter);
    }
}

void context_TIMER_init(ContextManager* context)
{
    context->timer_handle = (TIMER_handle_t*)malloc(sizeof(TIMER_handle_t));
    context->timer_handle->convey_timer_vars = (TIMER_variables*)malloc(sizeof(TIMER_variables));
    gptimer_config_t timer_config =
    {
        .clk_src = GPTIMER_CLK_SRC_DEFAULT,
        .direction = GPTIMER_COUNT_UP,
        .resolution_hz = 1000000
    };
    ESP_ERROR_CHECK(gptimer_new_timer(&timer_config, &context->timer_handle->convey_timer_vars->data_convey_timer));
    ESP_ERROR_CHECK(gptimer_new_timer(&timer_config, &context->timer_handle->convey_timer_vars->mqtt_logs_timer));
    ESP_ERROR_CHECK(gptimer_new_timer(&timer_config, &context->timer_handle->convey_timer_vars->wifi_reconnect_timer));
    ESP_ERROR_CHECK(gptimer_new_timer(&timer_config, &context->timer_handle->convey_timer_vars->mqtt_reconnect_timer));
    gptimer_alarm_config_t data_convey_alarm_config = 
    {
        .alarm_count = 20 * 1000000,
        .flags.auto_reload_on_alarm = 1,
        .reload_count = 0
    };
    gptimer_set_alarm_action(context->timer_handle->convey_timer_vars->data_convey_timer, &data_convey_alarm_config);
    gptimer_alarm_config_t mqtt_logs_alarm_config = 
    {
        .alarm_count = 30 * 1000000,
        .flags.auto_reload_on_alarm = 1,
        .reload_count = 0
    };
    gptimer_set_alarm_action(context->timer_handle->convey_timer_vars->mqtt_logs_timer, &mqtt_logs_alarm_config);
    gptimer_alarm_config_t wifi_reconnect_alarm_config = 
    {
        .alarm_count = 60 * 1000000,
        .flags.auto_reload_on_alarm = 0,
        .reload_count = 0
    };
    gptimer_set_alarm_action(context->timer_handle->convey_timer_vars->wifi_reconnect_timer, &wifi_reconnect_alarm_config);
    gptimer_alarm_config_t mqtt_recontect_alarm_config = 
    {
        .alarm_count = 10 * 1000000,
        .flags.auto_reload_on_alarm = 0,
        .reload_count = 0
    };
    gptimer_set_alarm_action(context->timer_handle->convey_timer_vars->mqtt_reconnect_timer, &mqtt_recontect_alarm_config);
    context->timer_handle->convey_timer_vars->mqtt_reconnect_semaphore = xSemaphoreCreateBinary();
    if(context->timer_handle->convey_timer_vars->mqtt_reconnect_semaphore != NULL)
        xSemaphoreGive(context->timer_handle->convey_timer_vars->mqtt_reconnect_semaphore);
}

void TIMER_start(ContextManager* context)
{
    xTaskCreatePinnedToCore(TIMER_task, "TIMER_task", 4096, (void*)context, 2, &context->timer_handle->timer_task_handle, 0);
    TIMER_create(context);
}

void context_UARTtransmitter_init(ContextManager* context)
{
    context->uart_handle = (UARTtransmitter_handle_t*)malloc(sizeof(UARTtransmitter_handle_t));
    context->uart_handle->uart_receive_buffer = (UARTmessage*)heap_caps_malloc(1024*sizeof(char), MALLOC_CAP_8BIT);
    context->uart_handle->UARTtransmitter_config = (UARTtransmiter_variables*)heap_caps_malloc(sizeof(UARTtransmiter_variables), MALLOC_CAP_8BIT);
    context->uart_handle->UARTtransmitter_config->uart_port = UART_NUM_0;
    context->uart_handle->UARTtransmitter_config->uart_transmitter_queue = xQueueCreate(1, sizeof(UARTmessage));
    uart_driver_install(context->uart_handle->UARTtransmitter_config->uart_port, 1024, 0, 10, &context->uart_handle->UARTtransmitter_config->uart_events_queue, 0);
    uart_config_t uart_config = 
    {
        .baud_rate = 115200,
        .data_bits = UART_DATA_8_BITS,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .source_clk = UART_SCLK_APB
    };
    uart_param_config(context->uart_handle->UARTtransmitter_config->uart_port, &uart_config);
}

void UART_transmission_task(void* UART_transmiter_data)
{
    UARTtransmitter_handle_t* casted_UART_data = (UARTtransmitter_handle_t*)UART_transmiter_data;
    char* text_buffer = casted_UART_data->UARTtransmitter_config->uart_message.text_buffer;
    int message_length = 0;
    while(1)
    {
        if(casted_UART_data->UARTtransmitter_config->uart_enter_enabled == false)
        {
            ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
            casted_UART_data->UARTtransmitter_config->uart_enter_enabled = true;
        }
        if(casted_UART_data->UARTtransmitter_config->uart_enter_enabled == true)
        {
            if(xQueueReceive(casted_UART_data->UARTtransmitter_config->uart_events_queue, &casted_UART_data->UARTtransmitter_config->uart_event, portMAX_DELAY))
        {
            switch (casted_UART_data->UARTtransmitter_config->uart_event.type)
            {
                case UART_DATA:
                {
                    
                    uart_read_bytes(casted_UART_data->UARTtransmitter_config->uart_port, (void*)(text_buffer+message_length), casted_UART_data->UARTtransmitter_config->uart_event.size, 10);
                    message_length += casted_UART_data->UARTtransmitter_config->uart_event.size;
                    if(text_buffer[message_length-1] == '\r' || text_buffer[message_length-1] == '\n')
                    {
                        text_buffer[message_length-2] = '\0';
                        casted_UART_data->UARTtransmitter_config->uart_message.size = message_length;
                        xQueueSend(casted_UART_data->UARTtransmitter_config->uart_transmitter_queue, &casted_UART_data->UARTtransmitter_config->uart_message, 0);
                        uart_flush(casted_UART_data->UARTtransmitter_config->uart_port);
                        casted_UART_data->UARTtransmitter_config->uart_enter_enabled = false;
                        message_length = 0;
                    }
                    break;
                }
                case UART_BUFFER_FULL:
                case UART_FIFO_OVF:
                {
                    uart_flush(casted_UART_data->UARTtransmitter_config->uart_port);
                    message_length = 0;
                    xQueueReset(casted_UART_data->UARTtransmitter_config->uart_events_queue);
                    break;
                }
                default:
                    break;
            }
        }
        }
        
        
        
    }
}

void UARTtransmitter_start(ContextManager* context)
{
    xTaskCreatePinnedToCore(UART_transmission_task, "UART_transmission_task", 2048, (void*)context->uart_handle, 4, &context->uart_handle->UARTtransmitter_config->uart_transmission_task, 0);
}

void UART_transmitter_start_entering(UARTtransmitter_handle_t* uart_transmitter_handle)
{
    xTaskNotifyGive(uart_transmitter_handle->UARTtransmitter_config->uart_transmission_task);
}

void UART_transmitter_receive(UARTtransmitter_handle_t* uart_transmitter_handle)
{
    UARTtransmiter_variables* uart_vars = uart_transmitter_handle->UARTtransmitter_config;
    xQueueReceive(uart_vars->uart_transmitter_queue, (void*)uart_transmitter_handle->uart_receive_buffer, portMAX_DELAY);
    xQueueReset(uart_vars->uart_transmitter_queue);
}

void NETWORK_setup_wifi(ContextManager* context);
void NETWORK_scan_net(NETWORK_handle_t* network_handle);
void NETWORK_print_all_access_points(NETWORK_handle_t* network_handle);
void NETWORK_config_wifi_station(NETWORK_handle_t* network_handle, uint8_t* ssid, uint8_t* bssid, char* password);
void NETWORK_choose_access_point(ContextManager* network_task_args);
void NETWORK_DNS_task(void*);
void get_state(ContextManager* context, char* buffer);
int NETWORK_find_net_in_NVS_list(char* net_ssid, uint8_t* net_bssid, nvs_handle_t nvs_handle);

void mqtt_stop(ContextManager* context)
{
    if(xSemaphoreTake(context->network_handle->network_mqtt_vars->mqtt_flags_semaphore, 10))
    {
        context->network_handle->network_mqtt_vars->mqtt_flags.mqtt_convey_enabled = 0;
        xSemaphoreGive(context->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
    }
    gptimer_stop(context->timer_handle->convey_timer_vars->mqtt_logs_timer);
    esp_mqtt_client_stop(context->network_handle->network_mqtt_vars->mqtt_client);
}

void mqtt_start(ContextManager* context)
{
    context->network_handle->network_mqtt_vars->mqtt_event_bits_when_start = xEventGroupGetBits(context->network_handle->network_mqtt_vars->mqtt_event_group);
    xEventGroupClearBits(context->network_handle->network_mqtt_vars->mqtt_event_group, context->network_handle->network_mqtt_vars->mqtt_event_bits_when_start);
    esp_mqtt_client_start(context->network_handle->network_mqtt_vars->mqtt_client);
    gptimer_start(context->timer_handle->convey_timer_vars->mqtt_logs_timer);
}

void mqtt_proceed(ContextManager* context)
{
    if(xSemaphoreTake(context->network_handle->network_config->flags_semaphore, 10))
    {
        if(context->network_handle->network_config->flags.is_sta_connected == 1)
        {
            xSemaphoreGive(context->network_handle->network_config->flags_semaphore);
            mqtt_start(context);
        }
    }
        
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
            if(xSemaphoreTake(casted_handler_arg->network_handle->network_config->flags_semaphore, 10))
            {
                if(casted_handler_arg->network_handle->network_config->flags.if_sta_restarting == 1)
                {
                    xSemaphoreGive(casted_handler_arg->network_handle->network_config->flags_semaphore);
                    esp_wifi_connect();
                }
                    
                else
                {
                    xSemaphoreGive(casted_handler_arg->network_handle->network_config->flags_semaphore);
                    ESP_LOGI("STARTED", "WIFI STA");
                    xEventGroupSetBits(casted_handler_arg->network_handle->network_config->network_events, WIFI_STA_STARTED);
                }
                    
                logs_post_log(casted_handler_arg, LOGS_WIFI_STATION_LAUNCHED);
            }
            
        }
        if(event_id == WIFI_EVENT_STA_STOP)
        {
            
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
                if(casted_handler_arg->network_handle->mqtt_task != NULL)
                {
                    if(xSemaphoreTake(casted_handler_arg->network_handle->network_mqtt_vars->mqtt_flags_semaphore, 10))
                    {
                        if(casted_handler_arg->network_handle->network_mqtt_vars->mqtt_flags.mqtt_convey_enabled == 1)
                        {
                            xSemaphoreGive(casted_handler_arg->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
                            mqtt_stop(casted_handler_arg);
                            vTaskSuspend(casted_handler_arg->network_handle->mqtt_task);
                        }
                        else
                            xSemaphoreGive(casted_handler_arg->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
                    }
                    
                    
                }
                
                if(xSemaphoreTake(casted_handler_arg->network_handle->network_config->wifi_error_semaphore, 10))
                {
                    casted_handler_arg->network_handle->network_config->wifi_error = casted_event_data->reason;
                    xSemaphoreGive(casted_handler_arg->network_handle->network_config->wifi_error_semaphore);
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
            setup_dns_socket(casted_handler_arg);
            logs_post_log(casted_handler_arg, LOGS_WIFI_ACCESS_POINT_LAUNCHED);
            xEventGroupSetBits(casted_handler_arg->network_handle->network_config->network_events, WIFI_AP_START);
            
           
        }
        if(event_id == WIFI_EVENT_AP_STOP)
        {
            close_dns_socket(casted_handler_arg);
            logs_post_log(casted_handler_arg, LOGS_WIFI_ACCESS_POINT_STOPPED);
            if(xSemaphoreTake(casted_handler_arg->network_handle->network_mqtt_vars->mqtt_flags_semaphore, 10))
            {
                if(casted_handler_arg->network_handle->network_mqtt_vars->mqtt_flags.mqtt_received_command == 1)
                {
                    casted_handler_arg->network_handle->network_mqtt_vars->mqtt_flags.mqtt_received_command = 0;
                    xSemaphoreGive(casted_handler_arg->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
                    xTaskNotify(casted_handler_arg->network_handle->mqtt_task, CMD_REPLY_AP_STOP, eSetValueWithOverwrite);
                    xEventGroupSetBits(casted_handler_arg->network_handle->network_mqtt_vars->mqtt_event_group, MQTT_SEND_COMMAND_REPLY);
                }
                else
                    xSemaphoreGive(casted_handler_arg->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
            }
            if(xSemaphoreTake(casted_handler_arg->network_handle->network_config->flags_semaphore, 10))
            {
                casted_handler_arg->network_handle->network_config->flags.if_ap_is_on = 0;
                xSemaphoreGive(casted_handler_arg->network_handle->network_config->flags_semaphore);
            }
            if(xSemaphoreTake(casted_handler_arg->network_handle->network_config->soft_ap_switch_semaphore, 0) == pdFALSE)
                xSemaphoreGive(casted_handler_arg->network_handle->network_config->soft_ap_switch_semaphore);
            else
                xSemaphoreGive(casted_handler_arg->network_handle->network_config->soft_ap_switch_semaphore);
            ESP_LOGI("AP", "IS TURNING OFF");
            xEventGroupSetBits(casted_handler_arg->network_handle->network_config->network_events, WIFI_AP_STOPPED);
        }
        
        if(event_id == WIFI_EVENT_AP_STADISCONNECTED)
        {
            if(xSemaphoreTake(casted_handler_arg->network_handle->network_config->flags_semaphore, 10))
            {
                casted_handler_arg->network_handle->network_config->flags.if_http_server_client_is_connected = 0;
                if(casted_handler_arg->network_handle->network_config->flags.if_switching_to_sta == 1)
                {
                    xEventGroupSetBits(casted_handler_arg->network_handle->network_config->network_events, WIFI_AP_DEAUTH_COMPLETED);
                }
                xSemaphoreGive(casted_handler_arg->network_handle->network_config->flags_semaphore);
            }
            //xEventGroupSetBits(casted_handler_arg->network_handle->network_config->network_events, HTTP_SERVER_CLIENT_DISCONNECTED);
        }
    }
    else if(event_base == IP_EVENT)
    {
        if(event_id == IP_EVENT_STA_GOT_IP)
        {
            ip_event_got_ip_t* casted_event_data = (ip_event_got_ip_t*)event_data;
            xEventGroupSetBits(casted_handler_arg->network_handle->network_config->network_events, WIFI_CONNECTED);
            logs_post_log(casted_handler_arg, LOGS_WIFI_STATION_CONNECTION_COMPLETED);
        }
        else if(event_id == IP_EVENT_AP_STAIPASSIGNED)
        {
            ip_event_ap_staipassigned_t* casted_event_data = (ip_event_ap_staipassigned_t*)event_data;
            casted_handler_arg->network_handle->server_config->client_ip_addr = casted_event_data->ip;
            if(xSemaphoreTake(casted_handler_arg->network_handle->network_config->flags_semaphore, 10))
            {
                casted_handler_arg->network_handle->network_config->flags.if_http_server_client_is_connected = 1;
                xSemaphoreGive(casted_handler_arg->network_handle->network_config->flags_semaphore);
            }
            //xEventGroupSetBits(casted_handler_arg->network_handle->network_config->network_events, HTTP_SERVER_NEW_CLIENT);
        }
    }
    else if(event_base == ESP_HTTP_SERVER_EVENT)
    {
        if(event_id == HTTP_SERVER_EVENT_START)
        {
            if(xSemaphoreTake(casted_handler_arg->network_handle->network_config->flags_semaphore, 10))
            {
                casted_handler_arg->network_handle->network_config->flags.if_ap_is_on = 1;
                xSemaphoreGive(casted_handler_arg->network_handle->network_config->flags_semaphore);
            }
            logs_post_log(casted_handler_arg, LOGS_HTTP_SERVER_STARTED);
            if(xSemaphoreTake(casted_handler_arg->network_handle->network_mqtt_vars->mqtt_flags_semaphore, 10))
            {
                if(casted_handler_arg->network_handle->network_mqtt_vars->mqtt_flags.mqtt_received_command == 1)
                {
                    casted_handler_arg->network_handle->network_mqtt_vars->mqtt_flags.mqtt_received_command = 0;
                    xSemaphoreGive(casted_handler_arg->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
                    xTaskNotify(casted_handler_arg->network_handle->mqtt_task, CMD_REPLY_AP_START, eSetValueWithOverwrite);
                    xEventGroupSetBits(casted_handler_arg->network_handle->network_mqtt_vars->mqtt_event_group, MQTT_SEND_COMMAND_REPLY);
                }
                else
                    xSemaphoreGive(casted_handler_arg->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
            }
            
        }
        else if(event_id == HTTP_SERVER_EVENT_STOP)
        {
            
            logs_post_log(casted_handler_arg, LOGS_HTTP_SERVER_STOPPED);
            if(xSemaphoreTake(casted_handler_arg->network_handle->network_config->flags_semaphore, 10))
            {
                if(casted_handler_arg->network_handle->network_config->flags.if_switching_to_sta == 1)
                {
                    xSemaphoreGive(casted_handler_arg->network_handle->network_config->flags_semaphore);
                    xTaskNotifyGive(casted_handler_arg->network_handle->network_task);
                }
                else
                    xSemaphoreGive(casted_handler_arg->network_handle->network_config->flags_semaphore);
            }
        }
    }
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
    esp_netif_dhcps_stop(context->network_handle->network_config->wifi_ap_if);
    esp_netif_dns_info_t dns_info = 
    {
    .ip = ESP_IP4ADDR_INIT(192, 168, 4, 1)
    };
    esp_netif_set_dns_info(context->network_handle->network_config->wifi_ap_if, ESP_NETIF_DNS_MAIN, &dns_info);
    esp_netif_dhcps_start(context->network_handle->network_config->wifi_ap_if);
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
    esp_err_t scan_err = esp_wifi_scan_start(&wifi_scan_conf, true);
    if(scan_err != ESP_OK)
    {
        ESP_LOGI("SCAN ERROR", "Didn't manage to conduct scanning");
        return;
    }
    if(network_handle->network_config->all_access_points != NULL)
    {
        heap_caps_free(network_handle->network_config->all_access_points);
        network_handle->network_config->all_access_points = NULL;
        network_handle->network_config->number_of_access_points = 0;
    }
    uint16_t number_ap;
    esp_wifi_scan_get_ap_num(&number_ap);
    network_handle->network_config->all_access_points = (wifi_ap_record_t*)heap_caps_malloc(number_ap*sizeof(wifi_ap_record_t), MALLOC_CAP_8BIT);
    esp_wifi_scan_get_ap_records(&number_ap, network_handle->network_config->all_access_points);
    network_handle->network_config->number_of_access_points = number_ap;
}

void NETWORK_print_all_access_points(NETWORK_handle_t* network_handle)
{

    if (network_handle->network_config->all_access_points != NULL && xSemaphoreTake(network_handle->server_config->sock_ctx_semaphore, 10))
    {
        char* ptr = network_handle->server_config->sock_ctx;
        for(int i = 0; i<network_handle->network_config->number_of_access_points; i++)
        {
            //ESP_LOGI("NETWORKS", "Network %d : %s", i+1, network_handle->network_config->all_access_points[i].ssid);
            int len = sprintf(ptr, "Network %d : %s\n\r", i+1, network_handle->network_config->all_access_points[i].ssid);
            //int len = sprintf(ptr, "Network %d : %.32s\n", i+1, (char*)network_handle->network_config->all_access_points[i].ssid);
            ptr += len;
        }
        *ptr = '\0';
    }
}

void NETWORK_config_wifi_station(NETWORK_handle_t* network_handle, uint8_t* ssid, uint8_t* bssid, char* password)
{
    wifi_sta_config_t station_configs = 
    {
        .bssid_set = 0
    };
    strncpy((char*)station_configs.password, password, 64*sizeof(uint8_t));
    strncpy((char*)station_configs.ssid, (char*)ssid, 32*sizeof(uint8_t));
    memcpy(station_configs.bssid, bssid, 6);
    wifi_config_t wifi_cfg = 
    {
        .sta = station_configs
    };
    network_handle->network_config->wifi_sta_config = wifi_cfg;
    esp_wifi_set_config(WIFI_IF_STA, &wifi_cfg);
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
            casted_args->network_handle->network_mqtt_vars->mqtt_flags.mqtt_first_reconnect_to_broker = 0; 
            if(casted_args->network_handle->network_mqtt_vars->mqtt_flags.mqtt_reconnect_to_broker == 1)
            {
                casted_args->network_handle->network_mqtt_vars->mqtt_flags.mqtt_reconnect_to_broker = 0;
                xEventGroupSetBits(casted_args->network_handle->network_mqtt_vars->mqtt_event_group, MQTT_RENEW_AFTER_BROKER_RECONNECT);
                logs_post_log(casted_args, LOGS_MQTT_BROKER_RECONNECT_COMPLETED);
            }
            xSemaphoreGive(casted_args->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
        }
        
        ESP_ERROR_CHECK(gptimer_start(casted_args->timer_handle->convey_timer_vars->mqtt_logs_timer));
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
            xQueueSend(casted_args->network_handle->network_mqtt_vars->mqtt_command_queue, &command, 10);
            xEventGroupSetBits(casted_args->network_handle->network_mqtt_vars->mqtt_event_group, MQTT_RECEIVED_COMMAND);
        }
    }
    if(event_id == MQTT_EVENT_DISCONNECTED)
    {
        esp_mqtt_event_t* casted_event_data = (esp_mqtt_event_t*)event_data;
        if(xSemaphoreTake(casted_args->network_handle->network_mqtt_vars->mqtt_flags_semaphore, 10))
        {
            casted_args->network_handle->network_mqtt_vars->mqtt_flags.mqtt_convey_enabled = 0;
            xSemaphoreGive(casted_args->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
        }
        if(xSemaphoreTake(casted_args->network_handle->network_config->flags_semaphore, 10))
        {
            if(casted_args->network_handle->network_config->flags.is_sta_connected == 1 && 
                casted_args->network_handle->network_config->flags.if_switching_to_sta == 0 &&
                casted_args->network_handle->network_config->flags.if_switching_to_apsta == 0)
            {
                xSemaphoreGive(casted_args->network_handle->network_config->flags_semaphore);
                ESP_ERROR_CHECK(gptimer_stop(casted_args->timer_handle->convey_timer_vars->mqtt_logs_timer));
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
                if(xSemaphoreTake(casted_args->network_handle->network_mqtt_vars->mqtt_flags_semaphore, 10))
                {
                    if(casted_args->network_handle->network_mqtt_vars->mqtt_flags.mqtt_first_reconnect_to_broker == 0 && 
                        casted_args->network_handle->network_mqtt_vars->mqtt_flags.mqtt_reconnect_to_broker == 0)
                    {
                        casted_args->network_handle->network_mqtt_vars->mqtt_flags.mqtt_first_reconnect_to_broker = 1;
                        xEventGroupSetBits(casted_args->network_handle->network_mqtt_vars->mqtt_event_group, MQTT_RECONNECT_TO_BROKER);
                    }
                    else if(casted_args->network_handle->network_mqtt_vars->mqtt_flags.mqtt_first_reconnect_to_broker == 1)
                    {
                        casted_args->network_handle->network_mqtt_vars->mqtt_flags.mqtt_first_reconnect_to_broker = 0;
                        casted_args->network_handle->network_mqtt_vars->mqtt_flags.mqtt_reconnect_to_broker = 1;
                        xEventGroupSetBits(casted_args->network_handle->network_mqtt_vars->mqtt_event_group, MQTT_STOP_DUE_TO_BROKER_DISCONNECT);
                    }
                    else if(casted_args->network_handle->network_mqtt_vars->mqtt_flags.mqtt_reconnect_to_broker == 1)
                    {
                        xEventGroupSetBits(casted_args->network_handle->network_mqtt_vars->mqtt_event_group, MQTT_STOP_DUE_TO_BROKER_DISCONNECT);
                    }
                    xSemaphoreGive(casted_args->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
                }
            }
            else 
                xSemaphoreGive(casted_args->network_handle->network_config->flags_semaphore);
        }
        
        
    }
    
}
void NETWORK_mqtt_task(void* args)
{
    ContextManager* casted_args = (ContextManager*)args;
    casted_args->network_handle->network_mqtt_vars->mqtt_event_group = xEventGroupCreate();
    casted_args->network_handle->network_mqtt_vars->mqtt_command_queue = xQueueCreate(10, sizeof(char*));
    casted_args->network_handle->network_mqtt_vars->mqtt_event_bits_when_start = 0;
    uint8_t esp_mac[6];
    esp_read_mac(esp_mac, ESP_MAC_WIFI_STA);
    char mac_str[13];
    snprintf(mac_str, sizeof(mac_str), "%02X%02X%02X%02X%02X%02X", 
    esp_mac[0], esp_mac[1], esp_mac[2], esp_mac[3], esp_mac[4], esp_mac[5]);
    esp_mqtt_client_config_t mqtt_client_config = 
    {
        .session.keepalive = 10,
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
    ESP_ERROR_CHECK(esp_mqtt_client_start(casted_args->network_handle->network_mqtt_vars->mqtt_client));
    EventBits_t mqtt_bits;
    
    while(1)
    {
        mqtt_bits = xEventGroupWaitBits(casted_args->network_handle->network_mqtt_vars->mqtt_event_group, 
            MQTT_BROKER_FIRST_CONNECTION|TIMER_MQTT_CONVEY_DATA|MQTT_SEND_LOGS|MQTT_RECEIVED_COMMAND|
            MQTT_SEND_COMMAND_REPLY|MQTT_RECONNECT_TO_BROKER|MQTT_STOP_DUE_TO_BROKER_DISCONNECT|MQTT_RENEW_AFTER_BROKER_RECONNECT|
            MQTT_RELEASE_RESOURCES,
            pdTRUE, pdFALSE, portMAX_DELAY);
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
        if((mqtt_bits & MQTT_RECONNECT_TO_BROKER) != 0)
        {
            esp_mqtt_client_reconnect(casted_args->network_handle->network_mqtt_vars->mqtt_client);
            logs_post_log(casted_args, LOGS_MQTT_TRY_TO_RECONNECT_TO_BROKER);
            xEventGroupClearBits(casted_args->network_handle->network_mqtt_vars->mqtt_event_group, MQTT_STOP_DUE_TO_BROKER_DISCONNECT);
        }
        else if((mqtt_bits & MQTT_STOP_DUE_TO_BROKER_DISCONNECT) != 0)
        {
            if(xSemaphoreTake(casted_args->timer_handle->convey_timer_vars->mqtt_reconnect_semaphore, 0))
            {
                gptimer_stop(casted_args->timer_handle->convey_timer_vars->mqtt_reconnect_timer);
                gptimer_set_raw_count(casted_args->timer_handle->convey_timer_vars->mqtt_reconnect_timer, 0);
                gptimer_start(casted_args->timer_handle->convey_timer_vars->mqtt_reconnect_timer);
            }
            else
                vTaskDelay(pdMS_TO_TICKS(1000));
        }
        if((mqtt_bits & MQTT_RENEW_AFTER_BROKER_RECONNECT) != 0)
        {
            if(xSemaphoreTake(casted_args->timer_handle->convey_timer_vars->mqtt_reconnect_semaphore, 0) == pdFALSE)
            {
                xSemaphoreGive(casted_args->timer_handle->convey_timer_vars->mqtt_reconnect_semaphore);
            }
            else
                xSemaphoreGive(casted_args->timer_handle->convey_timer_vars->mqtt_reconnect_semaphore);
            gptimer_stop(casted_args->timer_handle->convey_timer_vars->mqtt_reconnect_timer);
            gptimer_set_raw_count(casted_args->timer_handle->convey_timer_vars->mqtt_reconnect_timer, 0);
            esp_mqtt_client_publish(casted_args->network_handle->network_mqtt_vars->mqtt_client, convey_data_topic, "Reconnection to MQTT broker completed", 37, MQTT_QOS, true);
        }
        if((mqtt_bits & MQTT_RELEASE_RESOURCES) != 0)
        {
            break;
        }
        else if(xSemaphoreTake(casted_args->network_handle->network_mqtt_vars->mqtt_flags_semaphore, 10))
        {
            if((mqtt_bits & TIMER_MQTT_CONVEY_DATA) != 0 && casted_args->network_handle->network_mqtt_vars->mqtt_flags.mqtt_convey_enabled == 1)
            {
                ESP_LOGI("MESSAGE", "DATA SENT");
                char data[32];
                int data_len = 0;
                data_len = sprintf(data, "%d", casted_args->general->result_led_blynk_counter);
                esp_mqtt_client_publish(casted_args->network_handle->network_mqtt_vars->mqtt_client, convey_data_topic, data, data_len, MQTT_QOS, true);
                logs_post_log(casted_args, LOGS_MQTT_DATA_NEED_TO_SEND);
            }
            if((mqtt_bits & MQTT_SEND_LOGS) != 0 && casted_args->network_handle->network_mqtt_vars->mqtt_flags.mqtt_convey_enabled == 1)
            {
                
                if(xSemaphoreTake(casted_args->network_handle->network_mqtt_vars->mqtt_buffer_semaphore, 0) == pdFALSE)
                {
                    esp_mqtt_client_publish(casted_args->network_handle->network_mqtt_vars->mqtt_client, mqtt_logs_topic, casted_args->network_handle->network_mqtt_vars->text_buffer, strlen(casted_args->network_handle->network_mqtt_vars->text_buffer), MQTT_QOS, true);
                    logs_post_log(casted_args, LOGS_MQTT_LOGS_NEED_TO_SEND);
                    ESP_LOGI("MQTT", "%s", casted_args->network_handle->network_mqtt_vars->text_buffer);
                    casted_args->network_handle->network_mqtt_vars->text_buffer[0] = '\0';

                    xSemaphoreGive(casted_args->network_handle->network_mqtt_vars->mqtt_buffer_semaphore);
                }
                else
                    xSemaphoreGive(casted_args->network_handle->network_mqtt_vars->mqtt_buffer_semaphore);
                
                ESP_LOGI("SENT", "LOGS SENT VIA MQTT");
            }

            if((mqtt_bits & MQTT_RECEIVED_COMMAND) != 0 && casted_args->network_handle->network_mqtt_vars->mqtt_flags.mqtt_convey_enabled == 1)
            {
                char* command_ptr = NULL;
                if(xQueueReceive(casted_args->network_handle->network_mqtt_vars->mqtt_command_queue, &command_ptr, 10))
                {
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
                                    casted_args->network_handle->network_mqtt_vars->mqtt_flags.mqtt_received_command = 1;
                                    
                                    xEventGroupSetBits(casted_args->network_handle->network_config->network_events, WIFI_SWITCH_TO_STA_MODE);
                                }
                                else if(strcmp(assignment, "apsta") == 0)
                                {
                                    casted_args->network_handle->network_mqtt_vars->mqtt_flags.mqtt_received_command = 1;
                                    xEventGroupSetBits(casted_args->network_handle->network_config->network_events, WIFI_SWITCH_TO_APSTA_MODE);
                                }
                            }
                        }
                        else if(matched_symbs == 1)
                        {
                            if(strcmp(partition, "netstate") == 0)
                            {
                                char buffer[128];
                                get_state(casted_args, buffer);
                                esp_mqtt_client_publish(casted_args->network_handle->network_mqtt_vars->mqtt_client, mqtt_manage_send_topic, buffer, strlen(buffer), MQTT_QOS, true);
                            }
                        }
                        
                    }
                    
                }
            }
            if((mqtt_bits & MQTT_SEND_COMMAND_REPLY) != 0 && casted_args->network_handle->network_mqtt_vars->mqtt_flags.mqtt_convey_enabled == 1)
            {
                uint32_t reply;
                if(xTaskNotifyWait(0, 0xFFFFFFFF, &reply, 10) == pdPASS)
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
            xSemaphoreGive(casted_args->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
        }
        
    }
    vEventGroupDelete(casted_args->network_handle->network_mqtt_vars->mqtt_event_group);
    vQueueDelete(casted_args->network_handle->network_mqtt_vars->mqtt_command_queue);
    esp_mqtt_client_unregister_event(casted_args->network_handle->network_mqtt_vars->mqtt_client, MQTT_EVENT_ANY, mqtt_event_handler_func);
    esp_mqtt_client_destroy(casted_args->network_handle->network_mqtt_vars->mqtt_client);
    casted_args->network_handle->mqtt_task = NULL;
    logs_post_log(casted_args, LOGS_MQTT_RESOURCES_RELEASED);
    vTaskDelete(NULL);
}

void NETWORK_connect_to_chosen_access_point(ContextManager* context)
{
    static char* buffer = NULL;
    if(xSemaphoreTake(context->network_handle->network_config->flags_semaphore, 10))
    {
        if(context->network_handle->network_config->flags.is_sta_connected == 1 && context->network_handle->network_config->flags.if_sta_switch_to_other_network == 0)
        {
            context->network_handle->network_config->flags.if_sta_switch_to_other_network = 1;
            xSemaphoreGive(context->network_handle->network_config->flags_semaphore);
            if(xSemaphoreTake(context->network_handle->server_config->sock_ctx_semaphore, 0) == pdFALSE)
            {
                if(buffer == NULL)
                {
                    buffer = heap_caps_malloc(strlen(context->network_handle->server_config->sock_ctx)+3, MALLOC_CAP_8BIT);
                    sprintf(buffer, "%s", context->network_handle->server_config->sock_ctx);
                }
                xSemaphoreGive(context->network_handle->server_config->sock_ctx_semaphore);
            }
            else
                xSemaphoreGive(context->network_handle->server_config->sock_ctx_semaphore);
            mqtt_stop(context);
            if(context->network_handle->mqtt_task != NULL)
            {
                vTaskSuspend(context->network_handle->mqtt_task);
            }
            esp_wifi_disconnect();
        }
        else if(context->network_handle->network_config->flags.is_sta_connected == 0)
        {
            
            xSemaphoreGive(context->network_handle->network_config->flags_semaphore);
            char num_str[64] = {0};
            char pwd_str[65];
            pwd_str[0] = '\0';
            int coincidence = 0;
            if(buffer == NULL)
            {
                if(xSemaphoreTake(context->network_handle->server_config->sock_ctx_semaphore, 0) == pdFALSE)
                {
                    coincidence = sscanf(context->network_handle->server_config->sock_ctx, "connect %63[^:]:%63s", num_str, pwd_str);
                    xSemaphoreGive(context->network_handle->server_config->sock_ctx_semaphore);
                }
                else
                    xSemaphoreGive(context->network_handle->server_config->sock_ctx_semaphore);
            }
            else
            {
                coincidence = sscanf(buffer, "connect %63[^:]:%63s", num_str, pwd_str);
                heap_caps_free(buffer);
                buffer = NULL;
            }
            int network_num = atoi(num_str);
            wifi_ap_record_t connected_access_point = context->network_handle->network_config->all_access_points[network_num-1];
            //heap_caps_free(context->network_handle->network_config->all_access_points);
            //context->network_handle->network_config->all_access_points = NULL;
            if(coincidence == 2)
            {
                ESP_LOGI("MESSAGE", "Connection to network %s. Password: %s", connected_access_point.ssid, pwd_str);
                
            }
            else if(coincidence == 1 && *pwd_str == '\0' && context->network_handle->network_config->amount_of_nvs_stored > 0)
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
            NETWORK_config_wifi_station(context->network_handle, connected_access_point.ssid, connected_access_point.bssid, pwd_str);
            ESP_ERROR_CHECK(esp_wifi_connect());
        }
        else
        {
            xSemaphoreGive(context->network_handle->network_config->flags_semaphore);
            if(xSemaphoreTake(context->network_handle->server_config->sock_ctx_semaphore, 0) == pdFALSE)
            {
                if(buffer == NULL)
                {
                    buffer = heap_caps_malloc(strlen(context->network_handle->server_config->sock_ctx)+3, MALLOC_CAP_8BIT);
                    sprintf(buffer, "%s", context->network_handle->server_config->sock_ctx);
                }
                xSemaphoreGive(context->network_handle->server_config->sock_ctx_semaphore);
            }
            else
                xSemaphoreGive(context->network_handle->server_config->sock_ctx_semaphore);
            
        }
            
    }
    
}

//tampered function for freeing session context data
void open_session_func(httpd_handle_t hd, int sockfd)
{
    size_t sockfds_num;
    httpd_get_client_list(hd, &sockfds_num, NULL);
    if(sockfds_num > 1)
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
    
}

void free_ctx(void* ctx)
{}

esp_err_t index_uri_handler(httpd_req_t* recv)
{
    httpd_resp_set_type(recv, HTTPD_TYPE_TEXT);
    httpd_resp_send(recv, index_html, strlen(index_html));
    return ESP_OK;
}

void get_state(ContextManager* context, char* buffer)
{
    char mid_buffer[256];
    int global_len = 0;
    if(xSemaphoreTake(context->network_handle->network_config->flags_semaphore, 10))
    {
        if(context->network_handle->network_config->flags.is_sta_connected == 1)
        {
            
            int len = sprintf(mid_buffer + global_len, "connected to %s\n", context->network_handle->network_config->wifi_sta_config.sta.ssid);
            global_len += len;
        }
        else if(context->network_handle->network_config->flags.is_sta_connected == 0)
        {
            int len = sprintf(mid_buffer + global_len, "disconnected from any WLAN\n");
            global_len += len;
        }
        if(context->network_handle->network_config->flags.if_ap_is_on == 1)
        {
            int len = sprintf(mid_buffer + global_len, "HTTP server is ON\n");
            global_len += len;
            if(context->network_handle->network_config->flags.if_http_server_client_is_connected == 1)
            {
                int len = sprintf(mid_buffer + global_len, "Server client's IP: " IPSTR "\n", IP2STR(&context->network_handle->server_config->client_ip_addr));
                global_len += len;
            }
        }
        else if(context->network_handle->network_config->flags.if_ap_is_on == 0)
        {
            int len = sprintf(mid_buffer + global_len, "HTTP server is OFF\n");
            global_len += len;
        }
        xSemaphoreGive(context->network_handle->network_config->flags_semaphore);
    }
    buffer[0] = '\0';
    if(global_len < 255)
    {
        sprintf(buffer, "%s", mid_buffer);
    }
    else
    {
        memcpy(buffer, mid_buffer, 255);
        buffer[255] = '\0';
    }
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
    httpd_ws_frame_t ws_packet;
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
    ws_packet.payload = (uint8_t*)malloc(buf_size);
    httpd_ws_recv_frame(recv, &ws_packet, buf_size);
    ws_packet.payload[ws_packet.len] = '\0';
    if(ws_packet.type == HTTPD_WS_TYPE_TEXT && ws_packet.payload != NULL)
    {
        ESP_LOGI("MESSAGE", "%s", ws_packet.payload);
        if(strcmp((char*)ws_packet.payload, "scan") == 0)
        {
            xEventGroupSetBits(casted_ctx->network_handle->network_config->network_events, HTTP_ASK_TO_SCAN_NETWORK);
        }
        else if(strcmp((char*)ws_packet.payload, "disconnect") == 0)
        {
            xEventGroupSetBits(casted_ctx->network_handle->network_config->network_events, WIFI_SOFT_DISCONNECTION);
        }
        else if(strcmp((char*)ws_packet.payload, "state") == 0)
        {
            xEventGroupSetBits(casted_ctx->network_handle->network_config->network_events, HTTP_NETWORK_GET_STATE);
        }
        else if(strstr((char*)ws_packet.payload, "connect") == (char*)ws_packet.payload)
        {
            if(xSemaphoreTake(casted_ctx->network_handle->server_config->sock_ctx_semaphore, 10))
            {
                sprintf(casted_ctx->network_handle->server_config->sock_ctx, "%s", ws_packet.payload);
            }
            xEventGroupSetBits(casted_ctx->network_handle->network_config->network_events, HTTP_GOT_WIFI_CREDENTIALS);
        }
        else if(strstr((char*)ws_packet.payload, "nvs erase") == (char*)ws_packet.payload)
        {
            if(xSemaphoreTake(casted_ctx->network_handle->server_config->sock_ctx_semaphore, 10))
            {
                sprintf(casted_ctx->network_handle->server_config->sock_ctx, "%s", ws_packet.payload);
            }
            xEventGroupSetBits(casted_ctx->network_handle->network_config->network_events, NETWORK_NVS_ERASE_NET);
        }
        else if(strstr((char*)ws_packet.payload, "nvs all") == (char*)ws_packet.payload)
        {
            xEventGroupSetBits(casted_ctx->network_handle->network_config->network_events, NETWORK_NVS_SHOW_ALL_NETS);
        }
    }
    
    free(ws_packet.payload);
    return ESP_OK;
}

void send_network_scan(void* args)
{
    NETWORK_handle_t* casted_args = (NETWORK_handle_t*)args;
    char buffer[1024];
    if(xSemaphoreTake(casted_args->server_config->sock_ctx_semaphore, 0) == pdFALSE)
    {
        sprintf(buffer, "%s", casted_args->server_config->sock_ctx);
        xSemaphoreGive(casted_args->server_config->sock_ctx_semaphore);
    }
    else
        xSemaphoreGive(casted_args->server_config->sock_ctx_semaphore);
    httpd_ws_client_info_t cnct_client_info = httpd_ws_get_fd_info(casted_args->server_config->http_server, casted_args->server_config->cnct_sess_sockfd);
    if(cnct_client_info == HTTPD_WS_CLIENT_WEBSOCKET)
    {
        httpd_ws_frame_t cnct_ws_packet;
        cnct_ws_packet.type = HTTPD_WS_TYPE_TEXT;
        cnct_ws_packet.payload = (uint8_t*)buffer;
        cnct_ws_packet.len = strlen(buffer);
        httpd_ws_send_frame_async(casted_args->server_config->http_server, casted_args->server_config->cnct_sess_sockfd, 
        &cnct_ws_packet);
    }
    //casted_args->server_config->session_recv = NULL;
}

void reply_network_connection(void* args)
{
    NETWORK_handle_t* casted_args = (NETWORK_handle_t*)args;
    if(casted_args->server_config->http_server != NULL && casted_args->server_config->cnct_sess_sockfd != -1)
    {
        httpd_ws_client_info_t client_info = httpd_ws_get_fd_info(casted_args->server_config->http_server, casted_args->server_config->cnct_sess_sockfd);
        if(client_info == HTTPD_WS_CLIENT_WEBSOCKET)
        {
            httpd_ws_frame_t reply_packet;
            reply_packet.type = HTTPD_WS_TYPE_TEXT;
            if(xSemaphoreTake(casted_args->network_config->flags_semaphore, 10) && xSemaphoreTake(casted_args->network_config->wifi_error_semaphore, 10))
            {
                if(casted_args->network_config->wifi_error == 0 && casted_args->network_config->flags.is_sta_connected == 1)
                {
                    xSemaphoreGive(casted_args->network_config->flags_semaphore);
                    casted_args->network_config->wifi_error = -1;
                    xSemaphoreGive(casted_args->network_config->wifi_error_semaphore);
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
                    uint8_t error = casted_args->network_config->wifi_error;
                    xSemaphoreGive(casted_args->network_config->wifi_error_semaphore);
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
                    
                    else
                        reply_packet_len = sprintf(reply_buf, "Error occured : %d", error);
                    reply_packet.len = reply_packet_len;
                    reply_packet.payload = (uint8_t*)reply_buf;
                    httpd_ws_send_frame_async(casted_args->server_config->http_server, casted_args->server_config->cnct_sess_sockfd, &reply_packet);
                }
                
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
            get_state(casted_args, reply_buffer);
            httpd_ws_frame_t ws_packet;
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
        httpd_ws_frame_t ws_packet;
        ws_packet.type = HTTPD_WS_TYPE_TEXT;
        char answer[40];
        if(if_erased == pdTRUE)
            snprintf(answer, 59, "Succesfully erased net from NVS list");
        else if(if_erased == pdFALSE)
            snprintf(answer, 59, "Didn't find this net in NVS list");
        ws_packet.payload = (uint8_t*)answer;
        ws_packet.len = strlen(answer);
        httpd_ws_send_frame_async(context->network_handle->server_config->http_server, context->network_handle->server_config->cnct_sess_sockfd, &ws_packet);
    }
    heap_caps_free(args);
}

void http_server_send_nvs_all_nets_reply(void* args)
{
    ContextManager* casted_args = (ContextManager*)args;
    
    char buffer[1024];
    if(xSemaphoreTake(casted_args->network_handle->server_config->sock_ctx_semaphore, 0) == pdFALSE)
    {
        sprintf(buffer, "%s", casted_args->network_handle->server_config->sock_ctx);
        xSemaphoreGive(casted_args->network_handle->server_config->sock_ctx_semaphore);
    }
    else 
        xSemaphoreGive(casted_args->network_handle->server_config->sock_ctx_semaphore);
    httpd_ws_client_info_t client_info = httpd_ws_get_fd_info(casted_args->network_handle->server_config->http_server, casted_args->network_handle->server_config->cnct_sess_sockfd);
    if(client_info == HTTPD_WS_CLIENT_WEBSOCKET)
    {
        httpd_ws_frame_t ws_packet;
        ws_packet.type = HTTPD_WS_TYPE_TEXT;
        if(casted_args->network_handle->network_config->amount_of_nvs_stored == 0)
        {
            char answer[] = "No networks stored in NVS";
            ws_packet.payload = (uint8_t*)answer;
            ws_packet.len = strlen(answer);
        }
        else if(casted_args->network_handle->network_config->amount_of_nvs_stored > 0)
        {
            ws_packet.payload = (uint8_t*)buffer;
            ws_packet.len = strlen(buffer);

        }
        httpd_ws_send_frame_async(casted_args->network_handle->server_config->http_server,
        casted_args->network_handle->server_config->cnct_sess_sockfd, &ws_packet);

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
    httpd_ws_frame_t ws_packet;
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
            xEventGroupSetBits(casted_ctx->network_handle->network_config->network_events, HTTP_START_LOGS_SESSION);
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
    if(xSemaphoreTake(casted_args->network_handle->server_config->sock_ctx_semaphore, 0) == pdFALSE)
    {
        sprintf(buffer, "%s", casted_args->network_handle->server_config->sock_ctx);
        xSemaphoreGive(casted_args->network_handle->server_config->sock_ctx_semaphore);
    }
    else 
        xSemaphoreGive(casted_args->network_handle->server_config->sock_ctx_semaphore);
    httpd_ws_client_info_t client_info = httpd_ws_get_fd_info(casted_args->network_handle->server_config->http_server, casted_args->network_handle->server_config->logs_sess_sockfd);
    if(client_info == HTTPD_WS_CLIENT_WEBSOCKET)
    {
        httpd_ws_frame_t ws_packet;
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
    }
    close(sockfd);
}

struct CLOSING_FRAME_TYPE
{
    httpd_handle_t hd;
    int sockfd;
};

void ws_send_closing_frame_when_turning_off_Soft_AP(void* args)
{
    struct CLOSING_FRAME_TYPE* casted_args = (struct CLOSING_FRAME_TYPE*)args;
    httpd_handle_t hd = casted_args->hd;
    int sockfd = casted_args->sockfd;
    httpd_ws_client_info_t client_info = httpd_ws_get_fd_info(hd, sockfd);
    char stop_payload[] = "Cutting off server";
    if(client_info == HTTPD_WS_CLIENT_WEBSOCKET)
    {
        ESP_LOGI("CLOSING HTTP SERVER", "MESSAGE IS SENT" );
        httpd_ws_frame_t ws_packet;
        ws_packet.len = sizeof(stop_payload);
        ws_packet.type = HTTPD_WS_TYPE_TEXT;
        ws_packet.payload = (uint8_t*)stop_payload;
        httpd_ws_send_frame_async(hd, sockfd, &ws_packet);
    }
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
            httpd_resp_set_hdr(req, "Location", "http://192.168.4.1/index.html");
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
    httpd_resp_set_hdr(recv, "Location", "http://192.168.4.1/index.html");
    httpd_resp_send(recv, NULL, 0);
    return ESP_OK;
}

void NETWORK_launch_http_server(ContextManager* context)
{
    if(context->network_handle->server_config->http_server == NULL)
    {
        httpd_config_t http_server_config = HTTPD_DEFAULT_CONFIG();
        http_server_config.close_fn = session_close_handler;
        http_server_config.core_id = 1;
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

        httpd_register_err_handler(context->network_handle->server_config->http_server, HTTPD_404_NOT_FOUND, http_server_error_handler);
    }
}

void NETWORK_switch_to_APSTA_mode(ContextManager* context)
{
    if(xSemaphoreTake(context->network_handle->network_config->soft_ap_switch_semaphore, 0))
    {
        if(xSemaphoreTake(context->network_handle->network_config->flags_semaphore, 10))
        {
            if(context->network_handle->network_config->flags.if_ap_is_on == 0)
            {
                context->network_handle->network_config->flags.if_sta_restarting = 1;
                context->network_handle->network_config->flags.if_switching_to_apsta = 1;
                xSemaphoreGive(context->network_handle->network_config->flags_semaphore);
                mqtt_stop(context);
                vTaskSuspend(context->network_handle->mqtt_task);
                esp_wifi_stop();
                
            }
            else
            {
                xSemaphoreGive(context->network_handle->network_config->flags_semaphore);
                
                if(xSemaphoreTake(context->network_handle->network_mqtt_vars->mqtt_flags_semaphore, 10))
                {
                    if(context->network_handle->network_mqtt_vars->mqtt_flags.mqtt_received_command == 1)
                    {
                        context->network_handle->network_mqtt_vars->mqtt_flags.mqtt_received_command = 0;
                        xSemaphoreGive(context->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
                        xTaskNotify(context->network_handle->mqtt_task, CMD_REPLY_AP_WAS_ALREADY_LAUNCHED, eSetValueWithOverwrite);
                        xEventGroupSetBits(context->network_handle->network_mqtt_vars->mqtt_event_group, MQTT_SEND_COMMAND_REPLY);
                    }
                    else
                        xSemaphoreGive(context->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
                }
                ESP_LOGI("MESSAGE", "Soft AP is already on");
            }
                
        }
    
    }
    
    else
    {
        if(xSemaphoreTake(context->network_handle->network_mqtt_vars->mqtt_flags_semaphore, 10))
        {
            if(context->network_handle->network_mqtt_vars->mqtt_flags.mqtt_received_command == 1)
            {
                context->network_handle->network_mqtt_vars->mqtt_flags.mqtt_received_command = 0;
                xSemaphoreGive(context->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
                xTaskNotify(context->network_handle->mqtt_task, CMD_REPLY_AP_WAS_ALREADY_LAUNCHED, eSetValueWithOverwrite);
                xEventGroupSetBits(context->network_handle->network_mqtt_vars->mqtt_event_group, MQTT_SEND_COMMAND_REPLY);
            }
            else
                xSemaphoreGive(context->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
        }
        ESP_LOGI("MESSAGE", "Soft AP is already on");
    }
        
    

}

void NETWORK_switch_to_STA_mode(ContextManager* context)
{
    if(xSemaphoreTake(context->network_handle->network_config->soft_ap_switch_semaphore, 0) == pdFALSE)
    {
        if(xSemaphoreTake(context->network_handle->network_config->flags_semaphore, 10))
        {
            if(context->network_handle->network_config->flags.if_ap_is_on == 1)
            {
                context->network_handle->network_config->flags.if_sta_restarting = 1;
                context->network_handle->network_config->flags.if_switching_to_sta = 1;
                xSemaphoreGive(context->network_handle->network_config->flags_semaphore);
                if(context->network_handle->server_config->http_server != NULL)
                {
                    
                    int sockfd = -1;
                    if(context->network_handle->server_config->cnct_sess_sockfd != -1)
                        sockfd = context->network_handle->server_config->cnct_sess_sockfd;

                    else if(context->network_handle->server_config->logs_sess_sockfd != -1)
                        sockfd = context->network_handle->server_config->logs_sess_sockfd;

                    if(sockfd != -1)
                    {
                        struct CLOSING_FRAME_TYPE var = 
                        {
                            .hd = context->network_handle->server_config->http_server,
                            .sockfd = sockfd
                        };
                        httpd_queue_work(context->network_handle->server_config->http_server, ws_send_closing_frame_when_turning_off_Soft_AP, &var);
                        httpd_sess_trigger_close(context->network_handle->server_config->http_server, sockfd);
                    }
                    context->network_handle->server_config->cnct_sess_sockfd = -1;
                    context->network_handle->server_config->logs_sess_sockfd = -1;
                    httpd_stop(context->network_handle->server_config->http_server);
                    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
                    context->network_handle->server_config->http_server = NULL;
                }
                ESP_LOGI("MESSAGE", "TURNING OFF AP");
                mqtt_stop(context);
                vTaskSuspend(context->network_handle->mqtt_task);
                if(xSemaphoreTake(context->network_handle->network_config->flags_semaphore, 10))
                {
                    if(context->network_handle->network_config->flags.if_http_server_client_is_connected == 1)
                    {
                        xSemaphoreGive(context->network_handle->network_config->flags_semaphore);
                        esp_wifi_deauth_sta(0);
                    }
                    else
                    {
                        xSemaphoreGive(context->network_handle->network_config->flags_semaphore);
                        esp_wifi_stop();
                    }
                        
                }
                
            }
            else
            {
                xSemaphoreGive(context->network_handle->network_config->flags_semaphore);
                if(xSemaphoreTake(context->network_handle->network_mqtt_vars->mqtt_flags_semaphore, 10))
                {
                    if(context->network_handle->network_mqtt_vars->mqtt_flags.mqtt_received_command == 1)
                    {
                        context->network_handle->network_mqtt_vars->mqtt_flags.mqtt_received_command = 0;
                        xSemaphoreGive(context->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
                        xTaskNotify(context->network_handle->mqtt_task, CMD_REPLY_AP_WAS_ALREADY_STOPPED, eSetValueWithOverwrite);
                        xEventGroupSetBits(context->network_handle->network_mqtt_vars->mqtt_event_group, MQTT_SEND_COMMAND_REPLY);
                    }
                    else
                        xSemaphoreGive(context->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
                }
                ESP_LOGI("MESSAGE", "Soft AP is already off");

            }
                
        }

    }
    else
    {
        xSemaphoreGive(context->network_handle->network_config->soft_ap_switch_semaphore);
        if(xSemaphoreTake(context->network_handle->network_mqtt_vars->mqtt_flags_semaphore, 10))
        {
            if(context->network_handle->network_mqtt_vars->mqtt_flags.mqtt_received_command == 1)
            {
                context->network_handle->network_mqtt_vars->mqtt_flags.mqtt_received_command = 0;
                xSemaphoreGive(context->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
                xTaskNotify(context->network_handle->mqtt_task, CMD_REPLY_AP_WAS_ALREADY_STOPPED, eSetValueWithOverwrite);
                xEventGroupSetBits(context->network_handle->network_mqtt_vars->mqtt_event_group, MQTT_SEND_COMMAND_REPLY);
            }
            else
                xSemaphoreGive(context->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
        }
        ESP_LOGI("MESSAGE", "Soft AP is already off");
    } 
}

void NETWORK_switch_to_AP_mode(ContextManager* context)
{

}

void NETWORK_connect_to_NVS_net(ContextManager* context)
{
    
    nvs_handle_t nvs_wifi_handle;
    esp_err_t nvs_err = nvs_open("WiFi", NVS_READONLY, &nvs_wifi_handle);
    if(nvs_err != ESP_OK)
    {
        ESP_LOGI("NVS_ERROR", "Can't open NVS");
        return;
    }
    size_t nvs_count;
    nvs_err = nvs_get_used_entry_count(nvs_wifi_handle, &nvs_count);
    if(nvs_err != ESP_OK)
    {
        nvs_close(nvs_wifi_handle);
        ESP_LOGI("NVS_ERROR", "Can't get count NVS");
        return;
    }
    if(nvs_count > 1)
    {
        if(xSemaphoreTake(context->network_handle->network_config->flags_semaphore, 10))
        {
            if(context->network_handle->network_config->flags.is_sta_connected == 0)
            {
                xSemaphoreGive(context->network_handle->network_config->flags_semaphore);
                NETWORK_scan_net(context->network_handle);
            }
            else xSemaphoreGive(context->network_handle->network_config->flags_semaphore);
        }
        nvs_iterator_t nvs_iter = NULL;
        nvs_err = nvs_entry_find_in_handle(nvs_wifi_handle, NVS_TYPE_BLOB, &nvs_iter);
        if(nvs_err != ESP_OK)
        {
            nvs_close(nvs_wifi_handle);
            ESP_LOGI("NVS_ERROR", "Can't get iterator");
            return;
        }
        int network_amount = 0;
        char key[16];
        bool if_coinsides = false;
        while(nvs_err == ESP_OK)
        {
            nvs_entry_info_t entry_info;
            nvs_entry_info(nvs_iter, &entry_info);
            if(strstr(entry_info.key, "bssid") == entry_info.key)
            {
                network_amount++;
                
                if(if_coinsides == false && xSemaphoreTake(context->network_handle->network_config->flags_semaphore, 10))
                {
                    if(context->network_handle->network_config->flags.is_sta_connected == 0)
                    {
                        xSemaphoreGive(context->network_handle->network_config->flags_semaphore);
                        int network_num = 0;
                        sscanf(entry_info.key, "bssid%d", &network_num);
                        uint8_t bssid[6];
                        size_t bssid_size = 6;
                        nvs_get_blob(nvs_wifi_handle, entry_info.key, bssid, &bssid_size);
                        for(int i = 0; i<context->network_handle->network_config->number_of_access_points; i++)
                        {
                            if(memcmp(bssid, context->network_handle->network_config->all_access_points[i].bssid, 6) == 0)
                            {
                                snprintf(key, 15, "ssid%d", network_num);
                                char ssid[33];
                                size_t ssid_size = 33;
                                nvs_get_str(nvs_wifi_handle, key, ssid, &ssid_size);
                                if(strcmp((char*)ssid, (char*)context->network_handle->network_config->all_access_points[i].ssid) == 0)
                                {
                                    if_coinsides = true;
                                    snprintf(key, 15, "pwd%d", network_num);
                                    char pwd[65];
                                    size_t pwd_size = 65;
                                    nvs_get_str(nvs_wifi_handle, key, pwd, &pwd_size);
                                    if(xSemaphoreTake(context->network_handle->network_config->flags_semaphore, 10))
                                    {
                                        context->network_handle->network_config->flags.if_connecting_via_nvs_creds = 1;
                                        xSemaphoreGive(context->network_handle->network_config->flags_semaphore);
                                    }
                                    NETWORK_config_wifi_station(context->network_handle, (uint8_t*)ssid, (uint8_t*)bssid, pwd);
                                    ESP_ERROR_CHECK(esp_wifi_connect());
                                    break;
                                }
                            }
                        }
                    }
                    else xSemaphoreGive(context->network_handle->network_config->flags_semaphore);
                }
                

            }
            nvs_err = nvs_entry_next(&nvs_iter);
        }
        nvs_release_iterator(nvs_iter);
        context->network_handle->network_config->amount_of_nvs_stored = network_amount;
    }
    nvs_close(nvs_wifi_handle);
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

void NETWORK_write_network_to_NVS(ContextManager* context)
{
    if(context->network_handle->network_config->amount_of_nvs_stored < 9)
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
        if(nvs_order_num == 0)
        {
            context->network_handle->network_config->amount_of_nvs_stored++;
            char bssid_key[16];
            snprintf(bssid_key, 15, "bssid%d", context->network_handle->network_config->amount_of_nvs_stored);
            nvs_set_blob(nvs_wifi_handle, bssid_key, context->network_handle->network_config->wifi_sta_config.sta.bssid, 6);
            char ssid_key[16];
            snprintf(ssid_key, 15, "ssid%d", context->network_handle->network_config->amount_of_nvs_stored);
            nvs_set_str(nvs_wifi_handle, ssid_key, (char*)context->network_handle->network_config->wifi_sta_config.sta.ssid);
            char pwd_key[16];
            snprintf(pwd_key, 15, "pwd%d", context->network_handle->network_config->amount_of_nvs_stored);
            nvs_set_str(nvs_wifi_handle, pwd_key, (char*)context->network_handle->network_config->wifi_sta_config.sta.password);
            nvs_commit(nvs_wifi_handle);
        }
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
        context->network_handle->network_config->amount_of_nvs_stored--;
        return pdTRUE;
    }
    return pdFALSE;
}

void NETWORK_WS_req_erase_net_from_NVS(ContextManager* context)
{
    if(xSemaphoreTake(context->network_handle->server_config->sock_ctx_semaphore, 0) == pdFALSE)
    {
        int nvs_order_num;
        sscanf(context->network_handle->server_config->sock_ctx, "nvs erase %d", &nvs_order_num);
        xSemaphoreGive(context->network_handle->server_config->sock_ctx_semaphore);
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
            httpd_queue_work(context->network_handle->server_config->http_server, http_server_send_nvs_erase_reply, (void*)erase_var);
            
        }
    }
    else
        xSemaphoreGive(context->network_handle->server_config->sock_ctx_semaphore);

}

void NETWORK_WS_req_show_all_nets(ContextManager* context)
{
    if(context->network_handle->network_config->amount_of_nvs_stored > 0)
    {
        nvs_handle_t nvs_wifi_handle;
        esp_err_t nvs_err = nvs_open("WiFi", NVS_READONLY, &nvs_wifi_handle);
        if(nvs_err != ESP_OK)
            return;
        nvs_iterator_t nvs_iter;
        nvs_err = nvs_entry_find_in_handle(nvs_wifi_handle, NVS_TYPE_BLOB, &nvs_iter);
        if(nvs_err != ESP_OK)
        {
            nvs_close(nvs_wifi_handle);
            return;
        }
            
        if(xSemaphoreTake(context->network_handle->server_config->sock_ctx_semaphore, 10))
        {
            int global_len = 0;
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
                    int len = sprintf(context->network_handle->server_config->sock_ctx + global_len, "%d) %s\n", order_num, ssid);
                    global_len += len;
                }
                nvs_err = nvs_entry_next(&nvs_iter);
            }
        }  
        nvs_release_iterator(nvs_iter);
        nvs_close(nvs_wifi_handle);
    }
    httpd_queue_work(context->network_handle->server_config->http_server, http_server_send_nvs_all_nets_reply, (void*)context);
}

void NETWORK_operation_task(void* network_task_args)
{
    ContextManager* casted_args = (ContextManager*)network_task_args;
    NETWORK_setup_wifi(casted_args);
    EventBits_t network_event_bits;
    while(1)
    {
        network_event_bits = xEventGroupWaitBits(casted_args->network_handle->network_config->network_events, 
            WIFI_CONNECTED|WIFI_DISCONNECTED|WIFI_STA_STARTED|HTTP_ASK_TO_SCAN_NETWORK|HTTP_GOT_WIFI_CREDENTIALS|
            WIFI_AP_START|HTTP_START_LOGS_SESSION|WIFI_SWITCH_TO_STA_MODE|WIFI_SWITCH_TO_APSTA_MODE|WIFI_SOFT_DISCONNECTION|
            WIFI_STA_RECONNECT|HTTP_NETWORK_GET_STATE|NETWORK_NVS_ERASE_NET|NETWORK_NVS_SHOW_ALL_NETS|WIFI_STA_STOPPED|
            WIFI_AP_DEAUTH_COMPLETED|WIFI_AP_STOPPED|WIFI_SWITCH_MODE_AND_START, pdTRUE, pdFALSE, portMAX_DELAY);

       /*else if((network_event_bits & WIFI_INESTAB_CNCT) != 0 && reconnection == true)
        {
            ESP_LOGI("MESSAGE", "TRY TO RECONNECT");
            ESP_ERROR_CHECK(esp_wifi_connect());
            reconnection = false;
        } */

        if((network_event_bits & WIFI_STA_STARTED) != 0)
        {
            NETWORK_connect_to_NVS_net(casted_args);
        }
        else if((network_event_bits & WIFI_STA_STOPPED) != 0)
        {
            
            if(xSemaphoreTake(casted_args->network_handle->network_config->flags_semaphore, portMAX_DELAY))
            {
                
                if(casted_args->network_handle->network_config->flags.if_switching_to_sta == 1 || 
                    casted_args->network_handle->network_config->flags.if_switching_to_apsta == 1)
                {
                    
                    if(xSemaphoreTake(casted_args->network_handle->network_config->sta_semaphore, 0) == pdFALSE)
                        xSemaphoreGive(casted_args->network_handle->network_config->sta_semaphore);
                    else
                        xSemaphoreGive(casted_args->network_handle->network_config->sta_semaphore);
                    xEventGroupSetBits(casted_args->network_handle->network_config->network_events, WIFI_SWITCH_MODE_AND_START);
                }
                ESP_LOGI("STA", "station is OFF");
                xSemaphoreGive(casted_args->network_handle->network_config->flags_semaphore);
            }
            
        }
        if((network_event_bits & WIFI_CONNECTED) != 0)
        {
            if(xSemaphoreTake(casted_args->network_handle->network_config->flags_semaphore, 10))
            {
                casted_args->network_handle->network_config->flags.is_sta_connected = 1;
                casted_args->network_handle->network_config->flags.if_sta_soft_disconnect = 0;
                if(casted_args->network_handle->network_config->flags.if_sta_rude_disconnect == 1)
                {
                    casted_args->network_handle->network_config->flags.if_sta_rude_disconnect = 0;
                    xSemaphoreGive(casted_args->network_handle->network_config->flags_semaphore);
                    num_connection_retries = 0;
                    gptimer_stop(casted_args->timer_handle->convey_timer_vars->wifi_reconnect_timer);
                    gptimer_set_raw_count(casted_args->timer_handle->convey_timer_vars->wifi_reconnect_timer, 0);
                    xEventGroupSetBits(casted_args->network_handle->network_config->network_events, WIFI_SWITCH_TO_STA_MODE);
                }
                else
                    xSemaphoreGive(casted_args->network_handle->network_config->flags_semaphore);
                ESP_LOGI("DOING THIS", "HELLO");
            }
            if(xSemaphoreTake(casted_args->network_handle->network_config->wifi_error_semaphore, 10))
            {
                casted_args->network_handle->network_config->wifi_error = 0;
                xSemaphoreGive(casted_args->network_handle->network_config->wifi_error_semaphore);
            }
            if(xSemaphoreTake(casted_args->network_handle->network_config->flags_semaphore, 10))
            {
                if(casted_args->network_handle->network_config->flags.if_sta_restarting == 0 &&
                   casted_args->network_handle->network_config->flags.if_sta_switch_to_other_network == 0)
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
                        xTaskCreatePinnedToCore(NETWORK_mqtt_task, "NETWORK_mqtt_task", 4096, casted_args, 9, &casted_args->network_handle->mqtt_task, 1);
                    else
                    {
                        vTaskResume(casted_args->network_handle->mqtt_task);
                        mqtt_proceed(casted_args);
                    }
                    ESP_LOGI("CONNECTING", "CONNECTING ....");
                    //xEventGroupSetBits(casted_args->network_handle->network_config->network_events, MQTT_TASK_IN_PROCESS);
                }

                else if(casted_args->network_handle->network_config->flags.if_sta_restarting == 1)
                {
                    casted_args->network_handle->network_config->flags.if_sta_restarting = 0;
                    xSemaphoreGive(casted_args->network_handle->network_config->flags_semaphore);
                    vTaskResume(casted_args->network_handle->mqtt_task);
                    mqtt_proceed(casted_args);
                    ESP_LOGI("RESTARTING", "RESTARTING ....");
                }
                else if(casted_args->network_handle->network_config->flags.if_sta_switch_to_other_network == 1)
                {
                    casted_args->network_handle->network_config->flags.if_sta_switch_to_other_network = 0;
                    xSemaphoreGive(casted_args->network_handle->network_config->flags_semaphore);
                    vTaskResume(casted_args->network_handle->mqtt_task);
                    mqtt_proceed(casted_args);
                    ESP_LOGI("SWITCHING", "SWITCHING ....");
                }
                else
                    xSemaphoreGive(casted_args->network_handle->network_config->flags_semaphore);
                
            }
            ESP_LOGI("ERROR", "AFTER SEMAPHORE");
            httpd_queue_work(casted_args->network_handle->server_config->http_server, reply_network_connection, casted_args->network_handle);
            
        }
        if((network_event_bits & WIFI_SOFT_DISCONNECTION) != 0)
        {
            if(xSemaphoreTake(casted_args->network_handle->network_config->flags_semaphore, 10))
            {
                casted_args->network_handle->network_config->flags.if_sta_soft_disconnect = 1;
                xSemaphoreGive(casted_args->network_handle->network_config->flags_semaphore);
            }
            if(xSemaphoreTake(casted_args->network_handle->network_mqtt_vars->mqtt_flags_semaphore, 10))
            {
                if(casted_args->network_handle->network_mqtt_vars->mqtt_flags.mqtt_convey_enabled == 1)
                {
                    xSemaphoreGive(casted_args->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
                    mqtt_stop(casted_args);
                    vTaskSuspend(casted_args->network_handle->mqtt_task);
                    esp_wifi_disconnect();
                }
                else
                {
                    xSemaphoreGive(casted_args->network_handle->network_mqtt_vars->mqtt_flags_semaphore);
                    esp_wifi_disconnect();
                }
                    
            }
            
            
        }
        if((network_event_bits & WIFI_STA_RECONNECT) != 0)
        {
            if(num_connection_retries <= MAX_WIFI_RECONNECTION_NUM)
            {
                esp_wifi_connect();
                num_connection_retries++;
                logs_post_log(casted_args, LOGS_WIFI_TRY_TO_RECONNECT);
            }   
            else
            {
                gptimer_stop(casted_args->timer_handle->convey_timer_vars->wifi_reconnect_timer);
                gptimer_set_raw_count(casted_args->timer_handle->convey_timer_vars->wifi_reconnect_timer, 0);
                xEventGroupSetBits(casted_args->network_handle->network_mqtt_vars->mqtt_event_group, MQTT_RELEASE_RESOURCES);
                vTaskResume(casted_args->network_handle->mqtt_task);
            }
            
        }
        if((network_event_bits & WIFI_DISCONNECTED) != 0)
        {
            if(xSemaphoreTake(casted_args->network_handle->network_config->flags_semaphore, 10))
            {
                if(casted_args->network_handle->network_config->flags.if_sta_soft_disconnect == 0 && 
                    casted_args->network_handle->network_config->flags.if_sta_restarting == 0 &&
                    casted_args->network_handle->network_config->flags.if_sta_rude_disconnect == 0 &&
                    casted_args->network_handle->network_config->flags.if_sta_switch_to_other_network == 0)
                {
                    if(xSemaphoreTake(casted_args->network_handle->network_config->wifi_error_semaphore, 10))
                    {
                        if(casted_args->network_handle->network_config->wifi_error == WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT)
                        {
                            xSemaphoreGive(casted_args->network_handle->network_config->wifi_error_semaphore);
                            if(casted_args->network_handle->network_config->flags.if_connecting_via_nvs_creds == 1)
                            {
                                casted_args->network_handle->network_config->flags.if_connecting_via_nvs_creds = 0;
                                xSemaphoreGive(casted_args->network_handle->network_config->flags_semaphore);
                                nvs_handle_t nvs_wifi_handle;
                                esp_err_t nvs_err = nvs_open("WiFi", NVS_READONLY, &nvs_wifi_handle);
                                if(nvs_err != ESP_OK)
                                {
                                    ESP_LOGI("NVS ERROR", "Error occured in NETWORK_WS_req_erase_net_from_NVS");
                                    return;
                                }
                                int nvs_order_num = NETWORK_find_net_in_NVS_list((char*)casted_args->network_handle->network_config->wifi_sta_config.sta.ssid,
                                casted_args->network_handle->network_config->wifi_sta_config.sta.bssid, nvs_wifi_handle);
                                NETWORK_erase_net_from_NVS(casted_args, nvs_order_num, nvs_wifi_handle);
                            }
                            else
                            {
                                xSemaphoreGive(casted_args->network_handle->network_config->flags_semaphore);
                            }
                        }
                        else
                        {
                            xSemaphoreGive(casted_args->network_handle->network_config->wifi_error_semaphore);
                            casted_args->network_handle->network_config->flags.if_sta_rude_disconnect = 1;
                            xSemaphoreGive(casted_args->network_handle->network_config->flags_semaphore);
                            esp_wifi_connect();
                            logs_post_log(casted_args, LOGS_WIFI_TRY_TO_RECONNECT);
                        }
                    }
                    
                }
                else if(casted_args->network_handle->network_config->flags.if_sta_rude_disconnect == 1)
                {
                    xSemaphoreGive(casted_args->network_handle->network_config->flags_semaphore);
                    gptimer_stop(casted_args->timer_handle->convey_timer_vars->wifi_reconnect_timer);
                    gptimer_set_raw_count(casted_args->timer_handle->convey_timer_vars->wifi_reconnect_timer, 0);
                    gptimer_start(casted_args->timer_handle->convey_timer_vars->wifi_reconnect_timer);
                    NETWORK_switch_to_APSTA_mode(casted_args); 
                }
                else if(casted_args->network_handle->network_config->flags.if_sta_switch_to_other_network == 1)
                {
                    casted_args->network_handle->network_config->flags.if_sta_switch_to_other_network = 0;
                    xSemaphoreGive(casted_args->network_handle->network_config->flags_semaphore);
                    NETWORK_connect_to_chosen_access_point(casted_args);
                }
                else
                    xSemaphoreGive(casted_args->network_handle->network_config->flags_semaphore);
                      
            }
            httpd_queue_work(casted_args->network_handle->server_config->http_server, reply_network_connection, casted_args->network_handle);
        }
        if((network_event_bits & WIFI_AP_START) != 0)
        {
            NETWORK_launch_http_server(casted_args);
        }
        else if((network_event_bits & WIFI_AP_STOPPED))
        {
            
            if(xSemaphoreTake(casted_args->network_handle->network_config->flags_semaphore, portMAX_DELAY))
            {
                if(casted_args->network_handle->network_config->flags.if_switching_to_sta == 1)
                {
                    if(xSemaphoreTake(casted_args->network_handle->network_config->ap_semaphore, 0) == pdFALSE)
                        xSemaphoreGive(casted_args->network_handle->network_config->ap_semaphore);
                    else
                        xSemaphoreGive(casted_args->network_handle->network_config->ap_semaphore);
                    
                    xEventGroupSetBits(casted_args->network_handle->network_config->network_events, WIFI_SWITCH_MODE_AND_START);
                }
                xSemaphoreGive(casted_args->network_handle->network_config->flags_semaphore);
            }
        }
        if((network_event_bits & WIFI_SWITCH_TO_STA_MODE) != 0)
        {
            NETWORK_switch_to_STA_mode(casted_args);
        }
        if((network_event_bits & WIFI_SWITCH_TO_APSTA_MODE) != 0)
        {
            NETWORK_switch_to_APSTA_mode(casted_args);
        }
        if((network_event_bits & WIFI_AP_DEAUTH_COMPLETED) != 0)
            esp_wifi_stop();
        if((network_event_bits & HTTP_ASK_TO_SCAN_NETWORK) != 0)
        {
            NETWORK_scan_net(casted_args->network_handle);
            NETWORK_print_all_access_points(casted_args->network_handle);
            httpd_queue_work(casted_args->network_handle->server_config->http_server, send_network_scan, (void*)casted_args->network_handle);
        }
        else if((network_event_bits & HTTP_GOT_WIFI_CREDENTIALS) != 0)
        {
            NETWORK_connect_to_chosen_access_point(casted_args);
        }
        else if((network_event_bits & NETWORK_NVS_ERASE_NET) != 0)
        {
            NETWORK_WS_req_erase_net_from_NVS(casted_args);
        }
        else if((network_event_bits & NETWORK_NVS_SHOW_ALL_NETS) != 0)
        {
            NETWORK_WS_req_show_all_nets(casted_args);
        }
        if((network_event_bits & HTTP_START_LOGS_SESSION) != 0)
        {
            casted_args->logs_handle->logs_vars->enabled_ws_client_logs_display = 1;
            logs_post_log(casted_args, LOGS_ENABLE_WS_READING);

        }
        if((network_event_bits & HTTP_NETWORK_GET_STATE) != 0)
        {
            httpd_queue_work(casted_args->network_handle->server_config->http_server, http_server_send_network_state, (void*)casted_args);
        }
        if((network_event_bits & WIFI_SWITCH_MODE_AND_START) != 0)
        {
            if(xSemaphoreTake(casted_args->network_handle->network_config->sta_semaphore, portMAX_DELAY))
            {
                if(xSemaphoreTake(casted_args->network_handle->network_config->flags_semaphore, 10))
                {
                    if(casted_args->network_handle->network_config->flags.if_switching_to_apsta == 1 || 
                        xSemaphoreTake(casted_args->network_handle->network_config->ap_semaphore, portMAX_DELAY))
                    {
                        
                        if(casted_args->network_handle->network_config->flags.if_switching_to_apsta == 1)
                        {
                            casted_args->network_handle->network_config->flags.if_switching_to_apsta = 0;
                            xSemaphoreGive(casted_args->network_handle->network_config->flags_semaphore);
                            esp_wifi_set_mode(WIFI_MODE_APSTA);
                            esp_wifi_set_config(WIFI_IF_STA, &casted_args->network_handle->network_config->wifi_sta_config);
                            esp_wifi_set_config(WIFI_IF_AP, &casted_args->network_handle->network_config->wifi_ap_config);
                            esp_wifi_start();
                        }
                        else if(casted_args->network_handle->network_config->flags.if_switching_to_sta == 1)
                        {
                            casted_args->network_handle->network_config->flags.if_switching_to_sta = 0;
                            xSemaphoreGive(casted_args->network_handle->network_config->flags_semaphore);
                            esp_wifi_set_mode(WIFI_MODE_STA);
                            esp_wifi_set_config(WIFI_MODE_STA, &casted_args->network_handle->network_config->wifi_sta_config);
                            esp_wifi_start();
                        }
                        else
                            xSemaphoreGive(casted_args->network_handle->network_config->flags_semaphore);
                    }
                    xEventGroupClearBits(casted_args->network_handle->network_config->network_events, WIFI_SWITCH_MODE_AND_START);
                }
            }
        }
        vTaskDelay(3);
    }
    nvs_flash_erase();
    nvs_flash_deinit();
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
            buffer[2] = 0x81;
            buffer[3] = 0x80;
            buffer[6] = 0x00;
            buffer[7] = 0x01;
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
        
    }
    context->network_handle->dns_task = NULL;
    vTaskDelete(NULL);
}

void context_NETWORK_init(ContextManager* context)
{
    context->network_handle = (NETWORK_handle_t*)heap_caps_malloc(sizeof(NETWORK_handle_t), MALLOC_CAP_8BIT);
    context->network_handle->network_config = (NETWORK_variables*)heap_caps_malloc(sizeof(NETWORK_variables), MALLOC_CAP_8BIT);
    context->network_handle->server_config = (SERVER_variables*)heap_caps_malloc(sizeof(SERVER_variables), MALLOC_CAP_8BIT);
    context->network_handle->network_mqtt_vars = (NETWORK_mqtt_variables*)heap_caps_malloc(sizeof(NETWORK_mqtt_variables), MALLOC_CAP_8BIT);
    context->network_handle->network_config->all_access_points = NULL;
    context->network_handle->network_config->number_of_access_points = 0;
    context->network_handle->network_config->amount_of_nvs_stored = 0;
    context->network_handle->network_config->network_events = xEventGroupCreate();
    context->network_handle->server_config->sock_ctx = (char*)malloc(1024);
    context->network_handle->server_config->sock_ctx_semaphore = xSemaphoreCreateBinary();
    if(context->network_handle->server_config->sock_ctx_semaphore != NULL)
        xSemaphoreGive(context->network_handle->server_config->sock_ctx_semaphore);
    context->network_handle->server_config->http_server = NULL;
    context->network_handle->server_config->dns_socket = -1;
    context->network_handle->network_config->wifi_error = -1;
    context->network_handle->network_config->wifi_error_semaphore = xSemaphoreCreateMutex();
    context->network_handle->network_config->flags_semaphore = xSemaphoreCreateBinary();
    if(context->network_handle->network_config->flags_semaphore != NULL)
        xSemaphoreGive(context->network_handle->network_config->flags_semaphore);
    memset(&context->network_handle->network_config->flags, 0, sizeof(context->network_handle->network_config->flags));
    memset(&context->network_handle->network_mqtt_vars->mqtt_flags, 0, sizeof(context->network_handle->network_mqtt_vars->mqtt_flags));
    context->network_handle->network_mqtt_vars->text_buffer[0] = '\0';
    context->network_handle->network_mqtt_vars->mqtt_buffer_semaphore = xSemaphoreCreateBinary();
    if(context->network_handle->network_mqtt_vars->mqtt_buffer_semaphore != NULL)
        xSemaphoreGive(context->network_handle->network_mqtt_vars->mqtt_buffer_semaphore);
    context->network_handle->network_mqtt_vars->mqtt_flags_semaphore = xSemaphoreCreateMutex();
    context->network_handle->mqtt_task = NULL;
    context->network_handle->dns_task = NULL;
    context->network_handle->network_config->soft_ap_switch_semaphore = xSemaphoreCreateBinary();
    context->network_handle->network_config->sta_switch_semaphore = xSemaphoreCreateBinary();
    context->network_handle->network_config->ap_semaphore = xSemaphoreCreateBinary();
    context->network_handle->network_config->sta_semaphore = xSemaphoreCreateBinary();

}

void NETWORK_start(ContextManager* context)
{
    
    xTaskCreatePinnedToCore(NETWORK_operation_task, "Network_Operation_Task", 8192, (void*)context, 10, &context->network_handle->network_task, 1);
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
    

    else if(strcmp(code, "l01/") == 0)
        ESP_LOGI("SMART LOG", "LED is ON, size now: %d", strlen(context->logs_handle->logs_vars->console_cursor));
    else if(strcmp(code, "l02/") == 0)
        ESP_LOGI("SMART LOG", "LED is OFF, size now: %d", strlen(context->logs_handle->logs_vars->logs));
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
            int log_len = sprintf(log, "n09(%s)/", casted_user_args->network_handle->network_config->wifi_sta_config.sta.ssid);
            strcat(casted_user_args->logs_handle->logs_vars->logs, log);
            xEventGroupSetBits(casted_user_args->logs_handle->logs_vars->logs_event_group, LOGS_NEW_LOG);
        }

        if(event_id == LOGS_WIFI_STATION_DISCONNECTED)
        {
            char log[50];
            int log_len = sprintf(log, "n10(%s:%d)/", casted_user_args->network_handle->network_config->wifi_sta_config.sta.ssid, casted_user_args->network_handle->network_config->wifi_error);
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

        if(event_id == LOGS_LED_IS_ON)
        {
            strcat(casted_user_args->logs_handle->logs_vars->logs, "l01/\0");
            xEventGroupSetBits(casted_user_args->logs_handle->logs_vars->logs_event_group, LOGS_NEW_LOG);
        }
        else if(event_id == LOGS_LED_IS_OFF)
        {
            strcat(casted_user_args->logs_handle->logs_vars->logs, "l02/\0");
            xEventGroupSetBits(casted_user_args->logs_handle->logs_vars->logs_event_group, LOGS_NEW_LOG);
        }
        
        xSemaphoreGive(casted_user_args->logs_handle->logs_vars->logs_semaphore);
    }
    
}

void shift_logs_buffer(LOGS_handle_t* logs_handle)
{
    if(xSemaphoreTake(logs_handle->logs_vars->logs_semaphore, portMAX_DELAY))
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
    if(xSemaphoreTake(context->logs_handle->logs_vars->logs_semaphore, portMAX_DELAY))
    {
        if(xSemaphoreTake(context->network_handle->network_mqtt_vars->mqtt_buffer_semaphore, 10))
        {
            if(*context->logs_handle->logs_vars->mqtt_cursor == '\0')
            {
                xSemaphoreGive(context->logs_handle->logs_vars->logs_semaphore);
                xSemaphoreGive(context->network_handle->network_mqtt_vars->mqtt_buffer_semaphore);
                return pdFALSE;
            }
            char* cursor = context->logs_handle->logs_vars->mqtt_cursor;
            while(*cursor != '\0')
            {
                char* delimiter = strchr(cursor, '/');
                int spaned_size = delimiter-cursor+1;
                char* message = (char*)heap_caps_malloc(spaned_size+1, MALLOC_CAP_8BIT);
                memcpy(message, cursor, spaned_size);
                message[spaned_size] = '\0';
                if(strcmp(message, "l01/")!=0 && strcmp(message, "l02/")!=0)
                {
                    if(strlen(context->network_handle->network_mqtt_vars->text_buffer) > 800)
                    {
                        context->network_handle->network_mqtt_vars->text_buffer[0] = '\0';
                    }
                    strcat(context->network_handle->network_mqtt_vars->text_buffer, message);
                }
                cursor = delimiter+1;
                ESP_LOGI("MQTT", "%s", message);
                heap_caps_free(message);
            }
            context->logs_handle->logs_vars->mqtt_cursor = cursor;
            xSemaphoreGive(context->logs_handle->logs_vars->logs_semaphore);
            if(strlen(context->network_handle->network_mqtt_vars->text_buffer) == 0)
            {
                xSemaphoreGive(context->network_handle->network_mqtt_vars->mqtt_buffer_semaphore);
                return pdFALSE;
            }
            
            
            return pdTRUE;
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
    while(1)
    {
        logs_event_bits = xEventGroupWaitBits(casted_args->logs_handle->logs_vars->logs_event_group, 
        LOGS_NEW_LOG|LOGS_MQTT_NEED_TO_SEND_LOGS, pdTRUE, pdFALSE, portMAX_DELAY);
        if((logs_event_bits & LOGS_NEW_LOG) != 0)
        {
            if(casted_args->logs_handle->logs_vars->enabled_console_logs_display == 1)
            {
                xTaskNotifyGive(casted_args->logs_handle->logs_decode_task);
            }
            if(casted_args->logs_handle->logs_vars->enabled_ws_client_logs_display == 1)
            {
                if(xSemaphoreTake(casted_args->logs_handle->logs_vars->logs_semaphore, portMAX_DELAY) && xSemaphoreTake(casted_args->network_handle->server_config->sock_ctx_semaphore, 10))
                {
                    sprintf(casted_args->network_handle->server_config->sock_ctx, "%s", casted_args->logs_handle->logs_vars->ws_cursor);
                    casted_args->logs_handle->logs_vars->ws_cursor = casted_args->logs_handle->logs_vars->logs + strlen(casted_args->logs_handle->logs_vars->logs);
                }
                
                httpd_queue_work(casted_args->network_handle->server_config->http_server, send_logs_to_ws_client, (void*)casted_args);
            }
        }
        if((logs_event_bits & LOGS_MQTT_NEED_TO_SEND_LOGS) != 0 && casted_args->logs_handle->logs_vars->enabled_mqtt_client_logs_display == 1)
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
        if(xSemaphoreTake(casted_args->logs_handle->logs_vars->logs_semaphore, portMAX_DELAY))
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
    xTaskCreatePinnedToCore(LOGS_task_func, "LOGS_task_func", 2048, (void*)context, 4, &context->logs_handle->logs_task, 0);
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
#ifdef __cplusplus
}
#endif