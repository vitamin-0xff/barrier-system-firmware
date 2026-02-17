#include <stdio.h>
#include <stdlib.h>
#include "esp_log.h"
#include "mqtt_client.h"
#include "nvs_flash.h"
#include "esp_event.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "MQTT_DEMO";
static const char *TOPIC_DEMO = "/demo-topic";
static const char *broker_url = "mqtt://broker.hivemq.com";
static const char *APP_TOPIC = "/app-topic-one-to-one";
static const char *APP_TOPIC_OTHER_SIDE = "/app-topic-one-to-other";

/**
 * @brief Wi-Fi those cridentials are used to connect to a local phone hotspot!
 */
#define WIFI_SSID "Redmi Note 10 Pro"
#define WIFI_PASS "97587890"
#define MAX_RETRY 5

#define WAIT_WIFI_CONNECT BIT10

int retry_count = 0;

EventGroupHandle_t group;



// Forward declaration
static void mqtt_app_start(void);

// Handles Wi-Fi + IP events
static void wifi_event_handler(
    void *arg,
    esp_event_base_t event_base,
    int32_t event_id,
    void *event_data)
{
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START)
    {
        // esp_wifi_connect();
        ESP_ERROR_CHECK(esp_wifi_scan_start(NULL, false)); 
    }

    if(event_base == WIFI_EVENT && event_id == WIFI_EVENT_SCAN_DONE) {
        wifi_ap_record_t* ap_records = malloc(10 * sizeof(wifi_ap_record_t));
        uint16_t ap_count = 10;
        ESP_ERROR_CHECK(esp_wifi_scan_get_ap_records(&ap_count, ap_records));
        ESP_LOGI(TAG, "Number of APs found: %d", ap_count);
        for (int i = 0; i < ap_count; i++) {
            ESP_LOGI(TAG, "SSID: %s, RSSI: %d", ap_records[i].ssid, ap_records[i].rssi);
            if(strcmp((char*)ap_records[i].ssid, WIFI_SSID) == 0) {
                ESP_LOGI(TAG, "Target SSID found, connecting...");
                esp_wifi_connect();
                break;
            }
        }
        free(ap_records);
    }
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED)
    {
        wifi_event_sta_disconnected_t *disconnected_event = (wifi_event_sta_disconnected_t *)event_data;
        ESP_LOGW(TAG, "Disconnected from Wi-Fi, reason: %d", disconnected_event->reason);
        if (retry_count < MAX_RETRY)
        {
            esp_wifi_connect();
            retry_count++;
            ESP_LOGI(TAG, "Retry connecting...");
        }else {
            ESP_LOGE(TAG, "Failed to connect to Wi-Fi after %d attempts", MAX_RETRY);
        }
    }
    else if (event_base == IP_EVENT &&
             event_id == IP_EVENT_STA_GOT_IP) {
        // Start MQTT logic
        xEventGroupSetBits(
            group,
            WAIT_WIFI_CONNECT
        );      
        retry_count = 0;
    }
}

/*
 * MQTT event handler
 * This function is called whenever MQTT events occur
 * (*esp_event_handler_t)(void* event_handler_arg,
                                    esp_event_base_t event_base,
                                    int32_t event_id,
                                    void* event_data);
 */
static void mqtt_event_handler_cb(void *handler_args,
                                  esp_event_base_t event_base,
                                  int32_t event_id,
                                  void *event_data)
{
    // Client handle from the event
    esp_mqtt_event_handle_t event = (esp_mqtt_event_handle_t)event_data;
    esp_mqtt_client_handle_t client = event->client;

    // Handle different MQTT event types
    switch (event_id)
    {

    // Triggered when MQTT connects successfully
    case MQTT_EVENT_CONNECTED:
        ESP_LOGI(TAG, "MQTT connected");

        // Subscribe to a topic
        esp_mqtt_client_subscribe(client, TOPIC_DEMO, 1);
        esp_mqtt_client_subscribe(client, APP_TOPIC, 1);

        // Publish an initial message
        esp_mqtt_client_publish(
            client,
            APP_TOPIC_OTHER_SIDE,
            "Hello from ESP32!",
            0, // message length (0 = auto)
            0, // QoS level
            0  // retain flag
        );
        break;

    // Triggered when data is received from a subscribed topic
    case MQTT_EVENT_DATA:
        ESP_LOGI(TAG, "Received topic");
        ESP_LOGI("MQTT_HANDLER","Topic: %.*s\r\n", event->topic_len, event->topic);
        ESP_LOGI("MQTT_HANDLER","DATA: %.*s\r\n", event->data_len, event->data);

        if(strncmp(event->topic, APP_TOPIC, event->topic_len) == 0 && strncmp(event->data, "ping", event->data_len) == 0) {
            ESP_LOGI(TAG, "Received ping on app topic, sending pong..."); // Handle message for app topic
            esp_mqtt_client_publish(
                client,
                APP_TOPIC_OTHER_SIDE,
                "PONG",
                0, // message length (0 = auto)
                0, // QoS level
                0  // retain flag
            );
        }
        break;
    // Triggered if MQTT disconnects
    case MQTT_EVENT_DISCONNECTED:
        ESP_LOGW(TAG, "MQTT disconnected");
        break;

    default:
        break;
    }
}

/*
 * Initialize and start MQTT client
 */
static void mqtt_app_start()
{
    // MQTT broker configuration
    esp_mqtt_client_config_t mqtt_cfg = {
        .broker.address.uri = broker_url,
    };

    // Create MQTT client instance
    esp_mqtt_client_handle_t client =
        esp_mqtt_client_init(&mqtt_cfg);

    // Register event handler

    /**
     * (*esp_event_handler_t)(void* event_handler_arg,
                                    esp_event_base_t event_base,
                                    int32_t event_id,
                                    void* event_data);
     */
    esp_mqtt_client_register_event(
        client,
        ESP_EVENT_ANY_ID,
        mqtt_event_handler_cb,
        NULL);
    /**
     * wait until connect to wifi
     */
    xEventGroupWaitBits(group, WAIT_WIFI_CONNECT, pdFALSE, pdTRUE, portMAX_DELAY);
    ESP_LOGI("MQTT_APP_START","Connected to wifi");
    // Start MQTT client
    esp_mqtt_client_start(client);
}

void wifi_init_sta(void)
{

    esp_netif_create_default_wifi_sta();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    esp_wifi_init(&cfg);

    esp_event_handler_instance_register(
        WIFI_EVENT,
        ESP_EVENT_ANY_ID,
        &wifi_event_handler,
        NULL,
        NULL);

    esp_event_handler_instance_register(
        IP_EVENT,
        IP_EVENT_STA_GOT_IP,
        &wifi_event_handler,
        NULL,
        NULL);

    wifi_config_t wifi_config = {
        .sta = {
            .ssid = WIFI_SSID,
            .password = WIFI_PASS,
        },
    };

    esp_wifi_set_mode(WIFI_MODE_STA);
    esp_wifi_set_config(
        WIFI_IF_STA,
        &wifi_config);
    esp_wifi_start();
}

/*
 * Main application entry point
 */
void app_main(void)
{
    // Initialize non-volatile storage
    ESP_ERROR_CHECK(nvs_flash_init());

    // Initialize TCP/IP stack
    ESP_ERROR_CHECK(esp_netif_init());
    /**
     * init bits group for wifi connection
     */
    group = xEventGroupCreate();
    // Create default event loop
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    wifi_init_sta();
    mqtt_app_start();

    // Keep main task alive
    while (1)
    {
        vTaskDelay(pdMS_TO_TICKS(5000));
    }
}
