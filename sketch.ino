/*
  Smart Plant Watering - ESP32
  Soil moisture (GPIO34) + DHT22 (GPIO4) + Relay/Pump (GPIO18)

  SIMULATION_MODE = true  -> moisture starts at 100%, drains automatically,
                             and rises while the pump runs (no knob needed).
  
*/

#include <Arduino.h>
#include <DHT.h>

#define SOIL_PIN   34
#define DHT_PIN    4
#define RELAY_PIN  18
#define DHT_TYPE   DHT22

const bool SIMULATION_MODE  = true;
const bool RELAY_ACTIVE_LOW = false;   // true for an active-LOW real relay board

// Calibration (capacitive sensor: HIGH = dry, LOW = wet)
const int SOIL_DRY = 3200;
const int SOIL_WET = 1300;

// Watering logic
const int  MOISTURE_ON_BELOW  = 30;    // % -> pump ON
const int  MOISTURE_OFF_ABOVE = 45;    // % -> pump OFF
const unsigned long MAX_PUMP_RUN_MS  = 15UL * 1000UL;   // safety cutoff
const unsigned long MIN_REST_MS      = 20UL * 1000UL;   // use 60 s+ on real hardware
const unsigned long SENSOR_PERIOD_MS = 2000UL;
const int  ADC_SAMPLES = 16;

// Simulation speeds (percent per 2-second reading)
const float SIM_DRAIN_RATE = 5.0;      // soil drying
const float SIM_WATER_RATE = 6.0;      // soil getting wet while pump runs

DHT dht(DHT_PIN, DHT_TYPE);

bool pumpOn = false;
bool everRan = false;
unsigned long pumpStartMs = 0;
unsigned long pumpStopMs  = 0;
unsigned long lastReadMs  = 0;
float simMoisture = 100.0;

void setPump(bool on) {
  pumpOn = on;
  bool level = RELAY_ACTIVE_LOW ? !on : on;
  digitalWrite(RELAY_PIN, level ? HIGH : LOW);
  if (on) {
    pumpStartMs = millis();
  } else {
    pumpStopMs = millis();
    everRan = true;
  }
}

int readSoilRaw() {
  long sum = 0;
  for (int i = 0; i < ADC_SAMPLES; i++) {
    sum += analogRead(SOIL_PIN);
    delay(2);
  }
  return (int)(sum / ADC_SAMPLES);
}

int rawToPercent(int raw) {
  int pct = map(raw, SOIL_DRY, SOIL_WET, 0, 100);
  return constrain(pct, 0, 100);
}

void setup() {
  Serial.begin(115200);

  // Set OFF level before enabling the output so the pump never pulses at boot
  digitalWrite(RELAY_PIN, RELAY_ACTIVE_LOW ? HIGH : LOW);
  pinMode(RELAY_PIN, OUTPUT);

  analogSetPinAttenuation(SOIL_PIN, ADC_11db);
  analogReadResolution(12);

  dht.begin();

  Serial.println(SIMULATION_MODE ? "Smart plant watering started (SIMULATION)"
                                 : "Smart plant watering started");
  Serial.println("Moisture% | Raw | Temp C | Hum % | Pump");
}

void loop() {
  unsigned long now = millis();

  // Safety cutoff
  if (pumpOn && (now - pumpStartMs >= MAX_PUMP_RUN_MS)) {
    setPump(false);
    Serial.println("!! Max pump run time reached - pump stopped");
  }

  if (now - lastReadMs < SENSOR_PERIOD_MS) return;
  lastReadMs = now;

  int raw, moisture;
  if (SIMULATION_MODE) {
    simMoisture += pumpOn ? SIM_WATER_RATE : -SIM_DRAIN_RATE;
    simMoisture = constrain(simMoisture, 0.0, 100.0);
    moisture = (int)simMoisture;
    raw = SOIL_DRY + (int)((SOIL_WET - SOIL_DRY) * simMoisture / 100.0);
  } else {
    raw = readSoilRaw();
    moisture = rawToPercent(raw);
  }

  float t = dht.readTemperature();
  float h = dht.readHumidity();

  // Pump control with hysteresis
  if (!pumpOn) {
    bool rested = !everRan || (now - pumpStopMs >= MIN_REST_MS);
    if (moisture < MOISTURE_ON_BELOW && rested) {
      setPump(true);
      Serial.println(">> Soil dry: pump ON");
    }
  } else if (moisture > MOISTURE_OFF_ABOVE) {
    setPump(false);
    Serial.println(">> Soil moist: pump OFF");
  }

  Serial.print(moisture); Serial.print("%  | ");
  Serial.print(raw);      Serial.print(" | ");
  if (isnan(t) || isnan(h)) {
    Serial.print("DHT error");
  } else {
    Serial.print(t, 1);   Serial.print(" | ");
    Serial.print(h, 1);
  }
  Serial.print(" | ");
  Serial.println(pumpOn ? "ON" : "OFF");
}
