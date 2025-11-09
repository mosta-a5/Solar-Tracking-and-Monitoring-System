
# Solar Tracking and Monitoring System

This Arduino-based project tracks the sun using light sensors and compares the performance of a tracked solar panel versus a static panel. It logs current and voltage readings to an SD card for analysis.

## 🌞 Features
- Dual LDR-based solar tracking system
- Real-time measurement of current and voltage from two solar panels
- Data logging to SD card with timestamps
- Operates between 5 AM and 9 PM
- Daily log file reset at 4 AM
- Uses RTC DS3231 for accurate timekeeping

## 🛠️ Hardware Components
- Arduino board
- 2 LDR sensors (East and West)
- 2 solar panels (tracked and static)
- 2 ACS712 current sensors
- Voltage divider circuits
- RTC DS3231 module
- SD card module
- Relays for panel control

## 📊 Measurement Details
- **Tracked Panel**: Moves based on light intensity difference
- **Static Panel**: Fixed position for comparison
- **Measurements**: Short-circuit current (Isc) and open-circuit voltage (Voc)
- **Logging Interval**: Every 5 minutes



## 🙌 Credits

This project was created by Mostafa Alakhreety. If you use or modify this project, please credit the original author.
