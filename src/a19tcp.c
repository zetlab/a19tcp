#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define A19_TCP_WINDOWS
#include <winsock2.h>
#include <ws2tcpip.h>
#define socket_t SOCKET
#define close_socket(s) closesocket(s)
typedef HANDLE thread_t;
typedef CRITICAL_SECTION mutex_t;
typedef CONDITION_VARIABLE cond_t;
#define THREAD_RETURN DWORD WINAPI
#else
#include <arpa/inet.h>
#include <netinet/tcp.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <pthread.h>
#include <time.h>
#include <unistd.h>
#define socket_t int
#define INVALID_SOCKET (-1)
#define SOCKET_ERROR (-1)
#define close_socket(s) close(s)
typedef pthread_t thread_t;
typedef pthread_mutex_t mutex_t;
typedef pthread_cond_t cond_t;
#define THREAD_RETURN void*
#endif

#include "a19tcp.h"

#define MAX_IP_LENGTH 16

#define A19_CMD_PORT 1808
#define A19_ADC_PORT 1809
#define A19_DAC_PORT 1810

#define A19_CMD_GET_INFO 0x0000
#define A19_CMD_PUT_INFO 0x0012
#define A19_CMD_READ_CORRECTION 0x0013

#define A19_PACKET_SIZE 1024
#define A19_MAX_FLUSH_SIZE 2048

#define A19_MAX_SAMPLE_RATE_ADC 250000
#define A19_MAX_CHANNELS_ADC 2
#define A19_MAX_GAINS_ADC 3
#define A19_MAX_SAMPLE_SIZE_ADC sizeof(int16_t)
#define A19_MAX_ADC_BUFFER_SIZE (A19_MAX_SAMPLE_RATE_ADC * A19_MAX_CHANNELS_ADC * A19_MAX_SAMPLE_SIZE_ADC) * 2
#define A19_ADC_GR_BUFFER_SIZE (1 * 2 * sizeof(int16_t))
#define A19_ADC_BUFFER_SIZE (A19_MAX_ADC_BUFFER_SIZE / A19_ADC_GR_BUFFER_SIZE + 1) * A19_ADC_GR_BUFFER_SIZE

#define A19_MAX_SAMPLE_RATE_DAC 500000
#define A19_MAX_CHANNELS_DAC 1
#define A19_MAX_ATTEN_DAC 3
#define A19_MAX_SAMPLE_SIZE_DAC sizeof(int16_t)
#define A19_MAX_DAC_BUFFER_SIZE (A19_MAX_SAMPLE_RATE_DAC * A19_MAX_CHANNELS_DAC* A19_MAX_SAMPLE_SIZE_DAC)
#define A19_DAC_BUFFER_SIZE A19_MAX_DAC_BUFFER_SIZE * 4

enum a19_command {
	a19_set_config = 0,
	a19_start,
	a19_stop,
};

enum a19_command_state {
	a19_command_idle = 0,
	a19_command_requested,
	a19_command_processing,
	a19_command_completed,
};

struct a19_device_info {
	uint16_t command;				//0x000: код команды
	uint8_t reserve_1[2];
	int16_t start_adc;				//0x004: управление АЦП (1, 0, 1)
	int16_t start_dac;				//0x006: управление ЦАП (1, 0, 1)
	uint8_t reserve_2[6];
	uint16_t quantity_channel_adc;	//0x00e: общее количество каналов АЦП (2)
	uint16_t quantity_channel_dac;	//0x010: общее количество каналов ЦАП (1)
	uint8_t type_data_adc;			//0x012: тип данных АЦП (0 — int16_t)
	uint8_t type_data_dac;			//0x013: тип данных ЦАП (0 — int16_t)
	uint32_t mask_channel_adc;		//0x014: маска активных каналов АЦП (0x00..0x03)
	uint32_t mask_channel_dac;		//0x018: маска активных каналов ЦАП (0x00..0x01)
	uint32_t mask_icp;				//0x01c: маска ICP каналов АЦП (0x00..0x03)
	uint8_t reserve_3[4];
	uint16_t work_channel_adc;		//0x024: количество активных каналов АЦП (1..2)
	uint16_t work_channel_dac;		//0x026: количество активных каналов ЦАП (0..1)
	uint16_t amplify_code[8];		//0x028: коды коэффициентов усиления каналов АЦП (0: КУ1, 1: КУ10, 2: КУ100)
	uint8_t reserve_4[112];
	uint16_t atten[4];				//0x0a8: коды аттенюатора ЦАП (0x00..0xFFFF)
	uint8_t reserve_5[12];
	uint16_t rate;					//0x0bd: режим работы АЦП (4: 250 кГц, 20: 50 кГц, 40: 25 кГц, 200: 5 кГц, 400: 2.5 кГц, 2000: 500 Гц, 4000: 250 Гц)
	uint16_t rate_dac;				//0x0be: режим работы ЦАП (2: 500 кГц, 5: 200 кГц, 10: 100 кГц)
	uint16_t size_packet_adc;		//0x0c0: размер пакета данных АЦП в словах
	uint16_t size_packet_dac;		//0x0c2: размер пакета данных ЦАП в словах
	uint8_t reserve_6[20];
	uint32_t digital_input;			//0x0d8: маска состояния входов цифрового порта
	uint32_t digital_output;		//0x0dc: маска состояния выходов цифрового порта
	uint8_t reserve_7[12];
	char version_dsp[32];			//0x0ec: строка с версией устройства
	char device_name[16];			//0x10c: строка с названием устройства
	uint8_t reserve_8[16];
	uint32_t serial;				//0x12c: серийный номер устройства
	uint8_t reserve_9[12];
	uint32_t digital_output_enable;	//0x13c: маска разрешения выхода цифрового порта
	float resolution_adc_def;		//0x140: номинальный вес младшего разряда АЦП
	uint8_t reserve_10[4];
	float resolution_dac_def;		//0x148: номинальный вес младшего разряда ЦАП
	uint8_t reserve_11[4];
	float resolution_adc[16];		//0x150: откалиброванный вес младшего разряда АЦП
	uint8_t reserve_12[64];
	float resolution_dac[4];		//0x1d0: откалиброванный вес младшего разряда ЦАП
	uint8_t reserve_13[32];
};

struct a19_correction_info {
	float amplify[A19_MAX_CHANNELS_ADC][A19_MAX_GAINS_ADC];
	float offset_adc[A19_MAX_CHANNELS_ADC][A19_MAX_GAINS_ADC];
	float reduction[A19_MAX_CHANNELS_DAC][A19_MAX_ATTEN_DAC];
	float offset_dac[A19_MAX_CHANNELS_DAC][A19_MAX_ATTEN_DAC];
};

struct a19_command_info {
	uint16_t command;
	uint16_t error;
	uint32_t size;
	union {
		uint16_t u16[(1024 - 8) / 2];
		uint8_t u8[1024 - 8];
	} data;
};

union a19_packet {
	uint8_t raw[A19_PACKET_SIZE];
	struct a19_device_info info;
	struct a19_command_info cmd;
};

struct a19_command_data {
	union a19_packet data;
	enum a19_command command;
	enum a19_command_state state;
	int result;
	mutex_t mutex;
	cond_t cond;
};

struct a19_adc_data {
	uint8_t buffer[A19_ADC_BUFFER_SIZE];
	uint32_t pointer;
	uint32_t channel_mask;
	uint16_t work_channel;
	uint16_t channel_quantity;
	uint16_t sample_size;
	uint16_t amplify_code[A19_MAX_CHANNELS_ADC];

	float resolution[A19_MAX_CHANNELS_ADC][A19_MAX_GAINS_ADC];

	mutex_t mutex;
};

struct a19_dac_data {
	uint8_t buffer[A19_DAC_BUFFER_SIZE];
	uint32_t pointer;
	uint32_t channel_mask;
	uint16_t channel_quantity;
	uint16_t sample_size;

	float resolution[A19_MAX_CHANNELS_DAC];

	mutex_t mutex;
};

struct a19_adc_dac_data {
	uint32_t sample_rate_adc;
	uint16_t sample_size_adc;
	uint16_t work_channel_adc;
	uint64_t adc_count;
	uint32_t sample_rate_dac;
	uint16_t work_channel_dac;
	uint16_t sample_size_dac;
	uint64_t dac_count;
};

struct a19_device {
	char ip[MAX_IP_LENGTH];
	socket_t cmd_socket;
	socket_t adc_socket;
	socket_t dac_socket;
	socket_t wakeup_socket[2];

	thread_t work_thread;
	uint16_t running;

	uint16_t is_connected;
	uint64_t reconnect;
	uint32_t timestamp;
	struct a19_device_info device_info;
	struct a19_adc_dac_data adc_dac_data;

	struct a19_state state;
	mutex_t state_mutex;

	struct a19_info info;
	mutex_t info_mutex;

	struct a19_config config;
	mutex_t config_mutex;

	struct a19_command_data command;

	struct a19_adc_data adc_data;
	struct a19_dac_data dac_data;

	struct a19_correction_info correction;

	struct a19_device* next;
};

struct a19_server {
	struct a19_device* devices;
	size_t device_count;
	mutex_t devices_mutex;
};

static int mutex_init(mutex_t* mutex) {
#if defined(A19_TCP_WINDOWS)
	InitializeCriticalSection(mutex);
#else
	if (pthread_mutex_init(mutex, NULL) != 0)
		return -1;
#endif
	return 0;
}

static void mutex_destroy(mutex_t* mutex) {
#if defined(A19_TCP_WINDOWS)
	DeleteCriticalSection(mutex);
#else
	pthread_mutex_destroy(mutex);
#endif
}

static void mutex_lock(mutex_t* mutex) {
#if defined(A19_TCP_WINDOWS)
	EnterCriticalSection(mutex);
#else
	pthread_mutex_lock(mutex);
#endif
}

static void mutex_unlock(mutex_t* mutex) {
#if defined(A19_TCP_WINDOWS)
	LeaveCriticalSection(mutex);
#else
	pthread_mutex_unlock(mutex);
#endif
}

static int cond_init(cond_t* cond) {
#if defined(A19_TCP_WINDOWS)
	InitializeConditionVariable(cond);
#else
	if (pthread_cond_init(cond, NULL) != 0)
		return -1;
#endif
	return 0;
}

static void cond_destroy(cond_t* cond) {
#if !defined(A19_TCP_WINDOWS)
	pthread_cond_destroy(cond);
#endif
}

static void cond_wait(cond_t* cond, mutex_t* mutex) {
#if defined(A19_TCP_WINDOWS)
	SleepConditionVariableCS(cond, mutex, INFINITE);
#else
	pthread_cond_wait(cond, mutex);
#endif
}

static void cond_signal(cond_t* cond) {
#if defined(A19_TCP_WINDOWS)
	WakeConditionVariable(cond);
#else
	pthread_cond_signal(cond);
#endif
}

static int network_init(void) {
#if defined(A19_TCP_WINDOWS)
	WSADATA wsaData;
	if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0)
		return -1;
#endif
	return 0;
}

static void network_cleanup(void) {
#if defined(A19_TCP_WINDOWS)
	WSACleanup();
#endif
}

static uint32_t a19_get_timestamp(void) {
#if defined(A19_TCP_WINDOWS)
	return GetTickCount();
#else
	struct timespec ts;
	uint32_t ms;

	if (clock_gettime(CLOCK_MONOTONIC, &ts) == 0) {
		ms = (uint32_t)(ts.tv_sec * 1000);
		ms += (uint32_t)(ts.tv_nsec + 500000) / 1000000;
	}
	else
		ms = 0;

	return ms;
#endif
}

static uint32_t a19_get_sample_rate_adc(uint16_t rate) {
	return rate ? 1000000 / rate : 0;
}

static uint16_t a19_get_rate(uint32_t sample_rate_adc) {
	return sample_rate_adc ? 1000000 / sample_rate_adc : 0;
}

static uint32_t a19_get_sample_rate_dac(uint16_t rate_dac) {
	return rate_dac ? 1000000 / rate_dac : 0;
}

static uint16_t a19_get_rate_dac(uint32_t sample_rate_dac) {
	return sample_rate_dac ? 1000000 / sample_rate_dac : 0;
}

static uint32_t a19_get_gain(uint16_t amplify_code) {
	switch (amplify_code) {
	case 0:
		return 1;
	case 1:
		return 10;
	case 2:
		return 100;
	default:
		break;
	}

	return 0;
}

static uint32_t a19_get_amplify_code(uint32_t gain) {
	switch (gain) {
	case 1:
		return 0;
	case 10:
		return 1;
	case 100:
		return 2;
	default:
		break;
	}

	return 0;
}

static void a19_set_size_packet_adc(struct a19_device_info* info) {
	uint16_t work_channel_adc = 0;
	for (uint16_t i = 0; i < info->quantity_channel_adc; ++i) {
		uint16_t j = 1 << i;
		if (info->mask_channel_adc & j)
			++work_channel_adc;
	}
	uint32_t sample_size = (uint32_t)(info->type_data_adc == 0 ? sizeof(int16_t) : sizeof(int32_t));
	uint32_t max_bytes_count = A19_PACKET_SIZE - sizeof(uint64_t);
	uint32_t max_samples_count = max_bytes_count / sample_size;
	uint32_t max_frames_count = max_samples_count / work_channel_adc;
	uint32_t sample_rate_adc = a19_get_sample_rate_adc(info->rate);
	for (;;) {
		uint32_t count = sample_rate_adc / max_frames_count;
		if (count >= 10 || max_frames_count == 0)
			break;
		max_frames_count /= 2;
	}
	if (max_frames_count == 0)
		max_frames_count = 1;

	uint32_t size_packet_adc = max_frames_count * work_channel_adc * sample_size / 2;
	info->size_packet_adc = size_packet_adc;
}

static void a19_set_size_packet_dac(struct a19_device_info* info) {
	uint16_t work_channel_dac = 0;
	for (uint16_t i = 0; i < info->quantity_channel_dac; ++i) {
		uint16_t j = 1 << i;
		if (info->mask_channel_dac & j)
			++work_channel_dac;
	}
	if (work_channel_dac == 0)
		return;

	uint32_t sample_size = (uint32_t)(info->type_data_dac == 0 ? sizeof(int16_t) : sizeof(int32_t));
	uint32_t max_bytes_count = A19_PACKET_SIZE - sizeof(uint64_t);
	uint32_t max_samples_count = max_bytes_count / sample_size;
	uint32_t max_frames_count = max_samples_count / work_channel_dac;
	uint32_t sample_rate_dac = a19_get_sample_rate_dac(info->rate_dac);
	for (;;) {
		uint32_t count = sample_rate_dac / max_frames_count;
		if (count >= 10 || max_frames_count == 0)
			break;
		max_frames_count /= 2;
	}
	if (max_frames_count == 0)
		max_frames_count = 1;

	uint32_t size_packet_dac = max_frames_count * work_channel_dac * sample_size / 2;
	info->size_packet_dac = size_packet_dac;
}

static struct a19_device* a19_get_device(struct a19_server* server, uint32_t number) {
	if (server && server->device_count > number) {
		struct a19_device* device = server->devices;
		while (device != NULL) {
			if (number == 0)
				return device;

			--number;
			device = device->next;
		}
	}

	return NULL;
}

static socket_t a19_socket_connect(const char* ip, unsigned short port) {
	socket_t sock = socket(AF_INET, SOCK_STREAM, IPPROTO_IP);
	if (sock == INVALID_SOCKET)
		return INVALID_SOCKET;

	for (;;) {
		struct sockaddr_in addr;
		memset(&addr, 0, sizeof(addr));
		addr.sin_family = AF_INET;
		if (inet_pton(AF_INET, ip, &addr.sin_addr) <= 0)
			break;
		addr.sin_port = htons(port);

#if defined(A19_TCP_WINDOWS)
		u_long mode = 1;
		if (ioctlsocket(sock, FIONBIO, &mode) != 0)
#else
		int mode = 1;
		if (ioctl(sock, FIONBIO, &mode) < 0)
#endif
			break;

		int r = connect(sock, (struct sockaddr*)&addr, sizeof(addr));
		if (r == SOCKET_ERROR) {
#if defined(A19_TCP_WINDOWS)
			int r = WSAGetLastError();
			if (r != WSAEWOULDBLOCK && r != WSAEINPROGRESS)
#else
			if (errno != EINPROGRESS)
#endif
				break;
		}

		return sock;
	}

	close_socket(sock);

	return INVALID_SOCKET;
}

static int a19_socket_wait_connect(struct a19_device* device, socket_t* sock) {
	fd_set rfds;
	FD_ZERO(&rfds);
	FD_SET(device->wakeup_socket[1], &rfds);

	fd_set wfds;
	FD_ZERO(&wfds);
	FD_SET(*sock, &wfds);

	int nfds = (int)(*sock > device->wakeup_socket[1] ? *sock : device->wakeup_socket[1]);

	struct timeval tv;
	tv.tv_sec = 10;
	tv.tv_usec = 0;

	int r = select(nfds + 1, &rfds, &wfds, NULL, &tv);
	if (r != -1 && r != 0) {
		if (FD_ISSET(*sock, &wfds)) {
			int optval = 0;
			int optlen = sizeof(optval);
			r = getsockopt(*sock, SOL_SOCKET, SO_ERROR, (char*)&optval, &optlen);
			if (r == 0 && optval == 0) {
				optlen = sizeof(optval);
				optval = 1;
				(void)setsockopt(*sock, SOL_SOCKET, SO_KEEPALIVE, (const char*)&optval, optlen);

#if defined(TCP_KEEPALIVE)
				optval = 60;
				(void)setsockopt(*sock, IPPROTO_TCP, TCP_KEEPALIVE, (const char*)&optval, optlen);
#elif defined(TCP_KEEPIDLE)
				optval = 60;
				(void)setsockopt(*sock, IPPROTO_TCP, TCP_KEEPIDLE, (const char*)&optval, optlen);
#endif

#if defined(TCP_KEEPINTVL)
				optval = 1;
				(void)setsockopt(*sock, IPPROTO_TCP, TCP_KEEPINTVL, (const char*)&optval, optlen);
#endif

#if defined(TCP_KEEPCNT)
				optval = 10;
				(void)setsockopt(*sock, IPPROTO_TCP, TCP_KEEPCNT, (const char*)&optval, optlen);
#endif

				return 0;
			}
		}
		if (FD_ISSET(device->wakeup_socket[1], &rfds)) {
			char buf;
			recv(device->wakeup_socket[1], &buf, 1, 0);
		}
	}

	return -1;
}

static int a19_socket_handshake(struct a19_device* device, socket_t* sock) {
	uint32_t flush_size = 0;
	char flush_data[A19_MAX_FLUSH_SIZE + sizeof(flush_size)];
	int flush_data_ptr = 0;

	for (;;) {
		fd_set rfds;
		FD_ZERO(&rfds);
		FD_SET(device->wakeup_socket[1], &rfds);
		FD_SET(*sock, &rfds);

		int nfds = (int)(*sock > device->wakeup_socket[1] ? *sock : device->wakeup_socket[1]);

		struct timeval tv;
		tv.tv_sec = 10;
		tv.tv_usec = 0;

		int r = select(nfds + 1, &rfds, NULL, NULL, &tv);
		if (r == -1 || r == 0)
			break;

		if (FD_ISSET(device->wakeup_socket[1], &rfds)) {
			char buf;
			recv(device->wakeup_socket[1], &buf, 1, 0);
			break;
		}

		if (FD_ISSET(*sock, &rfds)) {
			int len = sizeof(flush_data) - flush_data_ptr;
			r = recv(*sock, flush_data + flush_data_ptr, len, 0);
			if (r <= 0)
				break;

			flush_data_ptr += r;
			if (flush_data_ptr >= sizeof(flush_size)) {
				flush_size = *(uint32_t*)(flush_data);
				if (flush_data_ptr - sizeof(flush_size) == flush_size)
					return 0;
			}
		}
	}

	return -1;
}

static int a19_socket_cmd_connect(struct a19_device* device) {
	for (;;) {
		device->cmd_socket = a19_socket_connect(device->ip, A19_CMD_PORT);
		if (INVALID_SOCKET == device->cmd_socket)
			break;

		if (a19_socket_wait_connect(device, &device->cmd_socket) != 0)
			break;

		if (a19_socket_handshake(device, &device->cmd_socket) != 0)
			break;

		return 0;
	}

	return -1;
}

static int a19_socket_adc_connect(struct a19_device* device) {
	for (;;) {
		device->adc_socket = a19_socket_connect(device->ip, A19_ADC_PORT);
		if (INVALID_SOCKET == device->adc_socket)
			break;

		if (a19_socket_wait_connect(device, &device->adc_socket) != 0)
			break;

		if (a19_socket_handshake(device, &device->adc_socket) != 0)
			break;

		return 0;
	}

	return -1;
}

static int a19_socket_dac_connect(struct a19_device* device) {
	for (;;) {
		device->dac_socket = a19_socket_connect(device->ip, A19_DAC_PORT);
		if (INVALID_SOCKET == device->dac_socket)
			break;

		if (a19_socket_wait_connect(device, &device->dac_socket) != 0)
			break;

		if (a19_socket_handshake(device, &device->dac_socket) != 0)
			break;

		return 0;
	}

	return -1;
}

static void a19_wakeup_socket_cleanup(struct a19_device* device) {
	if (device->wakeup_socket[0] != INVALID_SOCKET) {
		close_socket(device->wakeup_socket[0]);
		device->wakeup_socket[0] = INVALID_SOCKET;
	}
	if (device->wakeup_socket[1] != INVALID_SOCKET) {
		close_socket(device->wakeup_socket[1]);
		device->wakeup_socket[1] = INVALID_SOCKET;
	}
}

static int a19_wakeup_socket_init(struct a19_device* device) {
#if defined(A19_TCP_WINDOWS)
	socket_t listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
	if (listener == INVALID_SOCKET)
		return -1;

	for (;;) {
		int optval = 1;
		int optlen = sizeof(optval);
		(void)setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, (char*)&optval, optlen);

		struct sockaddr_in addr;
		memset(&addr, 0, sizeof(addr));
		addr.sin_family = AF_INET;
		addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
		addr.sin_port = 0;
		if (bind(listener, (struct sockaddr*)&addr, sizeof(addr)) == SOCKET_ERROR)
			break;

		memset(&addr, 0, sizeof(addr));
		socklen_t addrlen = sizeof(addr);
		if (getsockname(listener, (struct sockaddr*)&addr, &addrlen) == SOCKET_ERROR)
			break;

		addr.sin_family = AF_INET;
		addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
		if (listen(listener, 1) == SOCKET_ERROR)
			break;

		device->wakeup_socket[0] = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
		if (device->wakeup_socket[0] == INVALID_SOCKET)
			break;

		if (connect(device->wakeup_socket[0], (struct sockaddr*)&addr, sizeof(addr)) == SOCKET_ERROR)
			break;

		device->wakeup_socket[1] = accept(listener, NULL, NULL);
		if (device->wakeup_socket[1] == INVALID_SOCKET)
			break;

		closesocket(listener);

		return 0;
	}
	closesocket(listener);
#else
	if (socketpair(AF_LOCAL, SOCK_STREAM, 0, device->wakeup_socket) == 0)
		return 0;
#endif

	a19_wakeup_socket_cleanup(device);

	return -2;
}

static void a19_device_wakeup(struct a19_device* device) {
	char buf = 'x';
	send(device->wakeup_socket[0], &buf, sizeof(buf), 0);
}

static int a19_device_process_wakeup(struct a19_device* device) {
	for (;;) {
		fd_set rfds;
		FD_ZERO(&rfds);
		FD_SET(device->wakeup_socket[1], &rfds);

		struct timeval tv;
		tv.tv_sec = 0;
		tv.tv_usec = 0;

		int r = select((int)device->wakeup_socket[1] + 1, &rfds, NULL, NULL, &tv);
		if (r == -1)
			return -1;

		if (r == 0)
			return 0;

		if (FD_ISSET(device->wakeup_socket[1], &rfds)) {
			char buf;
			recv(device->wakeup_socket[1], &buf, 1, 0);
		}
	}

	return 0;
}

static void a19_device_close(struct a19_device* device) {
	a19_wakeup_socket_cleanup(device);
	if (device->cmd_socket != INVALID_SOCKET) {
		close_socket(device->cmd_socket);
		device->cmd_socket = INVALID_SOCKET;
	}
	if (device->adc_socket != INVALID_SOCKET) {
		close_socket(device->adc_socket);
		device->adc_socket = INVALID_SOCKET;
	}
	if (device->dac_socket != INVALID_SOCKET) {
		close_socket(device->dac_socket);
		device->dac_socket = INVALID_SOCKET;
	}

	device->is_connected = 0;
}

static void a19_device_destroy(struct a19_device* device) {
	device->running = 0;
	a19_device_wakeup(device);
#if defined(A19_TCP_WINDOWS)
	WaitForSingleObject(device->work_thread, INFINITE);
	CloseHandle(device->work_thread);
#else
	pthread_join(device->work_thread, NULL);
#endif
	a19_device_close(device);
	mutex_destroy(&device->state_mutex);
	mutex_destroy(&device->info_mutex);
	mutex_destroy(&device->config_mutex);
	mutex_destroy(&device->adc_data.mutex);
	mutex_destroy(&device->dac_data.mutex);
	mutex_destroy(&device->command.mutex);
	cond_destroy(&device->command.cond);

	free(device);
}

static int a19_device_wait_stop(struct a19_device* device, union a19_packet* packet) {
	int counter = 0;
	for (;;) {
		fd_set rfds;
		FD_ZERO(&rfds);
		FD_SET(device->wakeup_socket[1], &rfds);
		FD_SET(device->adc_socket, &rfds);

		int nfds = (int)(device->adc_socket > device->wakeup_socket[1] ? device->adc_socket : device->wakeup_socket[1]);

		struct timeval tv;
		tv.tv_sec = 2;
		tv.tv_usec = 0;

		int r = select(nfds + 1, &rfds, NULL, NULL, &tv);
		if (r == -1 || r == 0) {
			a19_device_close(device);
			break;
		}

		if (r > 0) {
			if (FD_ISSET(device->adc_socket, &rfds)) {
				r = recv(device->adc_socket, packet->raw, sizeof(*packet), 0);
				if (r <= 0) {
					a19_device_close(device);
					break;
				}
				if (r == sizeof(*packet)) {
					for (int i = 0; i < r; ++i) {
						if (packet->raw[i] != 0)
							break;

						if (i == r - 1)
							return 0;
					}
				}
				if (++counter > 10) {
					a19_device_close(device);
					break;
				}
			}

			if (FD_ISSET(device->wakeup_socket[1], &rfds)) {
				char buf;
				if (recv(device->wakeup_socket[1], &buf, 1, 0) <= 0) {
					a19_device_close(device);
					break;
				}
			}
		}
	}

	return -1;
}

static int a19_device_process_command(struct a19_device* device, union a19_packet* packet) {
	fd_set rfds;
	FD_ZERO(&rfds);
	FD_SET(device->wakeup_socket[1], &rfds);

	fd_set wfds;
	FD_ZERO(&wfds);
	FD_SET(device->cmd_socket, &wfds);

	int nfds = (int)(device->cmd_socket > device->wakeup_socket[1] ? device->cmd_socket : device->wakeup_socket[1]);

	struct timeval tv;
	tv.tv_sec = 10;
	tv.tv_usec = 0;

	int r = select(nfds + 1, &rfds, &wfds, NULL, &tv);
	if (r == -1 || r == 0)
		return -1;

	if (FD_ISSET(device->wakeup_socket[1], &rfds)) {
		char buf;
		recv(device->wakeup_socket[1], &buf, 1, 0);
		return -2;
	}

	if (FD_ISSET(device->cmd_socket, &wfds)) {
		r = send(device->cmd_socket, packet->raw, sizeof(*packet), 0);
		if (r != sizeof(*packet))
			return -2;
	}
	else
		return -3;

	int data_ptr = 0;
	for (;;) {
		FD_ZERO(&rfds);
		FD_SET(device->wakeup_socket[1], &rfds);
		FD_SET(device->cmd_socket, &rfds);

		r = select(nfds + 1, &rfds, NULL, NULL, &tv);
		if (r == -1 || r == 0)
			break;

		if (FD_ISSET(device->wakeup_socket[1], &rfds)) {
			char buf;
			recv(device->wakeup_socket[1], &buf, 1, 0);
			break;
		}

		if (FD_ISSET(device->cmd_socket, &rfds)) {
			int len = sizeof(*packet) - data_ptr;
			r = recv(device->cmd_socket, packet->raw + data_ptr, len, 0);
			if (r <= 0)
				break;

			data_ptr += r;
			if (data_ptr == sizeof(*packet))
				return 0;
		}
	}

	return -4;
}

static void a19_device_update_info(struct a19_device* device, union a19_packet* packet) {
	memcpy(&device->device_info, &packet->info, sizeof(struct a19_device_info));

	device->adc_dac_data.sample_rate_adc = a19_get_sample_rate_adc(device->device_info.rate);
	device->adc_dac_data.work_channel_adc = device->device_info.work_channel_adc;
	device->adc_dac_data.sample_size_adc =
		(uint16_t)(device->device_info.type_data_adc == 0 ? sizeof(int16_t) : sizeof(int32_t));
	device->adc_dac_data.sample_rate_dac = a19_get_sample_rate_dac(device->device_info.rate_dac);
	device->adc_dac_data.work_channel_dac = device->device_info.work_channel_dac;
	device->adc_dac_data.sample_size_dac =
		(uint16_t)(device->device_info.type_data_dac == 0 ? sizeof(int16_t) : sizeof(int32_t));

	mutex_lock(&device->info_mutex);
	strcpy(device->info.name, device->device_info.device_name);
	device->info.serial = device->device_info.serial;
	strcpy(device->info.version, device->device_info.version_dsp);
	mutex_unlock(&device->info_mutex);

	mutex_lock(&device->config_mutex);
	device->config.sample_rate_adc = a19_get_sample_rate_adc(device->device_info.rate);
	device->config.rate = device->device_info.rate;
	device->config.sample_rate_dac = a19_get_sample_rate_dac(device->device_info.rate_dac);
	device->config.rate_dac = device->device_info.rate_dac;
	device->config.mask_channel_adc = device->device_info.mask_channel_adc;
	device->config.mask_icp = device->device_info.mask_icp;
	for (uint32_t i = 0; i < 2; ++i) {
		device->config.gain[i] = a19_get_gain(device->device_info.amplify_code[i]);
		device->config.gain_code[i] = device->device_info.amplify_code[i];
	}
	mutex_unlock(&device->config_mutex);

	mutex_lock(&device->state_mutex);
	uint32_t sample_size = (uint32_t)(device->device_info.type_data_adc == 0 ? sizeof(int16_t) : sizeof(int32_t));
	device->state.buffer_size_adc = A19_ADC_BUFFER_SIZE / sample_size / device->device_info.work_channel_adc;
	sample_size = (uint32_t)(device->device_info.type_data_dac == 0 ? sizeof(int16_t) : sizeof(int32_t));
	device->state.buffer_size_dac = A19_DAC_BUFFER_SIZE / sample_size;
	if (device->device_info.work_channel_dac != 0)
		device->state.buffer_size_dac /= device->device_info.work_channel_dac;
	mutex_unlock(&device->state_mutex);
}

static void a19_device_update_adc_dac_info(struct a19_device* device) {
	mutex_lock(&device->adc_data.mutex);

	device->adc_data.channel_quantity = device->device_info.quantity_channel_adc;
	device->adc_data.work_channel = device->device_info.work_channel_adc;
	device->adc_data.channel_mask = device->device_info.mask_channel_adc;
	device->adc_data.sample_size = device->device_info.type_data_adc == 0 ? sizeof(int16_t) : sizeof(int32_t);
	memcpy(device->adc_data.amplify_code, device->device_info.amplify_code, sizeof(device->adc_data.amplify_code));

	uint16_t quantity_channel_adc = device->device_info.quantity_channel_adc;
	for (uint32_t i = 0; i < quantity_channel_adc; ++i) {
		uint32_t* dummy = (uint32_t*)device->correction.amplify[i];
		if (*dummy == 0) {
			float resolution = device->device_info.resolution_adc_def;
			dummy = (uint32_t*)(device->device_info.resolution_adc + i);
			if (*dummy != 0)
				resolution = *(float*)dummy;
			device->adc_data.resolution[i][0] = resolution;
			device->adc_data.resolution[i][1] = resolution / 10.f;
			device->adc_data.resolution[i][2] = resolution / 100.f;
		}
		else {
			device->adc_data.resolution[i][0] = *(float*)dummy;
			device->adc_data.resolution[i][1] = device->adc_data.resolution[i][0] / device->correction.amplify[i][1];
			device->adc_data.resolution[i][2] = device->adc_data.resolution[i][0] / device->correction.amplify[i][2];
		}
	}

	mutex_unlock(&device->adc_data.mutex);

	mutex_lock(&device->dac_data.mutex);

	device->dac_data.channel_quantity = device->device_info.work_channel_dac;
	device->dac_data.channel_mask = device->device_info.mask_channel_dac;
	device->dac_data.sample_size = device->device_info.type_data_dac == 0 ? sizeof(int16_t) : sizeof(int32_t);

	uint16_t quantity_channel_dac = device->device_info.quantity_channel_dac;
	for (uint32_t i = 0; i < quantity_channel_dac; ++i) {
		uint32_t* dummy = (uint32_t*)(device->correction.reduction + i);
		if (*dummy == 0) {
			float resolution = device->device_info.resolution_dac_def;
			dummy = (uint32_t*)(device->device_info.resolution_dac + i);
			if (*dummy != 0)
				resolution = *(float*)dummy;
			device->dac_data.resolution[i] = resolution;
		}
		else
			device->dac_data.resolution[i] = *(float*)dummy;
	}

	mutex_unlock(&device->dac_data.mutex);
}

static int a19_device_get_info_cmd(struct a19_device* device, union a19_packet* packet) {
	memset(packet, 0x0, sizeof(*packet));
	packet->info.command = A19_CMD_GET_INFO;
	if (a19_device_process_command(device, packet) != 0)
		return -1;

	a19_device_update_info(device, packet);

	return 0;
}

static int a19_device_put_info_cmd(struct a19_device* device, union a19_packet* packet) {
	packet->info.command = A19_CMD_PUT_INFO;
	if (0 != a19_device_process_command(device, packet))
		return -1;

	a19_device_update_info(device, packet);

	return 0;
}

static int a19_device_start_cmd(struct a19_device* device, union a19_packet* packet) {
	packet->info.command = A19_CMD_PUT_INFO;
	if (0 != a19_device_process_command(device, packet))
		return -1;

	memset(device->adc_data.buffer, 0x0, A19_ADC_BUFFER_SIZE);
	device->adc_data.pointer = 0;

	memset(device->dac_data.buffer, 0x0, A19_DAC_BUFFER_SIZE);
	device->dac_data.pointer = 0;

	device->adc_dac_data.adc_count = 0;
	device->adc_dac_data.dac_count = 0;

	a19_device_update_info(device, packet);

	return 0;
}

static int a19_device_stop_cmd(struct a19_device* device, union a19_packet* packet) {
	for (;;) {
		if (device->device_info.start_adc == 0)
			return 0;

		memcpy(&packet->info, &device->device_info, sizeof(struct a19_device_info));
		packet->info.command = A19_CMD_PUT_INFO;
		packet->info.start_adc = -1;
		if (packet->info.start_dac != 0)
			packet->info.start_dac = -1;
		if (0 != a19_device_process_command(device, packet))
			break;

		if (0 != a19_device_wait_stop(device, packet))
			break;

		memcpy(&packet->info, &device->device_info, sizeof(struct a19_device_info));
		packet->info.command = A19_CMD_PUT_INFO;
		packet->info.start_adc = 0;
		packet->info.start_dac = 0;
		if (0 != a19_device_process_command(device, packet))
			break;

		a19_device_update_info(device, packet);

		return 0;
	}

	return -1;
}

static int a19_device_read_correction_cmd(struct a19_device* device, union a19_packet* packet) {
	for (;;) {
		memset(&packet->cmd, 0x0, sizeof(struct a19_command_info));
		packet->cmd.command = A19_CMD_READ_CORRECTION;
		packet->cmd.error = 1;
		packet->cmd.size = sizeof(struct a19_correction_info);
		if (0 != a19_device_process_command(device, packet))
			break;

		if (packet->cmd.command == A19_CMD_READ_CORRECTION)
			memcpy(&device->correction, packet->cmd.data.u8, sizeof(struct a19_correction_info));
		else
			memset(&device->correction, 0x0, sizeof(struct a19_correction_info));

		return 0;
	}

	return -1;
}

static int a19_device_connect(struct a19_device* device) {
	for (;;) {
		if (a19_wakeup_socket_init(device) != 0)
			break;

		if (a19_socket_cmd_connect(device) != 0)
			break;

		if (a19_socket_adc_connect(device) != 0)
			break;

		if (a19_socket_dac_connect(device) != 0)
			break;

		memset(device->adc_data.buffer, 0x0, A19_ADC_BUFFER_SIZE);
		device->adc_data.pointer = 0;

		memset(device->dac_data.buffer, 0x0, A19_DAC_BUFFER_SIZE);
		device->dac_data.pointer = 0;

		device->adc_dac_data.adc_count = 0;
		device->adc_dac_data.dac_count = 0;

		return 0;
	}

	a19_device_close(device);

	return -1;
}

static int a19_device_init(struct a19_device* device, union a19_packet* packet) {
	for (;;) {
		if (a19_device_get_info_cmd(device, packet) != 0)
			break;

		packet->info.start_adc = packet->info.start_dac = 0;
		a19_set_size_packet_adc(&packet->info);
		a19_set_size_packet_dac(&packet->info);

		if (a19_device_put_info_cmd(device, packet) != 0)
			break;

		if (a19_device_read_correction_cmd(device, packet) != 0)
			break;

		a19_device_update_adc_dac_info(device);

		device->timestamp = a19_get_timestamp();

		return 0;
	}

	a19_device_close(device);

	return -1;
}

static void a19_process_adc_dac(struct a19_device* device, union a19_packet* packet) {
	fd_set rfds;
	FD_ZERO(&rfds);
	FD_SET(device->wakeup_socket[1], &rfds);
	FD_SET(device->adc_socket, &rfds);
	FD_SET(device->dac_socket, &rfds);

	int nfds = (int)(device->adc_socket > device->wakeup_socket[1] ? device->adc_socket : device->wakeup_socket[1]);
	if (nfds < (int)device->dac_socket)
		nfds = (int)device->dac_socket;

	int dac = 0;
	fd_set wfds;
	FD_ZERO(&wfds);
	if (device->device_info.start_dac) {
		uint64_t dac_count =
			device->adc_dac_data.adc_count * device->adc_dac_data.sample_rate_dac / device->adc_dac_data.sample_rate_adc;
		if (device->adc_dac_data.dac_count < dac_count + device->adc_dac_data.sample_rate_dac / 2)
			dac = 1;
	}
	if (dac != 0)
		FD_SET(device->dac_socket, &wfds);

	struct timeval tv;
	tv.tv_sec = 10;
	tv.tv_usec = 0;

	int r = select(nfds + 1, &rfds, dac ? &wfds : NULL, NULL, &tv);
	if (r == -1) {
		a19_device_close(device);
		return;
	}

	if (r > 0) {
		if (FD_ISSET(device->adc_socket, &rfds)) {
			r = recv(device->adc_socket, packet->raw, sizeof(*packet), 0);
			if (r <= 0) {
				a19_device_close(device);
				return;
			}
			if (r == sizeof(*packet)) {
				mutex_lock(&device->adc_data.mutex);

				uint32_t size = device->device_info.size_packet_adc * 2;
				device->adc_dac_data.adc_count +=
					size / device->adc_dac_data.work_channel_adc / device->adc_dac_data.sample_size_adc;

				if (size <= A19_ADC_BUFFER_SIZE - device->adc_data.pointer) {
					memcpy(device->adc_data.buffer + device->adc_data.pointer, packet->raw, size);
					device->adc_data.pointer += size;
					if (device->adc_data.pointer >= A19_ADC_BUFFER_SIZE)
						device->adc_data.pointer -= A19_ADC_BUFFER_SIZE;
				}
				else {
					size = A19_ADC_BUFFER_SIZE - device->adc_data.pointer;
					memcpy(device->adc_data.buffer + device->adc_data.pointer, packet->raw, size);
					uint32_t offset = size;
					size = device->device_info.size_packet_adc * 2 - offset;
					memcpy(device->adc_data.buffer, packet->raw + offset, size);
					device->adc_data.pointer = size;
				}

				mutex_unlock(&device->adc_data.mutex);
			}
		}

		if (FD_ISSET(device->dac_socket, &rfds)) {
			r = recv(device->dac_socket, packet->raw, sizeof(*packet), 0);
			if (r <= 0) {
				a19_device_close(device);
				return;
			}
		}

		if (dac != 0) {
			if (FD_ISSET(device->dac_socket, &wfds)) {
				uint32_t size_packet_dac = device->device_info.size_packet_dac * 2;
				uint32_t size = size_packet_dac;

				mutex_lock(&device->dac_data.mutex);

				if (size <= A19_DAC_BUFFER_SIZE - device->dac_data.pointer) {
					memcpy(packet->raw, device->dac_data.buffer + device->dac_data.pointer, size);
					memset(device->dac_data.buffer + device->dac_data.pointer, 0, size);
					device->dac_data.pointer += size;
					if (device->dac_data.pointer >= A19_DAC_BUFFER_SIZE)
						device->dac_data.pointer -= A19_DAC_BUFFER_SIZE;
				}
				else {
					size = A19_DAC_BUFFER_SIZE - device->dac_data.pointer;
					memcpy(packet->raw, device->dac_data.buffer + device->dac_data.pointer, size);
					memset(device->dac_data.buffer + device->dac_data.pointer, 0, size);
					uint32_t offset = size;
					size = size_packet_dac - offset;
					memcpy(packet->raw + offset, device->dac_data.buffer, size);
					device->dac_data.pointer = size;
				}

				mutex_unlock(&device->dac_data.mutex);

				r = send(device->dac_socket, packet->raw, sizeof(*packet), 0);
				if (r != sizeof(*packet)) {
					a19_device_close(device);
					return;
				}
				device->adc_dac_data.dac_count +=
					size_packet_dac / device->adc_dac_data.work_channel_dac / device->adc_dac_data.sample_size_dac;
			}
		}

		if (FD_ISSET(device->wakeup_socket[1], &rfds)) {
			char buf;
			if (recv(device->wakeup_socket[1], &buf, 1, 0) <= 0) {
				a19_device_close(device);
				return;
			}
		}
	}
}

static void a19_update_state(struct a19_device* device, union a19_packet* packet) {
	uint32_t timestamp = a19_get_timestamp();
	if (timestamp - device->timestamp > 30000) {
		device->timestamp = timestamp;
		if (a19_device_get_info_cmd(device, packet) != 0)
		{
			a19_device_close(device);
			return;
		}
	}

	mutex_lock(&device->state_mutex);

	device->state.is_connected = device->is_connected;
	device->state.reconnect = device->reconnect;
	device->state.pointer_adc = device->adc_data.pointer / device->device_info.work_channel_adc;
	if (device->device_info.type_data_adc == 0)
		device->state.pointer_adc /= sizeof(int16_t);
	if (device->device_info.type_data_adc == 1)
		device->state.pointer_adc /= sizeof(int32_t);
	if (device->device_info.work_channel_dac != 0)
		device->state.pointer_dac = device->dac_data.pointer / device->device_info.work_channel_dac;
	else
		device->state.pointer_dac = 0;
	if (device->device_info.type_data_dac == 0)
		device->state.pointer_dac /= sizeof(int16_t);
	if (device->device_info.type_data_dac == 1)
		device->state.pointer_dac /= sizeof(int32_t);

	mutex_unlock(&device->state_mutex);
}

static void a19_process_command(struct a19_device* device) {
	mutex_lock(&device->command.mutex);

	if (device->command.state == a19_command_idle) {
		mutex_unlock(&device->command.mutex);
		return;
	}

	device->command.state = a19_command_processing;
	device->command.result = -1;
	if (a19_device_process_wakeup(device) == 0) {
		switch (device->command.command) {
		case a19_set_config:
			device->command.result = a19_device_put_info_cmd(device, &device->command.data);
			a19_device_update_adc_dac_info(device);
			break;
		case a19_start:
			device->command.result = a19_device_start_cmd(device, &device->command.data);
			a19_device_update_adc_dac_info(device);
			break;
		case a19_stop:
			device->command.result = a19_device_stop_cmd(device, &device->command.data);
			break;
		default:
			break;
		}
	}
	device->command.state = a19_command_completed;
	if (device->command.result != 0)
		a19_device_close(device);

	cond_signal(&device->command.cond);
	mutex_unlock(&device->command.mutex);
}

static THREAD_RETURN a19_device_thread_func(void* arg) {
	struct a19_device* device = (struct a19_device*)arg;
	union a19_packet packet;
#if !defined(A19_TCP_WINDOWS)
	struct timespec ts = { 0, 100000000 };
#endif

	while (device->running) {
		if (device->is_connected)
			a19_process_adc_dac(device, &packet);
		else {
			if (a19_device_connect(device) == 0) {
				if (a19_device_init(device, &packet) == 0) {
					device->is_connected = 1;
					++device->reconnect;
				}
			}

			if (!device->is_connected) {
#if defined(A19_TCP_WINDOWS)
				Sleep(100);
#else
				nanosleep(&ts, NULL);
#endif
				continue;
			}
		}

		a19_process_command(device);

		a19_update_state(device, &packet);
	}

#if defined(A19_TCP_WINDOWS)
	return 0;
#else
	return NULL;
#endif
}

A19_TCP_API a19_server_create(struct a19_server** server_ptr) {
	if (!server_ptr)
		return -1;

	if (0 != network_init())
		return -2;

	struct a19_server* server = malloc(sizeof(struct a19_server));
	if (!server) {
		network_cleanup();
		return -3;
	}

	memset(server, 0, sizeof(struct a19_server));
	server->devices = NULL;
	server->device_count = 0;
	if (0 != mutex_init(&server->devices_mutex)) {
		free(server);
		network_cleanup();
		return -4;
	}

	*server_ptr = server;

	return 0;
}

A19_TCP_API a19_server_free(struct a19_server** server_ptr) {
	if (!server_ptr)
		return -1;

	struct a19_server* server = *server_ptr;

	if (!server)
		return -2;

	mutex_lock(&server->devices_mutex);
	struct a19_device* current = server->devices;
	while (current != NULL) {
		struct a19_device* next = current->next;
		a19_device_destroy(current);
		current = next;
	}
	server->devices = NULL;
	server->device_count = 0;
	mutex_unlock(&server->devices_mutex);
	mutex_destroy(&server->devices_mutex);

	free(server);
	*server_ptr = NULL;

	network_cleanup();

	return 0;
}

A19_TCP_API a19_server_add_device(struct a19_server* server, const char* ip) {
	if (!server)
		return -1;

	if (!ip)
		return -2;

	mutex_lock(&server->devices_mutex);

	struct a19_device* existing = server->devices;
	while (existing != NULL) {
		if (strcmp(existing->ip, ip) == 0) {
			mutex_unlock(&server->devices_mutex);
			return -3;
		}
		existing = existing->next;
	}

	struct a19_device* device = malloc(sizeof(struct a19_device));
	if (!device) {
		mutex_unlock(&server->devices_mutex);
		return -4;
	}

	for (;;) {
		memset(device, 0, sizeof(struct a19_device));
		strncpy(device->ip, ip, MAX_IP_LENGTH - 1);
		device->ip[MAX_IP_LENGTH - 1] = '\0';
		strncpy(device->info.ip, ip, MAX_IP_LENGTH - 1);
		device->info.ip[MAX_IP_LENGTH - 1] = '\0';
		device->cmd_socket = device->adc_socket = device->dac_socket = INVALID_SOCKET;
		device->wakeup_socket[0] = device->wakeup_socket[1] = INVALID_SOCKET;
		device->is_connected = 0;
		if (0 != mutex_init(&device->state_mutex))
			break;
		if (0 != mutex_init(&device->info_mutex))
			break;
		if (0 != mutex_init(&device->config_mutex))
			break;
		if (0 != mutex_init(&device->command.mutex))
			break;
		if (0 != mutex_init(&device->adc_data.mutex))
			break;
		if (0 != mutex_init(&device->dac_data.mutex))
			break;
		if (0 != cond_init(&device->command.cond))
			break;
		device->command.state = a19_command_idle;

		device->running = 1;
#if defined(A19_TCP_WINDOWS)
		device->work_thread = CreateThread(NULL, 0, (LPTHREAD_START_ROUTINE)a19_device_thread_func, device, 0, NULL);
		if (device->work_thread == NULL)
#else
		if (0 != pthread_create(&device->work_thread, NULL, a19_device_thread_func, device))
#endif
			break;
		if (server->devices == NULL)
			server->devices = device;
		else {
			for (struct a19_device* d = server->devices; d != NULL; d = d->next) {
				if (d->next == NULL) {
					d->next = device;
					break;
				}
			}
		}
		++server->device_count;

		mutex_unlock(&server->devices_mutex);

		return 0;
	}

	a19_device_destroy(device);

	mutex_unlock(&server->devices_mutex);

	return -5;
}

A19_TCP_API a19_server_remove_device(struct a19_server* server, const char* ip) {
	if (!server)
		return -1;

	if (!ip)
		return -2;

	mutex_lock(&server->devices_mutex);

	struct a19_device* current = server->devices;
	struct a19_device* prev = NULL;
	while (current != NULL) {
		if (strcmp(current->ip, ip) == 0) {
			if (prev == NULL)
				server->devices = current->next;
			else
				prev->next = current->next;

			a19_device_destroy(current);
			--server->device_count;

			mutex_unlock(&server->devices_mutex);

			return 0;
		}

		prev = current;
		current = current->next;
	}

	mutex_unlock(&server->devices_mutex);

	return -1;
}

A19_TCP_API a19_device_get_info(struct a19_server* server, uint32_t number, struct a19_info* info) {
	if (!info)
		return -1;

	struct a19_device* device = a19_get_device(server, number);
	if (device == NULL)
		return -2;

	mutex_lock(&device->info_mutex);
	memcpy(info, &device->info, sizeof(struct a19_info));
	mutex_unlock(&device->info_mutex);

	return 0;
}

A19_TCP_API a19_device_get_state(struct a19_server* server, uint32_t number, struct a19_state* state) {
	if (!state)
		return -1;

	struct a19_device* device = a19_get_device(server, number);
	if (device == NULL)
		return -2;

	mutex_lock(&device->state_mutex);

	memcpy(state, &device->state, sizeof(struct a19_state));

	mutex_unlock(&device->state_mutex);

	return 0;
}

A19_TCP_API a19_device_get_config(struct a19_server* server, uint32_t number, struct a19_config* config) {
	if (!config)
		return -1;

	struct a19_device* device = a19_get_device(server, number);
	if (device == NULL)
		return -2;

	mutex_lock(&device->config_mutex);
	memcpy(config, &device->config, sizeof(struct a19_config));
	mutex_unlock(&device->config_mutex);

	return 0;
}

A19_TCP_API a19_device_set_config(
	struct a19_server* server, uint32_t number, const struct a19_config* config) {
	struct a19_device* device = a19_get_device(server, number);
	if (device == NULL)
		return -1;

	mutex_lock(&device->state_mutex);
	uint16_t is_connected = device->state.is_connected;
	mutex_unlock(&device->state_mutex);
	if (!is_connected)
		return -2;

	if (!config)
		return -3;

	mutex_lock(&device->command.mutex);

	memcpy(&device->command.data.info, &device->device_info, sizeof(struct a19_device_info));
	if (config->sample_rate_adc)
		device->command.data.info.rate = a19_get_rate(config->sample_rate_adc);
	else
		device->command.data.info.rate = config->rate;
	if (config->sample_rate_dac)
		device->command.data.info.rate_dac = a19_get_rate_dac(config->sample_rate_dac);
	else
		device->command.data.info.rate_dac = config->rate_dac;
	device->command.data.info.mask_channel_adc = config->mask_channel_adc;
	device->command.data.info.mask_icp = config->mask_icp;
	for (uint32_t i = 0; i < 2; ++i) {
		if (config->gain[i])
			device->command.data.info.amplify_code[i] = a19_get_amplify_code(config->gain[i]);
		else
			device->command.data.info.amplify_code[i] = config->gain_code[i];
	}
	a19_set_size_packet_adc(&device->command.data.info);
	a19_set_size_packet_dac(&device->command.data.info);

	device->command.command = a19_set_config;
	device->command.result = 0;
	device->command.state = a19_command_requested;
	a19_device_wakeup(device);

	while (device->command.state != a19_command_completed)
		cond_wait(&device->command.cond, &device->command.mutex);

	device->command.state = a19_command_idle;
	int r = device->command.result;

	mutex_unlock(&device->command.mutex);

	return r;
}

A19_TCP_API a19_device_start(struct a19_server* server, uint32_t number, uint32_t dac) {
	struct a19_device* device = a19_get_device(server, number);
	if (device == NULL)
		return -1;

	mutex_lock(&device->state_mutex);
	uint16_t is_connected = device->state.is_connected;
	mutex_unlock(&device->state_mutex);
	if (!is_connected)
		return -2;

	mutex_lock(&device->command.mutex);

	if (device->device_info.start_adc) {
		mutex_unlock(&device->command.mutex);
		return 0;
	}
	memcpy(&device->command.data.info, &device->device_info, sizeof(struct a19_device_info));
	device->command.data.info.start_adc = 1;
	device->command.data.info.start_dac = (int16_t)dac;
	memset(&device->command.data.info.atten, 0xff, sizeof(device->command.data.info.atten));

	device->command.command = a19_start;
	device->command.result = 0;
	device->command.state = a19_command_requested;
	a19_device_wakeup(device);

	while (device->command.state != a19_command_completed)
		cond_wait(&device->command.cond, &device->command.mutex);

	device->command.state = a19_command_idle;
	int r = device->command.result;

	mutex_unlock(&device->command.mutex);

	return r;
}

A19_TCP_API a19_device_stop(struct a19_server* server, uint32_t number) {
	struct a19_device* device = a19_get_device(server, number);
	if (device == NULL)
		return -1;

	mutex_lock(&device->state_mutex);
	uint16_t is_connected = device->state.is_connected;
	mutex_unlock(&device->state_mutex);
	if (!is_connected)
		return -2;

	mutex_lock(&device->command.mutex);

	device->command.command = a19_stop;
	device->command.result = 0;
	device->command.state = a19_command_requested;
	a19_device_wakeup(device);

	while (device->command.state != a19_command_completed)
		cond_wait(&device->command.cond, &device->command.mutex);

	device->command.state = a19_command_idle;
	int r = device->command.result;

	mutex_unlock(&device->command.mutex);

	return 0;
}

A19_TCP_API a19_channel_get_data(
	struct a19_server* server, uint32_t number, uint32_t channel, uint32_t pointer, float* data, uint32_t size) {
	struct a19_device* device = a19_get_device(server, number);
	if (device == NULL)
		return -1;

	if (channel >= A19_MAX_CHANNELS_ADC)
		return -2;

	mutex_lock(&device->state_mutex);
	uint16_t is_connected = device->state.is_connected;
	mutex_unlock(&device->state_mutex);
	if (!is_connected)
		return -3;

	if (data == NULL)
		return -4;

	mutex_lock(&device->adc_data.mutex);

	if (channel >= device->adc_data.channel_quantity)
		return -2;

	if (!(device->adc_data.channel_mask & (1 << channel))) {
		mutex_unlock(&device->adc_data.mutex);
		return -5;
	}

	uint32_t step = device->adc_data.sample_size * device->adc_data.work_channel;
	uint32_t channel_size = A19_ADC_BUFFER_SIZE / step;
	if (pointer >= channel_size || size > channel_size) {
		mutex_unlock(&device->adc_data.mutex);
		return -6;
	}

	uint32_t offset = 0;
	for (uint32_t i = 0; i < channel; ++i) {
		if (device->adc_data.channel_mask & (1 << i))
			offset += device->adc_data.sample_size;
	}

	uint32_t p = pointer;
	if (p >= size)
		p -= size;
	else
		p = p + channel_size - size;
	p *= step;
	p += offset;
	for (uint32_t i = 0; i < size; ++i, p += step) {
		if (p >= A19_ADC_BUFFER_SIZE)
			p -= A19_ADC_BUFFER_SIZE;

		if (device->adc_data.sample_size == sizeof(int16_t))
			data[i] = (float)(*(int16_t*)(device->adc_data.buffer + p));
		else if (device->adc_data.sample_size == sizeof(int32_t))
			data[i] = (float)(*(int32_t*)(device->adc_data.buffer + p));
		data[i] *= device->adc_data.resolution[channel][device->adc_data.amplify_code[channel]];
	}

	mutex_unlock(&device->adc_data.mutex);

	return 0;
}

A19_TCP_API a19_channel_put_data(
	struct a19_server* server, uint32_t number, uint32_t channel, uint32_t pointer, float* data, uint32_t size) {
	struct a19_device* device = a19_get_device(server, number);
	if (device == NULL)
		return -1;

	if (channel >= A19_MAX_CHANNELS_DAC)
		return -2;

	mutex_lock(&device->state_mutex);
	uint16_t is_connected = device->state.is_connected;
	mutex_unlock(&device->state_mutex);
	if (!is_connected)
		return -3;

	if (data == NULL)
		return -4;

	mutex_lock(&device->dac_data.mutex);

	if (!(device->dac_data.channel_mask & (1 << channel))) {
		mutex_unlock(&device->dac_data.mutex);
		return -5;
	}

	uint32_t step = device->dac_data.sample_size * device->dac_data.channel_quantity;
	uint32_t channel_size = A19_DAC_BUFFER_SIZE / step;
	if (pointer >= channel_size || size > channel_size) {
		mutex_unlock(&device->dac_data.mutex);
		return -6;
	}

	uint32_t offset = 0;
	for (uint32_t i = 0; i < channel; ++i) {
		if (device->dac_data.channel_mask & (1 << i))
			offset += device->dac_data.sample_size;
	}

	uint32_t p = pointer;
	if (p >= size)
		p -= size;
	else
		p = p + channel_size - size;
	p *= step;
	p += offset;
	for (uint32_t i = 0; i < size; ++i, p += step) {
		if (p >= A19_DAC_BUFFER_SIZE)
			p -= A19_DAC_BUFFER_SIZE;

		if (device->dac_data.sample_size == sizeof(int16_t))
			*(int16_t*)(device->dac_data.buffer + p) = (int16_t)(data[i] / device->dac_data.resolution[channel]);
		else if (device->dac_data.sample_size == sizeof(int32_t))
			*(int32_t*)(device->dac_data.buffer + p) = (int32_t)(data[i] / device->dac_data.resolution[channel]);
	}

	mutex_unlock(&device->dac_data.mutex);

	return 0;
}
