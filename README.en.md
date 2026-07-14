# A19 TCP/IP Communication Library

A cross-platform C library for communicating with A19 devices over TCP/IP.

## Features

- **Cross-platform support**: Windows and Linux/Unix compatibility
- **Multi-device management**: Handle multiple devices simultaneously
- **Real-time data acquisition**: Stream ADC data with configurable sample rates (250 Hz - 250 kHz)
- **Dual-channel DAC support**: Digital-to-analog conversion capabilities
- **Configuration management**: Set and get device parameters programmatically
- **Thread-safe architecture**: Built with mutexes and condition variables
- **TCP/IP communication**: Connect to devices over network interfaces

## Supported Hardware

A19 series data acquisition systems with:
- Up to 2 ADC channels with programmable gains (1x, 10x, 100x)
- 1 DAC channel
- Configurable sample rates:
  - ADC: 250 Hz, 500 Hz, 2.5 kHz, 5 kHz, 25 kHz, 50 kHz, 250 kHz
  - DAC: 100 kHz, 200 kHz, 500 kHz
- ICP (Integrated Circuit Piezoelectric) sensor support
- Digital I/O functionality

## Project Structure

```bash
a19tcp/
├── include/
│ └── a19tcp.h # Public API header
├── src/
│ └── a19tcp.c # Library implementation
├── example/
│ └── example_a19tcp.c # Usage example
├── CMakeLists.txt # Build configuration
└── README.md
```

## Requirements

- **CMake** (version 3.10 or higher)
- **C compiler** with C99 support
- **Platform libraries**:
  - Windows: Winsock2 (`ws2_32`)
  - Linux/Unix: pthreads

## Building

### Using CMake (Recommended)

```bash
# Create build directory
mkdir build
cd build

# Configure project
cmake ..

# Build library and example
cmake --build .
```

## API Overview

### Core Functions

```c
// Server management
a19_server_create(struct a19_server** server_ptr);
a19_server_free(struct a19_server** server_ptr);

// Device management
a19_server_add_device(struct a19_server* server, const char* ip);
a19_server_remove_device(struct a19_server* server, const char* ip);

// Device operations
a19_device_get_info(struct a19_server* server, uint32_t number, struct a19_info* info);
a19_device_get_state(struct a19_server* server, uint32_t number, struct a19_state* state);
a19_device_get_config(struct a19_server* server, uint32_t number, struct a19_config* config);
a19_device_set_config(struct a19_server* server, uint32_t number, struct a19_config* config);
a19_device_start(struct a19_server* server, uint32_t number, uint32_t dac);
a19_device_stop(struct a19_server* server, uint32_t number);

// Data acquisition
a19_channel_get_data(struct a19_server* server, uint32_t number, uint32_t channel,
                        uint32_t pointer, float* data, uint32_t size);

// Signal generation
a19_channel_put_data(struct a19_server* server, uint32_t number, uint32_t channel,
                        uint32_t pointer, float* data, uint32_t size);
```

### Data Structures

```c
struct a19_config {
    uint32_t sample_rate_adc;    // ADC sample rate in Hz
    uint16_t rate;
    uint32_t sample_rate_dac;    // DAC sample rate in Hz
    uint16_t rate_dac;
    uint32_t mask_channel_adc;   // Bitmask of enabled ADC channels
    uint32_t mask_icp;           // Bitmask of ICP-enabled channels
    uint32_t gain[2];            // Gain settings for each channel (1, 10, or 100)
};

struct a19_info {
    char ip[16];                 // Device IP address
    char name[16];               // Device name
    uint32_t serial;             // Serial number
    char version[32];            // Firmware version
};

struct a19_state {
    uint16_t is_connected;       // Connection status
    uint64_t reconnect;          // Reconnect count
    uint32_t pointer_adc;        // Current ADC buffer position
    uint32_t buffer_size_adc;    // Total ADC buffer size
    uint32_t pointer_dac;        // Current DAC buffer position
    uint32_t buffer_size_dac;    // Total DAC buffer size
};
```

## Usage Example

```c
#include "a19tcp.h"
#include <stdio.h>

int main() {
    struct a19_server* server = NULL;
    
    // Initialize server
    if (a19_server_create(&server) != 0) {
        fprintf(stderr, "Failed to create server\n");
        return -1;
    }
    
    // Add device
    if (a19_server_add_device(server, "192.168.1.100") != 0) {
        fprintf(stderr, "Failed to add device\n");
        a19_server_free(&server);
        return -1;
    }
    
    // Configure device
    struct a19_config config = {
        .sample_rate_adc = 250000,
        .sample_rate_dac = 0,
        .mask_channel_adc = 0x03,  // Enable channels 1, 2
        .mask_icp = 0x02,          // Enable ICP on channel 1
        .gain = {1, 100}
    };
    
    if (a19_device_set_config(server, 0, &config) != 0) {
        fprintf(stderr, "Configuration failed\n");
    }
    
    // Start acquisition
    if (a19_device_start(server, 0, 0) != 0) {
        fprintf(stderr, "Failed to start acquisition\n");
    }
    
    // Read data
    float data[1000];
    if (a19_channel_get_data(server, 0, 0, 0, data, 1000) == 0) {
        printf("Successfully read 1000 samples from channel 0\n");
    }
    
    // Clean up
    a19_device_stop(server, 0);
    a19_server_free(&server);
    
    return 0;
}
```

## Error Handling

All functions return 0 on success and negative values on error:

## Network Protocol

The library communicates with devices using three TCP ports:

- **Command port**: 1808 - Device configuration and control
- **ADC data port**: 1809 - Analog-to-digital converter data stream
- **DAC data port**: 1810 - Digital-to-analog converter data stream

## Platform Support

### Windows

- Requires Winsock2 library (ws2_32.lib)
- Visual Studio project files can be generated with CMake

### Linux/Unix

- Requires pthreads library
- Standard socket programming interface

## License

This project is licensed under the MIT License. See the COPYING file for details.
