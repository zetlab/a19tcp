# A19 TCP/IP Python Interface Documentation

## Overview

This documentation covers two Python files that provide an interface to work with A19 devices via TCP/IP:

- ```a19tcp.py``` - The main wrapper library for the A19 TCP library
- ```a19_main.py``` - An example application demonstrating usage of the library

## File: a19tcp.py

### Purpose

This file provides a Python wrapper for the A19 TCP library, allowing Python applications to communicate with A19 devices over TCP/IP.

### Key Components

#### Data Structures

- ```a19_config```: Device configuration structure
  - ```sample_rate_adc```: ADC sample rate
  - ```rate```:
  - ```sample_rate_dac```: DAC sample rate
  - ```rate_dac```
  - ```mask_channel_adc```: ADC channel mask
  - ```mask_icp```: ICP mask
  - ```gain```: Gain values for channels
- ```a19_info```: Device information structure
  - ```ip```: Device IP address
  - ```name```: Device name
  - ```serial```: Serial number
  - ```version```: Firmware version
- ```a19_state```: Device state structure
  - ```is_connected```: Connection status
  - ```reconnect```: Reconnect count
  - ```pointer_adc```: ADC buffer pointer
  - ```buffer_size_adc```: ADC buffer size
  - ```pointer_dac```: DAC buffer pointer
  - ```buffer_size_dac```: DAC buffer size

  #### Main Class: a19tcp

  #### Initialization

```python
def __init__(self, library_path=None)
```

Automatically detects the appropriate library file (.dll on Windows, .so on Linux) and loads it.

#### Key Methods

- ```init()```: Initialize the A19 server
- ```cleanup()```: Clean up the server resources
- ```add_device(ip_address)```: Add a device to the server
- ```get_device_state(device_number)```: Get device state
- ```get_device_info(device_number)```: Get device information
- ```get_device_config(device_number)```: Get device configuration
- ```set_device_config(device_number, config)```: Set device configuration
- ```start_device(device_number, dac)```: Start data acquisition
- ```stop_device(device_number)```: Stop data acquisition
- ```get_channel_data(device_number, channel, pointer, data, size)```: Get data from a specific ADC channel
- ```put_channel_data(device_number, channel, pointer, data, size)```: Put data to a specific DAC channel

## File: a19_main.py

### Purpose

This file provides a complete example of how to use the a19tcp library to communicate with a A19 device.

### Key Features

1. **Signal Handling**: Proper handling of SIGINT (Ctrl+C) for graceful shutdown
2. **Device Discovery**: Automatically detects when devices connect/disconnect
3. **Configuration Management**: Sets up device parameters including sample rates and gains
4. **Data Acquisition**: Continuously reads data from specified channels
5. **Data Processing**: Calculates mean values from acquired data

### Main Workflow

1. Initialize the A19 server
2. Add a device by IP address
3. Monitor device connection status
4. Configure device parameters when connected
5. Start data acquisition
6. Continuously read and process data
7. Handle graceful shutdown on interrupt

### Configuration Parameters

- ```sample_rate_adc = 250000```: ADC sample rate (250 kHz)
- ```mask_channel_adc = 0x03```: ADC channel mask
- ```mask_icp = 0x02```: ICP mask
- ```channel = 0```: Channel to monitor
- ```gain = [1, 100]```: Gain values for each channel

## Usage Example

```python
# Initialize the library
a19 = a19tcp()

# Initialize server
if not a19.init():
    print("Failed to initialize server")
    exit(-1)

# Add device
if not a19.add_device("192.168.1.100"):
    print("Failed to add device")
    exit(-2)

# Get device info
info = a19.get_device_info(0)
print(f"Device: {info['name']}, Serial: {info['serial']}")

# Configure device
config = a19.get_device_config(0)
config['sample_rate_adc'] = 250000
config['mask_channel_adc'] = 0x03
a19.set_device_config(0, config)

# Start acquisition
a19.start_device(0, 0)

# Clean up
a19.cleanup()
```

## Error Handling

The library provides proper error handling through return values:

- True/False for boolean operations
- None for failed information retrieval
- Exception raising for critical errors

## Platform Support

- **Windows**: Uses a19tcp.dll
- **Linux**: Uses liba19tcp.so

The library automatically detects the platform and attempts to find the appropriate library file in common locations.

## Dependencies

- Python 3.x
- ctypes library (standard library)
- A19 TCP library (a19tcp.dll or liba19tcp.so)

This interface provides a comprehensive Python solution for working with A19 devices over TCP/IP, making it easier to integrate these devices into Python-based data acquisition and processing systems.
