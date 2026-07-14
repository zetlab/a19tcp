# A19 TCP/IP Библиотека для коммуникации

Кроссплатформенная библиотека на языке C для взаимодействия с устройствами A19 по протоколу TCP/IP.

## Возможности

- **Кроссплатформенная поддержка**: Совместимость с Windows и Linux/Unix
- **Управление несколькими устройствами**: Одновременная работа с несколькими устройствами
- **Сбор данных в реальном времени**: Потоковая передача данных АЦП с настраиваемой частотой дискретизации (250 Гц - 250 кГц)
- **Поддержка ЦАП**: Возможности цифро-аналогового преобразования
- **Управление конфигурацией**: Программная установка и получение параметров устройства
- **Потокобезопасная архитектура**: Построена на мьютексах и условных переменных
- **TCP/IP коммуникация**: Подключение к устройствам через сетевые интерфейсы

## Supported Hardware

Системы сбора данных серии A19:
- До 2 каналов АЦП с программируемыми усилениями (1x, 10x, 100x)
- 1 канал ЦАП
- Настраиваемые частоты дискретизации:
  - АЦП: 250 Гц, 500 Гц, 2.5 кГц, 5 кГц, 25 кГц, 50 кГц, 250 кГц
  - ЦАП: 100 кГц, 200 кГц, 500 кГц
- Поддержка ICP (Integrated Circuit Piezoelectric) датчиков
- Функциональность цифрового ввода/вывода

## Структура проекта

```bash
a19tcp/
├── include/
│ └── a19tcp.h # Публичный API заголовочный файл
├── src/
│ └── a19tcp.c # Реализация библиотеки
├── example/
│ └── example_a19tcp.c # Пример использования
├── CMakeLists.txt # Конфигурация сборки
├── README.md
└── README.en.md
```

## Требования

- **CMake** (версия 3.10 или выше)
- **Компилятор C** с поддержкой C99
- **Платформенные библиотеки**:
  - Windows: Winsock2 (`ws2_32`)
  - Linux/Unix: pthreads

## Сборка

### Использование CMake (Рекомендуется)

```bash
# Создание директории сборки
mkdir build
cd build

# Конфигурация проекта
cmake ..

# Сборка библиотеки и примера
cmake --build .
```

## Обзор API

### Основные функции

```c
// Управление сервером
a19_server_create(struct a19_server** server_ptr);
a19_server_free(struct a19_server** server_ptr);

// Управление устройствами
a19_server_add_device(struct a19_server* server, const char* ip);
a19_server_remove_device(struct a19_server* server, const char* ip);

// Операции с устройствами
a19_device_get_info(struct a19_server* server, uint32_t number, struct a19_info* info);
a19_device_get_state(struct a19_server* server, uint32_t number, struct a19_state* state);
a19_device_get_config(struct a19_server* server, uint32_t number, struct a19_config* config);
a19_device_set_config(struct a19_server* server, uint32_t number, struct a19_config* config);
a19_device_start(struct a19_server* server, uint32_t number, uint32_t dac);
a19_device_stop(struct a19_server* server, uint32_t number);

// Сбор данных
a19_channel_get_data(struct a19_server* server, uint32_t number, uint32_t channel,
                        uint32_t pointer, float* data, uint32_t size);

// Генерация сигнала
a19_channel_put_data(struct a19_server* server, uint32_t number, uint32_t channel,
                        uint32_t pointer, float* data, uint32_t size);
```

### Структуры данных

```c
struct a19_config {
    uint32_t sample_rate_adc;    // Частота дискретизации АЦП в Гц
    uint16_t rate;
    uint32_t sample_rate_dac;    // Частота дискретизации ЦАП в Гц
    uint16_t rate_dac_;
    uint32_t mask_channel_adc;   // Битовая маска включенных каналов АЦП
    uint32_t mask_icp;           // Битовая маска каналов с поддержкой ICP
    uint32_t gain[2];            // Настройки усиления для каждого канала (1, 10 или 100)
};

struct a19_info {
    char ip[16];                 // IP-адрес устройства
    char name[16];               // Имя устройства
    uint32_t serial;             // Серийный номер
    char version[32];            // Версия прошивки
};

struct a19_state {
    uint16_t is_connected;       // Статус подключения
    uint64_t reconnect;          // Количество переподключений
    uint32_t pointer_adc;        // Текущая позиция в буфере АЦП
    uint32_t buffer_size_adc;    // Общий размер буфера АЦП
    uint32_t pointer_dac;        // Текущая позиция в буфере ЦАП
    uint32_t buffer_size_dac;    // Общий размер буфера ЦАП
};
```

## Пример использования

```c
#include "a19tcp.h"
#include <stdio.h>

int main() {
    struct a19_server* server = NULL;
    
    // Инициализация сервера
    if (a19_server_create(&server) != 0) {
        fprintf(stderr, "Ошибка создания сервера\n");
        return -1;
    }
    
    // Добавление устройства
    if (a19_server_add_device(server, "192.168.1.100") != 0) {
        fprintf(stderr, "Ошибка добавления устройства\n");
        a19_server_free(&server);
        return -1;
    }
    
    // Конфигурация устройства
    struct a19_config config = {
        .sample_rate_adc = 250000,
        .sample_rate_dac = 0,
        .mask_channel_adc = 0x03,  // Включить каналы 1, 2
        .mask_icp = 0x02,          // Включить ICP на канале 1
        .gain = {1, 100}
    };
    
    if (a19_device_set_config(server, 0, &config) != 0) {
        fprintf(stderr, "Ошибка конфигурации\n");
    }
    
    // Запуск сбора данных
    if (a19_device_start(server, 0, 0) != 0) {
        fprintf(stderr, "Ошибка запуска сбора данных\n");
    }
    
    // Чтение данных
    float data[1000];
    if (a19_channel_get_data(server, 0, 0, 0, data, 1000) == 0) {
        printf("Успешно прочитано 1000 отсчетов с канала 0\n");
    }
    
    // Очистка ресурсов
    a19_device_stop(server, 0);
    a19_server_free(&server);
    
    return 0;
}
```

## Обработка ошибок

Все функции возвращают 0 при успехе и отрицательные значения при ошибке.

## Сетевой протокол

Библиотека взаимодействует с устройствами через три TCP-порта:

- **Командный порт**: 1808 - Конфигурация и управление устройством
- **Порт данных АЦП**: 1809 - Поток данных аналого-цифрового преобразователя
- **Порт данных ЦАП**: 1810 - Поток данных цифро-аналогового преобразователя

## Поддержка платформ

### Windows

- Требуется библиотека Winsock2 (ws2_32.lib)
- Файлы проектов Visual Studio можно сгенерировать с помощью CMake

### Linux/Unix

- Требуется библиотека pthreads
- Стандартный интерфейс сокетного программирования

## Лицензия

Проект распространяется под лицензией MIT. Подробности см. в файле COPYING.
