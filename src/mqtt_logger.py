import paho.mqtt.client as mqtt
import json
import re
from datetime import datetime

# Konfiguracja
MQTT_BROKER = "broker.emqx.io"
MQTT_PORT = 8883
MQTT_TOPICS = [("dom/alarm/sensors", 0), ("dom/alarm/ruch", 0)]

LOG_FILE = "esp32_log.txt"

def on_connect(client, userdata, flags, rc):
    print(f"Połączono z brokerem, kod: {rc}")
    for topic, qos in MQTT_TOPICS:
        client.subscribe(topic, qos)
        print(f"Subskrybowano: {topic}")

def on_message(client, userdata, msg):
    try:
        # Odczytaj surowy payload (bytes)
        payload_bytes = msg.payload
        # Konwersja na string z ignorowaniem błędnych znaków
        raw_str = payload_bytes.decode('utf-8', errors='replace')
        
        # Wyodrębnij timestamp (wspólny dla obu typów)
        ts_match = re.search(r'"timestamp":"([^"]+)"', raw_str)
        timestamp = ts_match.group(1) if ts_match else datetime.now().strftime("%Y-%m-%d %H:%M:%S")
        
        # Rozróżnienie na podstawie tematu MQTT
        if msg.topic == "dom/alarm/sensors":
            temp_match = re.search(r'"temperature":([\d.]+)', raw_str)
            hum_match = re.search(r'"humidity":([\d.]+)', raw_str)
            temperature = temp_match.group(1) if temp_match else "?"
            humidity = hum_match.group(1) if hum_match else "?"
            entry = f"{timestamp} | SENSOR | Temp: {temperature}°C, Wilg: {humidity}%"
        
        elif msg.topic == "dom/alarm/ruch":
            event_match = re.search(r'"event":"([^"]+)"', raw_str)
            sensor_match = re.search(r'"sensor":"([^"]+)"', raw_str)
            event = event_match.group(1) if event_match else "?"
            sensor = sensor_match.group(1) if sensor_match else "?"
            entry = f"{timestamp} | ALARM | {event} | sensor: {sensor}"
        
        else:
            entry = f"{timestamp} | INNE | {raw_str[:100]}"
        
        # Zapis do pliku
        with open(LOG_FILE, "a", encoding="utf-8") as f:
            f.write(entry + "\n")
        print(entry)
        
    except Exception as e:
        error_entry = f"{datetime.now()} | BŁĄD | {e} | raw hex: {msg.payload.hex()[:100]}"
        with open(LOG_FILE, "a", encoding="utf-8") as f:
            f.write(error_entry + "\n")
        print(error_entry)

def main():
    client = mqtt.Client()
    client.on_connect = on_connect
    client.on_message = on_message
    
    client.tls_set()  # używa systemowych certyfikatów CA
    client.connect(MQTT_BROKER, MQTT_PORT, 60)
    
    print(f"Logi zapisywane do: {LOG_FILE}")
    client.loop_forever()

if __name__ == "__main__":
    main()