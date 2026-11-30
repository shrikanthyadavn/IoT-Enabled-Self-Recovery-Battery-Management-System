# IoT-Enabled-Self-Recovery-Battery-Management-System
An IoT-based Battery Management System designed to monitor and protect a lithium-ion battery. The system uses ESP32 to monitor battery voltage, current, and temperature in real time. It provides MOSFET-based load control, remote monitoring through Firebase, and machine learning-based battery health prediction.

## Features
- Real-time battery voltage and current monitoring.
- Temperature monitoring using DS18B20.
- MOSFET-based load control and protection.
- PWM-based soft-start and recovery mechanism.
- Real-time data monitoring using Firebase.
- Machine learning-based battery health prediction.

## Components Used
- ESP32 (ESP32-WROOM-32)
- INA219 Current and Voltage Sensor
- DS18B20 Temperature Sensor
- P55NF06 MOSFET
- LM2596 Buck Converter
- 18650 Lithium-Ion Battery
- 16x2 I2C LCD Display

## Software & Technologies
- Arduino IDE
- Embedded C / C++
- Firebase Realtime Database
- Python
- Google Colab
- Machine Learning (Random Forest)

## Working Principle
The ESP32 acts as the main controller and continuously collects battery parameters through the INA219 and DS18B20 sensors.

Based on the measured values, the controller checks whether the battery is operating within predefined safety limits. If an unsafe condition is detected, the MOSFET is controlled to disconnect or regulate the load.

A PWM-based soft-start mechanism gradually restores the load after normal operating conditions are detected.

The collected battery data is also uploaded to Firebase for remote monitoring. Additionally, a Random Forest model analyzes battery parameters to classify the battery condition as healthy or faulty.

## Applications
- Lithium-ion battery monitoring
- Battery protection systems
- Electric vehicle battery management
- IoT-based energy monitoring

## Project Objective
To develop a smart battery monitoring and protection system that combines embedded control, IoT connectivity, and machine learning for improved battery safety and monitoring.
