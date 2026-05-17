#include "System_Setup.h"
#ifdef __cplusplus
extern "C" {
#endif
ESP_EVENT_DEFINE_BASE(MY_NETWORK_EVENT);
static int num_connection_retries = 0;
static bool reconnection = false;
typedef struct NETWORK_task_args
{
    NETWORK_handle_t* network_handle_ptr;
    UARTtransmitter_handle_t* transmitter_handle_ptr;
} NETWORK_task_args;
static NETWORK_task_args task_args;
typedef struct LEDsensor_variables
{
    adc_continuous_handle_t adc_handle;
    adc_continuous_evt_cbs_t adc_event_conv;
    bool if_LED_is_ON;
    TaskHandle_t LEDtaskHandler;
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
    wifi_config_t wifi_config;
    wifi_ap_record_t* all_access_points;
    int number_of_access_points;
    EventGroupHandle_t network_events;    
} NETWORK_variables;

typedef struct SERVER_variables
{
    httpd_handle_t http_server;
    esp_event_handler_instance_t http_event_handler_instance;
    httpd_req_t* session_recv;
    char* sock_ctx;
} SERVER_variables;

typedef struct NETWORK_mqtt_variables
{
    esp_mqtt_client_handle_t mqtt_client;
} NETWORK_mqtt_variables;

typedef enum my_network_events_t
{
    MY_NETWORK_WRONG_PWD = 0, //incorrect password
    MY_NETWORK_UNESTAB_CNCT = -1 //unestablished connection
} my_network_events_t;

bool IRAM_ATTR CheckADCvalueMore(adc_continuous_handle_t handle, const adc_continuous_evt_data_t *edata, void *user_data)
{
    LEDsensor_variables* casted_user_data = (LEDsensor_variables*)user_data;
    BaseType_t higher_prior_task = pdFALSE;
    for(int i = 0; i<edata->size/SOC_ADC_DIGI_RESULT_BYTES; i++)
    {
        adc_digi_output_data_t* p = (adc_digi_output_data_t*)(edata->conv_frame_buffer) + i;
        if(p->type1.data>300 && casted_user_data->if_LED_is_ON == false)
        {
            vTaskNotifyGiveFromISR(casted_user_data->LEDtaskHandler, &higher_prior_task);
            break;
        }
        else if(p->type1.data<290 && casted_user_data->if_LED_is_ON == true)
        {
            vTaskNotifyGiveFromISR(casted_user_data->LEDtaskHandler, &higher_prior_task);
            break;
        }
    }
    return higher_prior_task == pdTRUE;
}

void Task_func(void* LED_sensor_data)
{
    LEDsensor_variables* casted_LEDdata = (LEDsensor_variables*)LED_sensor_data;
    while(1)
    {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        if(!casted_LEDdata->if_LED_is_ON)
        {
            ESP_LOGI("LED STATE", "LED is ON");
            casted_LEDdata->if_LED_is_ON = true;
        }
        else if(casted_LEDdata->if_LED_is_ON)
        {
            ESP_LOGI("LED STATE", "LED is OFF");
            casted_LEDdata->if_LED_is_ON = false;
        }
    }
}

void new_LEDsensor_handle(LEDsensor* led_handle)
{
    led_handle->vars = (LEDsensor_variables*)malloc(sizeof(LEDsensor_variables));
    xTaskCreatePinnedToCore(Task_func, "Task", 2048, (void*)led_handle->vars, 5, &led_handle->vars->LEDtaskHandler, 0);
    adc_continuous_handle_cfg_t adc_handle_cfg = 
    {
        .conv_frame_size = ADC_FRAME_SIZE,
        .max_store_buf_size = ADC_BUFFER_SIZE,
        .flags.flush_pool = 1
    };
    adc_continuous_new_handle(&adc_handle_cfg, &led_handle->vars->adc_handle);
    adc_digi_pattern_config_t adc_pattern = 
    {
        .atten = ADC_ATTEN_DB_11,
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
    adc_continuous_config(led_handle->vars->adc_handle, &adc_config);
    led_handle->vars->adc_event_conv.on_conv_done = CheckADCvalueMore;
    led_handle->vars->adc_event_conv.on_pool_ovf = NULL;
    adc_continuous_register_event_callbacks(led_handle->vars->adc_handle, &led_handle->vars->adc_event_conv, (void*)led_handle->vars);
    adc_continuous_start(led_handle->vars->adc_handle);
}

void UART_transmission_task(void* UART_transmiter_data)
{
    UARTtransmiter_variables* casted_UART_data = (UARTtransmiter_variables*)UART_transmiter_data;
    uart_driver_install(casted_UART_data->uart_port, 1024, 0, 10, &casted_UART_data->uart_events_queue, 0);
    uart_config_t uart_config = 
    {
        .baud_rate = 115200,
        .data_bits = UART_DATA_8_BITS,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .source_clk = UART_SCLK_APB
    };
    uart_param_config(casted_UART_data->uart_port, &uart_config);
    char* text_buffer = casted_UART_data->uart_message.text_buffer;
    int message_length = 0;
    while(1)
    {
        if(casted_UART_data->uart_enter_enabled == false)
        {
            ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
            casted_UART_data->uart_enter_enabled = true;
        }
        if(casted_UART_data->uart_enter_enabled == true)
        {
            if(xQueueReceive(casted_UART_data->uart_events_queue, &casted_UART_data->uart_event, portMAX_DELAY))
        {
            switch (casted_UART_data->uart_event.type)
            {
                case UART_DATA:
                {
                    
                    uart_read_bytes(casted_UART_data->uart_port, (void*)(text_buffer+message_length), casted_UART_data->uart_event.size, 10);
                    message_length += casted_UART_data->uart_event.size;
                    if(text_buffer[message_length-1] == '\r' || text_buffer[message_length-1] == '\n')
                    {
                        text_buffer[message_length-2] = '\0';
                        casted_UART_data->uart_message.size = message_length;
                        xQueueSend(casted_UART_data->uart_transmitter_queue, &casted_UART_data->uart_message, 0);
                        uart_flush(casted_UART_data->uart_port);
                        casted_UART_data->uart_enter_enabled = false;
                        message_length = 0;
                    }
                    break;
                }
                case UART_BUFFER_FULL:
                case UART_FIFO_OVF:
                {
                    uart_flush(casted_UART_data->uart_port);
                    message_length = 0;
                    xQueueReset(casted_UART_data->uart_events_queue);
                    break;
                }
                default:
                    break;
            }
        }
        }
        
        
        
    }
}

void new_UART_transmiter_handler(UARTtransmitter_handle_t* uart_transmitter_handle)
{
    uart_transmitter_handle->uart_receive_buffer = (UARTmessage*)heap_caps_malloc(1024*sizeof(char), MALLOC_CAP_8BIT);
    uart_transmitter_handle->UARTtransmitter_config = (UARTtransmiter_variables*)heap_caps_malloc(sizeof(UARTtransmiter_variables), MALLOC_CAP_8BIT);
    uart_transmitter_handle->UARTtransmitter_config->uart_port = UART_NUM_0;
    uart_transmitter_handle->UARTtransmitter_config->uart_transmitter_queue = xQueueCreate(1, sizeof(UARTmessage));
    xTaskCreatePinnedToCore(UART_transmission_task, "UART_transmission_task", 2048, (void*)uart_transmitter_handle->UARTtransmitter_config, 4, &uart_transmitter_handle->UARTtransmitter_config->uart_transmission_task, 0);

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

void NETWORK_setup_wifi(NETWORK_handle_t* network_handle);
void NETWORK_scan_net(NETWORK_handle_t* network_handle);
void NETWORK_print_all_access_points(NETWORK_handle_t* network_handle);
void NETWORK_config_wifi_station(NETWORK_handle_t* network_handle, wifi_ap_record_t* access_point, char* password);
void NETWORK_choose_access_point(NETWORK_task_args* network_task_args);

void wifi_check_handler(void* event_handler_arg, esp_event_base_t event_base, int32_t event_id, void* event_data)
{
    NETWORK_task_args* casted_handler_arg = (NETWORK_task_args*)event_handler_arg;
    if(event_base == WIFI_EVENT)
    {
        if(event_id == WIFI_EVENT_STA_START)
        {
            xEventGroupSetBits(casted_handler_arg->network_handle_ptr->network_config->network_events, WIFI_START);
        }
        else if(event_id == WIFI_EVENT_STA_DISCONNECTED && reconnection == false)
        {
            wifi_event_sta_disconnected_t* casted_event_data = (wifi_event_sta_disconnected_t*)event_data;
            if (casted_event_data->reason == 15) //inapropriate password
            {
                reconnection = true;
                //xEventGroupSetBits(casted_handler_arg->network_handle_ptr->network_config->network_events, WIFI_INCORRECT_PWD);
            }
            else if(num_connection_retries < MAX_WIFI_RECONNECTION_NUM && reconnection == false)
            {
                reconnection = true;
                num_connection_retries += 1;
                xEventGroupSetBits(casted_handler_arg->network_handle_ptr->network_config->network_events, WIFI_INESTAB_CNCT);
            }
            else
            {
                
                xEventGroupSetBits(casted_handler_arg->network_handle_ptr->network_config->network_events, WIFI_DISCONNECTED);
            }
            
        }
        else if(event_id == WIFI_EVENT_AP_START)
        {
            esp_netif_ip_info_t ip_info;
            esp_netif_get_ip_info(casted_handler_arg->network_handle_ptr->network_config->wifi_ap_if, &ip_info);
            ESP_LOGI("MESSAGE", "My AP IP : " IPSTR, IP2STR(&ip_info.ip));
            xEventGroupSetBits(casted_handler_arg->network_handle_ptr->network_config->network_events, WIFI_AP_START);
        }
    }
    else if(event_base == IP_EVENT)
    {
        if(event_id == IP_EVENT_STA_GOT_IP)
        {
            ip_event_got_ip_t* casted_event_data = (ip_event_got_ip_t*)event_data;
            ESP_LOGI("MESSAGE", "GOT IP : " IPSTR, IP2STR(&casted_event_data->ip_info.ip));
            xEventGroupSetBits(casted_handler_arg->network_handle_ptr->network_config->network_events, WIFI_CONNECTED);
        }
    }
    else if(event_base == ESP_HTTP_SERVER_EVENT)
    {
        if(event_id == HTTP_SERVER_EVENT_START)
        {
            ESP_LOGI("MESSAGE", "HTTP SERVER STARTED");
            xEventGroupSetBits(casted_handler_arg->network_handle_ptr->network_config->network_events, HTTP_SERVER_LAUNCHED);
        }
    }
}

void NETWORK_setup_wifi(NETWORK_handle_t* network_handle)
{
    esp_netif_init();
    esp_event_handler_t wifi_and_ip_event_handler = wifi_check_handler;
    esp_event_loop_create_default();
    esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_and_ip_event_handler, (void*)&task_args, &network_handle->network_config->wifi_event_handler_instance);
    esp_event_handler_instance_register(IP_EVENT, ESP_EVENT_ANY_ID, wifi_and_ip_event_handler, (void*)&task_args, &network_handle->network_config->ip_event_handler_instance);
    esp_event_handler_instance_register(ESP_HTTP_SERVER_EVENT, ESP_EVENT_ANY_ID, wifi_and_ip_event_handler, (void*)&task_args, &network_handle->server_config->http_event_handler_instance);
    network_handle->network_config->wifi_sta_if = esp_netif_create_default_wifi_sta();
    network_handle->network_config->wifi_ap_if = esp_netif_create_default_wifi_ap();
    wifi_init_config_t wifi_config = WIFI_INIT_CONFIG_DEFAULT();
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
    esp_wifi_set_mode(WIFI_MODE_APSTA);
    esp_wifi_set_config(WIFI_IF_AP, &wifi_ap_config);
    
    esp_wifi_start();
}

void NETWORK_scan_net(NETWORK_handle_t* network_handle)
{
    if(network_handle->network_config->all_access_points != NULL)
    {
        heap_caps_free(network_handle->network_config->all_access_points);
        network_handle->network_config->all_access_points = NULL;
        network_handle->network_config->number_of_access_points = 0;
    }
    wifi_scan_config_t wifi_scan_conf = 
    {
        .ssid = NULL,
        .bssid = NULL,
        .scan_type = WIFI_SCAN_TYPE_ACTIVE,
        .channel = 0,
        .show_hidden = false
    };
    esp_wifi_scan_start(&wifi_scan_conf, true);
    uint16_t number_ap;
    esp_wifi_scan_get_ap_num(&number_ap);
    network_handle->network_config->all_access_points = (wifi_ap_record_t*)heap_caps_malloc(number_ap*sizeof(wifi_ap_record_t), MALLOC_CAP_8BIT);
    esp_wifi_scan_get_ap_records(&number_ap, network_handle->network_config->all_access_points);
    network_handle->network_config->number_of_access_points = number_ap;
}

void NETWORK_print_all_access_points(NETWORK_handle_t* network_handle)
{

    if (network_handle->network_config->all_access_points != NULL)
    {
        char* ptr = network_handle->server_config->sock_ctx;
        for(int i = 0; i<network_handle->network_config->number_of_access_points; i++)
        {
            ESP_LOGI("NETWORKS", "Network %d : %s", i+1, network_handle->network_config->all_access_points[i].ssid);
            int len = sprintf(ptr, "Network %d : %s\n\r", i+1, network_handle->network_config->all_access_points[i].ssid);
            //int len = sprintf(ptr, "Network %d : %.32s\n", i+1, (char*)network_handle->network_config->all_access_points[i].ssid);
            ptr += len;
        }
        *ptr = '\0';
        ESP_LOGI("NETWORKS", "IN CONTEXT %s", network_handle->server_config->sock_ctx);
    }
}

void NETWORK_config_wifi_station(NETWORK_handle_t* network_handle, wifi_ap_record_t* access_point, char* password)
{
    wifi_sta_config_t station_configs = 
    {
        .bssid_set = 0
    };
    strncpy((char*)station_configs.password, password, 64*sizeof(uint8_t));
    strncpy((char*)station_configs.ssid, (char*)access_point->ssid, 32*sizeof(uint8_t));
    memcpy(station_configs.bssid, access_point->bssid, 6);
    wifi_config_t wifi_cfg = 
    {
        .sta = station_configs
    };
    network_handle->network_config->wifi_config = wifi_cfg;
    esp_wifi_set_config(WIFI_IF_STA, &wifi_cfg);
}




void mqtt_event_handler_func(void* event_handler_arg, esp_event_base_t event_base, int32_t event_id, void* event_data)
{
    NETWORK_handle_t* casted_args = (NETWORK_handle_t*)event_handler_arg;
    if(event_id == MQTT_EVENT_CONNECTED)
    {
        ESP_LOGI("MESSAGE", "CONNECTED TO MQTT SERVER");
        xEventGroupSetBits(casted_args->network_config->network_events, MQTT_BROKER_CONNECTED|MQTT_BROKER_FIRST_CONNECTION);
    }
    if(event_id == MQTT_EVENT_PUBLISHED)
    {
        ESP_LOGI("MESSAGE", "MQTT MESSAGE PUBLISHED");
    }
    if(event_id == MQTT_EVENT_DISCONNECTED || event_id == MQTT_EVENT_ERROR)
    {
        esp_mqtt_event_handle_t casted_event_data = (esp_mqtt_event_handle_t)event_data;
        if(casted_event_data->error_handle->error_type == MQTT_ERROR_TYPE_CONNECTION_REFUSED)
        {
            ESP_LOGI("MESSAGE", "TCP ERROR");
        }
    }
    
}
void NETWORK_mqtt_task(void* network_handle)
{
    NETWORK_handle_t* casted_network_handle = (NETWORK_handle_t*)network_handle;
    uint8_t esp_mac[6];
    esp_read_mac(esp_mac, ESP_MAC_WIFI_STA);
    char mac_str[13];
    snprintf(mac_str, sizeof(mac_str), "%02X%02X%02X%02X%02X%02X", 
    esp_mac[0], esp_mac[1], esp_mac[2], esp_mac[3], esp_mac[4], esp_mac[5]);
    esp_mqtt_client_config_t mqtt_client_config = 
    {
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
    casted_network_handle->network_mqtt_vars->mqtt_client = esp_mqtt_client_init(&mqtt_client_config);
    esp_event_handler_t mqtt_event_handler = mqtt_event_handler_func;
    esp_mqtt_client_register_event(casted_network_handle->network_mqtt_vars->mqtt_client, MQTT_EVENT_ANY, mqtt_event_handler, (void*)casted_network_handle);
    ESP_ERROR_CHECK(esp_mqtt_client_start(casted_network_handle->network_mqtt_vars->mqtt_client));
    EventBits_t mqtt_bits;
    while(1)
    {
        mqtt_bits = xEventGroupWaitBits(casted_network_handle->network_config->network_events, MQTT_BROKER_CONNECTED|MQTT_BROKER_FIRST_CONNECTION, pdFALSE, pdFALSE, portMAX_DELAY);
        if((mqtt_bits & MQTT_BROKER_FIRST_CONNECTION)!=0)
        {
            ESP_LOGI("MESSAGE", "CLIENT_ID : %s", mac_str);
            xEventGroupClearBits(casted_network_handle->network_config->network_events, MQTT_BROKER_FIRST_CONNECTION);
            esp_mqtt_client_publish(casted_network_handle->network_mqtt_vars->mqtt_client, "BuildingPulse", "THIS IS SECOND CONNECTION", 25, 1, true);
        }
        
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
    
}

void NETWORK_connect_to_chosen_access_point(NETWORK_task_args* network_task_args)
{
    size_t double_point_pos = strcspn(network_task_args->network_handle_ptr->server_config->sock_ctx, ":");
    char numc[3];
    memcpy(numc, network_task_args->network_handle_ptr->server_config->sock_ctx, double_point_pos);
    char pwdc[33];
    sprintf(pwdc, "%s", network_task_args->network_handle_ptr->server_config->sock_ctx+double_point_pos+1);
    int num = atoi(numc);
    ESP_LOGI("MESSAGE", "Connection to network %s. Password: %s", network_task_args->network_handle_ptr->network_config->all_access_points[num-1].ssid, pwdc);
    NETWORK_config_wifi_station(network_task_args->network_handle_ptr, &network_task_args->network_handle_ptr->network_config->all_access_points[num-1], pwdc);
    ESP_ERROR_CHECK(esp_wifi_connect());
    //ESP_LOGI("MESSAGE", "Choose the network : ");
    //UART_transmitter_start_entering(network_task_args->transmitter_handle_ptr);
    //UART_transmitter_receive(network_task_args->transmitter_handle_ptr);
    //ESP_LOGI("MESSAGE", "Chosen NUMBER [%s], please enter password:\n", network_task_args->transmitter_handle_ptr->uart_receive_buffer->text_buffer);
    //int network_number = atoi(network_task_args->transmitter_handle_ptr->uart_receive_buffer->text_buffer);
    //ESP_LOGI("MESSAGE", "Chosen Network [%s], please enter password:\n", network_task_args->network_handle_ptr->network_config->all_access_points[network_number-1].ssid);
    //UART_transmitter_start_entering(network_task_args->transmitter_handle_ptr);
    //UART_transmitter_receive(network_task_args->transmitter_handle_ptr);
    //ESP_LOGI("MESSAGE", "Entered password : %s\n", network_task_args->transmitter_handle_ptr->uart_receive_buffer->text_buffer);
    //NETWORK_config_wifi_station(network_task_args->network_handle_ptr, &network_task_args->network_handle_ptr->network_config->all_access_points[network_number-1], network_task_args->transmitter_handle_ptr->uart_receive_buffer->text_buffer);
}

esp_err_t hello_uri_handler(httpd_req_t* recv)
{
    NETWORK_handle_t* casted_ctx = (NETWORK_handle_t*)recv->user_ctx;
    int sockfd = httpd_req_to_sockfd(recv);
    size_t length = httpd_req_get_hdr_value_len(recv, "Host") + 1;
    char* buf = (char*)malloc(length);
    struct sockaddr_in6 addr6;
    socklen_t addrlen = sizeof(addr6);
    if(getpeername(sockfd, (struct sockaddr *)&addr6, &addrlen) == 0)
    {
        char client_ip[INET_ADDRSTRLEN];
        struct in_addr addr;
        memcpy(&addr.s_addr, &addr6.sin6_addr.s6_addr[12], 4);
        inet_ntoa_r(addr.s_addr, client_ip, INET_ADDRSTRLEN);
        ESP_LOGI("MESSAGE", "Client connected : %s", client_ip);
    }
    //httpd_resp_set_type(recv, "text/plain; charset=utf-8");
    //httpd_resp_sendstr(recv, "Scanning...");
    httpd_req_async_handler_begin(recv, &casted_ctx->server_config->session_recv);
    xEventGroupSetBits(casted_ctx->network_config->network_events, HTTP_ASK_TO_SCAN_NETWORK);
    free(buf);
    return ESP_OK;
}

void send_network_scan(void* args)
{
    NETWORK_handle_t* casted_args = (NETWORK_handle_t*)args;
    httpd_resp_send(casted_args->server_config->session_recv, casted_args->server_config->sock_ctx, strlen(casted_args->server_config->sock_ctx));
    httpd_req_async_handler_complete(casted_args->server_config->session_recv);
    casted_args->server_config->session_recv = NULL;
}

esp_err_t connect_network_uri_handler(httpd_req_t* recv)
{
    NETWORK_handle_t* casted_user_ctx = (NETWORK_handle_t*)recv->user_ctx; 
    size_t url_len = httpd_req_get_url_query_len(recv)+1;
    char* buf = (char*)malloc(url_len);
    char num_buf[3]; 
    if(httpd_req_get_url_query_str(recv, buf, url_len) == ESP_OK)
    {
        httpd_query_key_value(buf, "network_num", num_buf, sizeof(num_buf));
    }
    free(buf);
    size_t hdr_len = httpd_req_get_hdr_value_len(recv, "Password")+1;
    char* buf_pwd = (char*)malloc(hdr_len);
    ESP_ERROR_CHECK(httpd_req_get_hdr_value_str(recv, "Password", buf_pwd, hdr_len));
    sprintf(casted_user_ctx->server_config->sock_ctx, "%s:%s", num_buf, buf_pwd);
    free(buf_pwd);
    httpd_resp_sendstr(recv, "Connecting...");
    xEventGroupSetBits(casted_user_ctx->network_config->network_events, HTTP_GOT_WIFI_CREDENTIALS);
    return ESP_OK;
}

void NETWORK_launch_http_server(NETWORK_handle_t* network_handle)
{
    httpd_config_t http_server_config = HTTPD_DEFAULT_CONFIG();
    httpd_start(&network_handle->server_config->http_server, &http_server_config);
    httpd_uri_t hello_uri = 
    {
        .method = HTTP_GET,
        .uri = "/hello",
        .user_ctx = (void*)network_handle,
        .handler = hello_uri_handler
    };
    httpd_uri_t connect_network_uri = 
    {
        .method = HTTP_POST,
        .uri = "/connect_network",
        .user_ctx = (void*)network_handle,
        .handler = connect_network_uri_handler
    };
    httpd_register_uri_handler(network_handle->server_config->http_server, &hello_uri);
    httpd_register_uri_handler(network_handle->server_config->http_server, &connect_network_uri);
}

void NETWORK_operation_task(void* network_task_args)
{
    NETWORK_task_args* casted_args = (NETWORK_task_args*)network_task_args;
    NETWORK_setup_wifi(casted_args->network_handle_ptr);
    EventBits_t network_event_bits;
    while(1)
    {
        network_event_bits = xEventGroupWaitBits(casted_args->network_handle_ptr->network_config->network_events, 
            WIFI_CONNECTED|WIFI_DISCONNECTED|WIFI_START|HTTP_ASK_TO_SCAN_NETWORK|HTTP_GOT_WIFI_CREDENTIALS|WIFI_INESTAB_CNCT|WIFI_AP_START, pdFALSE, 
        pdFALSE, portMAX_DELAY);

       /*else if((network_event_bits & WIFI_INESTAB_CNCT) != 0 && reconnection == true)
        {
            ESP_LOGI("MESSAGE", "TRY TO RECONNECT");
            ESP_ERROR_CHECK(esp_wifi_connect());
            reconnection = false;
        } */

        if((network_event_bits & WIFI_START) != 0)
        {
            NETWORK_scan_net(casted_args->network_handle_ptr);
            NETWORK_print_all_access_points(casted_args->network_handle_ptr);
            xEventGroupClearBits(casted_args->network_handle_ptr->network_config->network_events, WIFI_START);
        }
        if((network_event_bits & WIFI_CONNECTED) != 0)
        {
            xTaskCreatePinnedToCore(NETWORK_mqtt_task, "NETWORK_mqtt_task", 4096, casted_args->network_handle_ptr, 9, &casted_args->network_handle_ptr->mqtt_task, 1);
            xEventGroupSetBits(casted_args->network_handle_ptr->network_config->network_events, MQTT_TASK_IN_PROCESS);
            xEventGroupClearBits(casted_args->network_handle_ptr->network_config->network_events, WIFI_CONNECTED);
        }
        if((network_event_bits & WIFI_AP_START) != 0)
        {
            NETWORK_launch_http_server(casted_args->network_handle_ptr);
            xEventGroupClearBits(casted_args->network_handle_ptr->network_config->network_events, WIFI_AP_START);
        }
        if((network_event_bits & HTTP_ASK_TO_SCAN_NETWORK) != 0)
        {
            NETWORK_scan_net(casted_args->network_handle_ptr);
            NETWORK_print_all_access_points(casted_args->network_handle_ptr);
            xEventGroupClearBits(casted_args->network_handle_ptr->network_config->network_events, HTTP_ASK_TO_SCAN_NETWORK);
            httpd_queue_work(casted_args->network_handle_ptr->server_config->http_server, send_network_scan, (void*)casted_args->network_handle_ptr);
        }
        else if((network_event_bits & HTTP_GOT_WIFI_CREDENTIALS) != 0)
        {
            NETWORK_connect_to_chosen_access_point(casted_args);
            xEventGroupClearBits(casted_args->network_handle_ptr->network_config->network_events, HTTP_GOT_WIFI_CREDENTIALS);
        }
        vTaskDelay(10);
    }
    nvs_flash_erase();
    nvs_flash_deinit();
}



void new_NETWORK_handler(NETWORK_handle_t* network_handle, UARTtransmitter_handle_t* transmitter_handle)
{
    network_handle->network_config = (NETWORK_variables*)heap_caps_malloc(sizeof(NETWORK_variables), MALLOC_CAP_8BIT);
    network_handle->server_config = (SERVER_variables*)heap_caps_malloc(sizeof(SERVER_variables), MALLOC_CAP_8BIT);
    network_handle->network_mqtt_vars = (NETWORK_mqtt_variables*)heap_caps_malloc(sizeof(NETWORK_mqtt_variables), MALLOC_CAP_8BIT);
    network_handle->network_config->all_access_points = NULL;
    network_handle->network_config->number_of_access_points = 0;
    network_handle->network_config->network_events = xEventGroupCreate();
    task_args.network_handle_ptr = network_handle;
    task_args.transmitter_handle_ptr = transmitter_handle;
    network_handle->server_config->sock_ctx = (char*)malloc(1024);
    xTaskCreatePinnedToCore(NETWORK_operation_task, "Network_Operation_Task", 8192, (void*)&task_args, 10, &network_handle->network_task, 1);
}

#ifdef __cplusplus
}
#endif