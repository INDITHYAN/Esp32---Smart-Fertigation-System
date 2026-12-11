# 🌱 Smart Fertigation & Irrigation System with AI (ESP32 + IoT)

**Team:** The Core | **Event:** Hack The Hardware

## 🚀 Overview
This project is an upgraded, closed-loop **Smart Fertigation & Irrigation System** built on the **ESP32**. Evolving from basic soil-moisture watering, it now automatically balances **water, NPK nutrients, and pH levels** in real time based on crop-specific profiles, live weather data, and **Gemini 2.5 Flash AI** agronomic advice via **Blynk IoT**.

## 🔥 Features
- **Crop-Aware Profiles (NVS Stored):** One-tap presets for **Rice Paddy, Tomato, Maize, Wheat, and Cotton** with automatic moisture, EC (`mS/cm`), and pH targets.
- **Daylight-Aware Smart Irrigation:** Triggers watering only during daytime (`LDR > 800`) when soil moisture drops below the active crop's threshold.
- **Closed-Loop EC & pH Dosing:** Pulse-and-wait peristaltic dosing (`1.5 s` pulse + mixing cooldown) with 15-sample median noise filtering and Open-Meteo temperature compensation.
- **Multi-Layer Safety Interlocks:** Blocks chemical dosing unless the main water pump is flowing, with hard safety lockouts (`EC >= 3.50 mS/cm` or `pH <= 4.50`) and piezo buzzer alerts.
- **Local Field Control & Telemetry:** Live 4-row **20×4 I2C LCD** display and physical pushbuttons for offline crop switching and AI queries.
- **Blynk IoT + Gemini 2.5 Flash Advisor:** Tracks daily water (`L`), NPK (`mL`), and pH buffer (`mL`) on mobile while generating plain-language farming advice.

## 🧠 Working
1. **Sense:** Reads Soil Moisture (`GPIO 34`), Daylight LDR (`GPIO 35`), EC/TDS (`GPIO 32`), and pH (`GPIO 33`) using ADC1 channels and 15-sample median filtering.
2. **Decide:** Compares live sensor readings against the active crop profile saved in ESP32 flash memory (`Preferences`).
3. **Deliver:**
   - If `Daylight == True` AND `Soil Moisture < Threshold` ➡️ **Main Water Pump (`GPIO 26`) turns ON**.
   - While water is flowing, if `EC < Target` or `pH > Target` ➡️ **NPK (`GPIO 18`) and pH-Down (`GPIO 19`) peristaltic pumps** inject micro-doses in timed pulses.
4. **Protect & Advise:** Enforces chemical safety lockouts, logs usage to **Blynk (`V0–V17`)**, and queries **Gemini 2.5 Flash** for instant field recommendations.

## 🛠️ Components Used
- **Controller:** ESP32 DevKit V1 / DevKitC
- **Sensors:** Capacitive Soil Moisture Sensor, LDR Module, Analog EC/TDS Probe, Analog pH Sensor
- **Actuators & Drivers:** 3-Channel Relay Module, 12V Main Water Pump, 2× Peristaltic Dosing Pumps (NPK & pH-Down)
- **Local UI & Alerts:** 20×4 I2C LCD Display, Active Piezo Buzzer, Red/Green Status LEDs, 2× Tactile Pushbuttons
- **Cloud, APIs & Simulation:** Blynk IoT Platform, Gemini 2.5 Flash API, Open-Meteo Weather API, Wokwi Simulator

## 📌 Hardware Pinout (ESP32 ADC1 Safe)
| Component | ESP32 Pin | Function |
| :--- | :---: | :--- |
| Soil Moisture Sensor | `GPIO 34` | Analog input (`0–100%`) |
| LDR Daylight Sensor | `GPIO 35` | Day/Night detection (`ADC > 800`) |
| EC / TDS Probe | `GPIO 32` | Nutrient concentration (`mS/cm`) |
| pH Sensor | `GPIO 33` | Solution acidity (`0–14 pH`) |
| Main Water Pump Relay | `GPIO 26` | Primary irrigation & flow interlock |
| NPK Nutrient Pump Relay | `GPIO 18` | Fertilizer concentrate dosing |
| pH-Down Pump Relay | `GPIO 19` | Acid buffer dosing |
| Active / Standby LEDs | `GPIO 25 / 27` | System & pump status indicators |
| Piezo Buzzer | `GPIO 15` | Dosing pulse & safety lockout alert |
| Next Crop / Ask AI Buttons | `GPIO 13 / 14` | Hardware control buttons |
| 20×4 I2C LCD | `GPIO 21 / 22` | Local telemetry (`SDA / SCL`) |

## 💡 Applications
- Precision drip fertigation for field crops (Rice, Maize, Wheat, Cotton)
- Commercial polyhouse & greenhouse hydroponic/fertigation control
- Automated water and fertilizer conservation systems

## 👨‍💻 Team Contributions (Team: The Core)
- **Indithyan A (Team Leader):** System architecture, closed-loop EC/pH control firmware, and Gemini AI + Open-Meteo integration
- **Jeffrin Jeyapal J:** Hardware circuit design, relay/pump interfacing, and Wokwi simulation modeling
- **Vivian Jerald H:** Blynk IoT dashboard configuration (`V0–V17`), sensor calibration, and telemetry testing
- **Kishore:** Agronomic crop profile research, field scenario validation, and documentation

## 🔮 Future Improvements
- Multi-zone expansion using motorized solenoid valves
- Solar-powered battery management for off-grid farms
- Regional language voice/text alerts for smallholder farmers
