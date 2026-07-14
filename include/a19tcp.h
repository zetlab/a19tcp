#ifndef A19_TCP_H
#define A19_TCP_H

#if defined(_WIN32)
#include <windows.h>
#endif

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#if defined(_WIN32)
#define A19_TCP_API int WINAPI
#else
#define A19_TCP_API int
#endif

struct a19_server;

struct a19_config {
	uint32_t sample_rate_adc;
	uint16_t rate;
	uint32_t sample_rate_dac;
	uint16_t rate_dac;
	uint32_t mask_channel_adc;
	uint32_t mask_icp;
	uint32_t gain[2];
	uint16_t gain_code[2];
};

struct a19_info {
	char ip[16];
	char name[16];
	uint32_t serial;
	char version[32];
};

struct a19_state {
	uint16_t is_connected;
	uint64_t reconnect;
	uint32_t pointer_adc;
	uint32_t buffer_size_adc;
	uint32_t pointer_dac;
	uint32_t buffer_size_dac;
};

A19_TCP_API a19_server_create(struct a19_server** server_ptr);

A19_TCP_API a19_server_free(struct a19_server** server_ptr);

A19_TCP_API a19_server_add_device(struct a19_server* server, const char* ip);

A19_TCP_API a19_server_remove_device(struct a19_server* server, const char* ip);

A19_TCP_API a19_device_get_info(struct a19_server* server, uint32_t number, struct a19_info* info);

A19_TCP_API a19_device_get_state(struct a19_server* server, uint32_t number, struct a19_state* state);

A19_TCP_API a19_device_get_config(struct a19_server* server, uint32_t number, struct a19_config* config);

A19_TCP_API a19_device_set_config(struct a19_server* server, uint32_t number, const struct a19_config* config);

A19_TCP_API a19_device_start(struct a19_server* server, uint32_t number, uint32_t dac);

A19_TCP_API a19_device_stop(struct a19_server* server, uint32_t number);

A19_TCP_API a19_channel_get_data(
	struct a19_server* server, uint32_t number, uint32_t channel, uint32_t pointer, float* data, uint32_t size);

A19_TCP_API a19_channel_put_data(
	struct a19_server* server, uint32_t number, uint32_t channel, uint32_t pointer, float* data, uint32_t size);

#ifdef __cplusplus
}
#endif

#endif // A19_TCP_H
