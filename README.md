# ESP32 MQTT Environmental Monitor (DHT11)

A robust IoT firmware for ESP32 developed with **ESP-IDF v5.5**. This project implements a custom driver for the DHT11 sensor capable of detecting and correcting common timing anomalies (Bit-Shift errors) found in low-cost sensors, ensuring reliable data transmission via MQTT.

# 🚀 Key Features

- **Custom Single-Wire Driver:** Implements specific timing logic for DHT11 using microsecond precision (```ets_delay_us```) and Critical Sections to prevent RTOS context switching interference.

- **Automatic Error Correction:** Includes a heuristic algorithm to detect "doubled" values (Bit-Shift Left) often caused by specific DHT11 clones or timing mismatches, automatically correcting the data before transmission.

- **MQTT Integration:** Publishes Temperature and Humidity to separate topics using the esp-mqtt component.

- **Reconnection Logic:** Auto-reconnects to Wi-Fi and MQTT Broker upon disconnection.

# 🛠️ Hardware Requirements

- **MCU:** ESP32 DevKit V1 (or similar ESP32 board).

- **Sensor:** DHT11 Temperature & Humidity Sensor.

- **Connection:**
    - VCC -> 3.3V
    - GND -> GND
    - DATA -> GPIO 2 (Configurable in ```main.c```)

# ⚙️ Configuration

Open ```main.c``` to configure your network credentials and Broker settings:

```
// WiFi Configuration
#define WIFI_SSID      "YOUR_WIFI_SSID"
#define WIFI_PASS      "YOUR_WIFI_PASSWORD"

// MQTT Configuration
#define MQTT_BROKER_URI "mqtt://broker.hivemq.com" // Or your private broker

// Topic Definitions
#define TOPIC_TEMP "mestrado/iot/aluno/mello/temperatura"
#define TOPIC_HUMI "mestrado/iot/aluno/mello/umidade"
```

# 📦 How to Build and Flash

This project uses the Espressif IoT Development Framework (ESP-IDF).

**Clone the repository:**
```
git clone https://github.com/brunojaciel/esp32-mqtt-dht11-monitor.git
cd esp32-mqtt-dht11-monitor
```

**Set target to ESP32:**
```
idf.py set-target esp32
```

**Build the project:**
```
idf.py build
```

**Flash and Monitor:**
(Ensure you have the correct permissions for /dev/ttyACM0 or /dev/ttyUSB0)
```
idf.py -p /dev/ttyACM0 flash monitor
```

# 🐛 The "Bit-Shift" Issue

Some DHT11 sensors, when read by faster MCUs like the ESP32, may exhibit a timing offset where an initial response bit is misinterpreted. This results in binary data being shifted left by 1 position, effectively **multiplying all values by 2** (e.g., 24°C is read as 48°C, 60% humidity as 120%).

This firmware detects this anomaly (e.g., checking if Humidity > 100%) and mathematically corrects it (```value >> 1```) on the fly, ensuring data integrity without needing hardware replacements.

# 📝 License

This project is open-source.
