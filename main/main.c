#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "driver/gpio.h"
#include "esp_timer.h"
#include "rom/ets_sys.h"
#include "nvs_flash.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "mqtt_client.h"

// --- CONFIGURAÇÕES ---
#define DHT_PIN GPIO_NUM_2
#define WIFI_SSID      "BRUNO _JACIEL_2.4"      // <--- ALTERE AQUI
#define WIFI_PASS      "Zeus5547"     // <--- ALTERE AQUI
#define MQTT_BROKER_URI "mqtt://broker.hivemq.com" // <--- SEU BROKER AQUI

// Tópicos
#define TOPIC_TEMP "mestrado/iot/aluno/mello/temperatura"
#define TOPIC_HUMI "mestrado/iot/aluno/mello/umidade"

static const char *TAG = "MQTT_DHT";

// --- VARIÁVEIS DO WI-FI ---
static EventGroupHandle_t s_wifi_event_group;
#define WIFI_CONNECTED_BIT BIT0
esp_mqtt_client_handle_t client = NULL;

// --- CÓDIGO DO DHT11 (O MESMO DE ANTES) ---
typedef struct {
    int temperature;
    int humidity;
    esp_err_t status;
} dht_reading_t;

static int _wait_for_level(int expected_level, int timeout_us) {
    int count = 0;
    while (gpio_get_level(DHT_PIN) != expected_level) {
        if (count++ > timeout_us) return -1;
        ets_delay_us(1);
    }
    return count;
}

dht_reading_t read_dht11() {
    dht_reading_t result = {0, 0, ESP_FAIL};
    uint8_t data[5] = {0, 0, 0, 0, 0};

    // --- FASE 1: PREPARAÇÃO DO BUS ---
    gpio_reset_pin(DHT_PIN);
    gpio_set_direction(DHT_PIN, GPIO_MODE_OUTPUT);
    gpio_set_pull_mode(DHT_PIN, GPIO_PULLUP_ONLY);
    gpio_set_level(DHT_PIN, 1);
    vTaskDelay(200 / portTICK_PERIOD_MS);

    // --- FASE 2: SINAL DE START ---
    gpio_set_level(DHT_PIN, 0);
    vTaskDelay(20 / portTICK_PERIOD_MS); 
    gpio_set_level(DHT_PIN, 1);
    ets_delay_us(30); 
    gpio_set_direction(DHT_PIN, GPIO_MODE_INPUT);

    // --- FASE 3: LEITURA ---
    portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
    portENTER_CRITICAL(&mux);

    // Verifica resposta do sensor
    if (_wait_for_level(0, 85) < 0 || _wait_for_level(1, 85) < 0 || _wait_for_level(0, 85) < 0) {
        portEXIT_CRITICAL(&mux);
        return result; 
    }

    // Lê os 40 bits
    for (int i = 0; i < 40; i++) {
        if (_wait_for_level(1, 55) < 0) {
            portEXIT_CRITICAL(&mux);
            return result;
        }

        // Mede o tempo em ALTO
        int duration = _wait_for_level(0, 75); 
        
        if (duration > 40) { 
            data[i / 8] |= (1 << (7 - (i % 8)));
        }
    }
    portEXIT_CRITICAL(&mux);

    // --- DEBUG: MOSTRAR BYTES BRUTOS NO TERMINAL ---
    // Isso vai te dizer se o sensor está vivo. 
    // Ex esperado: 60 0 24 0 84 (60% Umid, 24°C Temp, Checksum)
    printf("DEBUG RAW: %d %d %d %d %d\n", data[0], data[1], data[2], data[3], data[4]);

    // --- FASE 4: VERIFICAÇÃO E CORREÇÃO FINAL ---
    uint8_t sum = (data[0] + data[1] + data[2] + data[3]) & 0xFF;

    if (data[4] == sum) {
        // O Checksum bateu! Agora vamos ver se os valores fazem sentido físico.
        
        if (data[0] > 100) {
            // CENÁRIO: Checksum válido, mas Umidade > 100% (Impossível).
            // Diagnóstico: Erro de BitShift (Valores Dobrados).
            
            result.humidity = data[0] >> 1;     // Bitwise Shift Right (Divide por 2)
            result.temperature = data[2] >> 1;  // Divide por 2

            result.status = ESP_OK;
        } 
        else {
            // CENÁRIO: Valores normais.
            result.humidity = data[0];
            result.temperature = data[2];
            result.status = ESP_OK;
        }
    } 
    else {
        // Checksum falhou
        printf("Erro Checksum: Calc %d != Lido %d\n", sum, data[4]);
    }

    return result;
}

// --- HANDLERS DO WI-FI ---
static void wifi_event_handler(void* arg, esp_event_base_t event_base,
                                int32_t event_id, void* event_data) {
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        esp_wifi_connect();
        ESP_LOGI(TAG, "Tentando reconectar ao Wi-Fi...");
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        xEventGroupSetBits(s_wifi_event_group, WIFI_CONNECTED_BIT);
        ESP_LOGI(TAG, "Conectado ao Wi-Fi!");
    }
}

void wifi_init_sta(void) {
    s_wifi_event_group = xEventGroupCreate();
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    esp_event_handler_instance_t instance_any_id;
    esp_event_handler_instance_t instance_got_ip;
    ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL, &instance_any_id));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &wifi_event_handler, NULL, &instance_got_ip));

    wifi_config_t wifi_config = {
        .sta = {
            .ssid = WIFI_SSID,
            .password = WIFI_PASS,
        },
    };
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_start());
    
    ESP_LOGI(TAG, "Aguardando conexão Wi-Fi...");
    xEventGroupWaitBits(s_wifi_event_group, WIFI_CONNECTED_BIT, pdFALSE, pdFALSE, portMAX_DELAY);
}

// --- MQTT ---
static void mqtt_event_handler(void *handler_args, esp_event_base_t base, int32_t event_id, void *event_data) {
    if (event_id == MQTT_EVENT_CONNECTED) {
        ESP_LOGI(TAG, "MQTT Conectado ao Broker!");
    } else if (event_id == MQTT_EVENT_DISCONNECTED) {
        ESP_LOGI(TAG, "MQTT Desconectado");
    }
}

static void mqtt_app_start(void) {
    esp_mqtt_client_config_t mqtt_cfg = {
        .broker.address.uri = MQTT_BROKER_URI,
    };
    client = esp_mqtt_client_init(&mqtt_cfg);
    esp_mqtt_client_register_event(client, ESP_EVENT_ANY_ID, mqtt_event_handler, NULL);
    esp_mqtt_client_start(client);
}

// --- APP MAIN ---
void app_main(void)
{
    // 1. Inicializa memória flash (necessário para Wi-Fi)
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    // 2. Conecta no Wi-Fi
    wifi_init_sta();

    // 3. Inicia MQTT
    mqtt_app_start();

    // 4. Loop de Leitura e Envio
    char payload_string[20]; // Buffer para converter int para texto

    while (1) {
        dht_reading_t sensor = read_dht11();

        if (sensor.status == ESP_OK) {
            printf("Lido: %dC, %d%%\n", sensor.temperature, sensor.humidity);
            
            // Converter INT para STRING (MQTT envia texto)
            sprintf(payload_string, "%d", sensor.temperature);
            
            // Publicar Temperatura
            // (client, topic, data, len, qos, retain)
            esp_mqtt_client_publish(client, TOPIC_TEMP, payload_string, 0, 1, 0);

            // Converter e Publicar Umidade
            sprintf(payload_string, "%d", sensor.humidity);
            esp_mqtt_client_publish(client, TOPIC_HUMI, payload_string, 0, 1, 0);

            ESP_LOGI(TAG, "Dados publicados no MQTT");
        } else {
            ESP_LOGE(TAG, "Erro leitura DHT");
        }

        vTaskDelay(5000 / portTICK_PERIOD_MS); // Envia a cada 5 segundos
    }
}