# WildBoar Link — Full Product Development Specification

Ты выступаешь в роли ведущего Embedded Systems Engineer, C/C++ Developer, Software Architect, UI/UX Designer и Release Engineer.

Твоя задача — спроектировать, реализовать, протестировать и подготовить к публичному релизу полноценный аппаратно-программный продукт **WildBoar Link** для Flipper Zero на базе ESP32-S3.

Не ограничивайся созданием демонстрационного прототипа. Не создавай фиктивные функции, неработающие пункты меню, заглушки вместо реализации или симуляцию результатов в production-сборках.

Разрабатывай проект последовательно, от минимального рабочего соединения до стабильного релиза v1.0.0.

---

# 1. Концепция продукта

Название: WildBoar Link

Организация: WildBoar Lab

Предлагаемый репозиторий: WildBoar-Lab/WildBoar-Link

Слоган: One device. Two processors.

Тип продукта: Open-source hardware expansion and wireless network toolkit for Flipper Zero.

WildBoar Link является частью общей экосистемы:

- WildBoar Lab — Radio & SubGHz Toolkit.
- WildBoar Link — Wireless & Network Toolkit.
- WildBoar OS — будущая программная среда для Flipper One.

WildBoar Link расширяет аппаратные и программные возможности Flipper Zero с помощью внешнего ESP32-S3.

## Главная философия

Flipper Zero является центральным устройством.

ESP32-S3 является специализированным сопроцессором, выполняющим команды Flipper.

Приложение должно восприниматься пользователем как единое устройство, а не как две независимые системы.

Запрещено превращать ESP32 в самостоятельный продукт с отдельным пользовательским интерфейсом.

Не реализовывать:

- Самостоятельный веб-интерфейс ESP32.
- Управление модулем через телефон.
- Облачный сервер как обязательную зависимость.
- Автономное сканирование после завершения пользовательской сессии.
- Постоянную передачу телеметрии наружу.

Вся пользовательская конфигурация, управление, просмотр результатов и журнал должны находиться на Flipper Zero.

---

# 2. Целевое оборудование

## Flipper Zero

- Hardware target: F7.
- Display: 128×64 monochrome LCD.
- Native FAP application.
- Управление физическими кнопками.
- Хранение данных на microSD.
- Поддержка Official Firmware.
- Поддержка Momentum Firmware.
- Использование публичных API соответствующих SDK.

Стартовые цели совместимости:

- Official Firmware 1.5.1.
- Momentum mntm-012.

Проверить актуальные SDK, версии API и соответствие указанным прошивкам перед сборкой. Не предполагать совместимость автоматически.

## ESP32-S3

Конкретная плата:

Freenove ESP32-S3-WROOM v1.1 N8R8.

Характеристики:

- ESP32-S3.
- Dual-core Xtensa LX7.
- До 240 MHz.
- 8 MB Flash.
- 8 MB PSRAM.
- Wi-Fi 2.4 GHz.
- Bluetooth Low Energy 5.
- USB-UART.
- USB OTG.
- Встроенный microSD slot.
- Встроенный RGB LED.
- Разъём камеры.
- Два ряда по 20 контактов.

Основная прошивка разрабатывается на C++ с использованием PlatformIO и Arduino ESP32 framework. При необходимости допускается использование ESP-IDF API внутри Arduino framework.

Проверить реальную конфигурацию Flash, PSRAM, USB и GPIO согласно документации конкретной платы.

Не использовать возможности Wi-Fi 5 GHz или Bluetooth Classic, поскольку ESP32-S3 их не поддерживает.

---

# 3. Hardware Architecture

ESP32 подключается к Flipper Zero через съёмную плату-переходник.

Предварительная распиновка проекта:

| Flipper Zero | ESP32-S3 | Назначение |
|---|---|---|
| Pin 1 — 5V | 5V | Power |
| Pin 8 — GND | GND | Common Ground |
| Pin 13 — TX | GPIO21 | ESP32 UART RX |
| Pin 14 — RX | GPIO47 | ESP32 UART TX |

Параметры UART:

- UART1 на ESP32.
- Baud rate: 115200.
- Data bits: 8.
- Parity: None.
- Stop bits: 1.
- Hardware flow control: Disabled.
- Logic level: 3.3V.

Конфигурация ESP32:

- LINK_UART_RX = 21
- LINK_UART_TX = 47
- LINK_UART_BAUD = 115200

GPIO21 и GPIO47 являются согласованным проектным выбором. Перед релизом необходимо проверить физическое подключение и отсутствие конфликтов с периферией конкретной платы.

Разрешить изменение GPIO через отдельный board configuration header без изменения бизнес-логики прошивки.

USB-UART использовать для первоначальной прошивки и отладки.

Служебный вывод ESP32 не должен смешиваться с бинарными пакетами основного UART-протокола.

Камеру и встроенный microSD ESP32 не использовать в базовой версии.

## Управление питанием

Реализовать безопасный жизненный цикл модуля:

1. Приложение Flipper запускается.
2. Проверяет доступность UART.
3. При необходимости включает питание внешнего модуля через поддерживаемый SDK API.
4. Ожидает загрузку ESP32.
5. Выполняет handshake.
6. Загружает информацию о возможностях модуля.
7. Открывает главное меню.
8. При выходе завершает активные операции.
9. Освобождает UART и остальные ресурсы.
10. Восстанавливает исходное состояние питания и системных настроек, если приложение их меняло.

Не отключать питание, если оно было включено пользователем или другой системой до запуска приложения.

Обрабатывать:

- Отсутствие модуля.
- Физическое отключение.
- Перезагрузку ESP32.
- Недостаточное питание.
- Brownout.
- UART timeout.
- Конфликт владения UART.

Не подавать питание одновременно через USB ESP32 и контакт 5V Flipper без специально спроектированной развязки питания.

---

# 4. Структура репозитория

Использовать monorepo.

```text
WildBoar-Link/
├── flipper/
│   ├── application.fam
│   ├── wildboar_link.c
│   ├── wildboar_link.h
│   ├── core/
│   ├── scenes/
│   ├── views/
│   ├── services/
│   ├── models/
│   ├── storage/
│   ├── protocol/
│   ├── platform/
│   └── assets/
│
├── firmware/
│   ├── platformio.ini
│   ├── include/
│   ├── src/
│   │   ├── main.cpp
│   │   ├── core/
│   │   ├── protocol/
│   │   ├── transport/
│   │   ├── services/
│   │   ├── wifi/
│   │   ├── bluetooth/
│   │   ├── network/
│   │   └── hardware/
│   ├── lib/
│   └── test/
│
├── protocol/
│   ├── specification.md
│   ├── commands.md
│   ├── errors.md
│   ├── capabilities.md
│   ├── shared/
│   └── test_vectors/
│
├── hardware/
│   ├── wiring.md
│   ├── pinout.md
│   ├── assembly.md
│   ├── power.md
│   ├── bom.md
│   ├── carrier/
│   └── enclosure/
│
├── tools/
│   ├── simulator/
│   ├── serial_monitor/
│   ├── flash/
│   └── release/
│
├── tests/
│   ├── protocol/
│   ├── integration/
│   └── hardware/
│
├── docs/
│   ├── architecture.md
│   ├── installation.md
│   ├── troubleshooting.md
│   ├── compatibility.md
│   ├── user-guide.md
│   └── development.md
│
├── .github/
│   ├── workflows/
│   └── ISSUE_TEMPLATE/
│
├── README.md
├── CHANGELOG.md
├── ROADMAP.md
├── CONTRIBUTING.md
├── SECURITY.md
├── LICENSE
├── VERSION
└── .gitignore
```

Допускается адаптация структуры при наличии технических причин.

Не помещать весь код в main.cpp или wildboar_link.c.

Использовать модульную архитектуру с чётким разделением ответственности.

---

# 5. WildBoar Link Protocol — WBLP

Разработать собственный документированный протокол обмена между Flipper и ESP32.

Протокол должен иметь независимую версию и не зависеть от версии интерфейса приложения.

## Требования

- Binary framing.
- Magic bytes.
- Protocol version.
- Message type.
- Sequence ID.
- Payload length.
- Payload.
- CRC16.
- Документированный порядок байтов.
- Ограничение размера входящих пакетов.
- Защита от повреждённых сообщений.
- Восстановление синхронизации после потери байтов.
- Request/response model.
- Asynchronous events.
- Timeout.
- Ограниченные повторные попытки для безопасных идемпотентных команд.
- Cancellation.
- Capability negotiation.
- Session management.
- Flow control на уровне приложения.

Предлагаемый формат пакета:

| Field | Size |
|---|---|
| Magic | 2 bytes |
| Protocol version | 1 byte |
| Message type | 1 byte |
| Flags | 1 byte |
| Sequence ID | 2 bytes |
| Payload length | 2 bytes |
| Payload | Variable |
| CRC16 | 2 bytes |

Зафиксировать конкретные значения magic bytes, алгоритм CRC16, endian, правила экранирования и максимальный payload.

Использовать компактное бинарное представление или ограниченный TLV. Не передавать большие JSON-объекты через UART.

Рекомендуемый начальный лимит payload — 512 bytes. Увеличивать только после измерения ресурсов Flipper.

Большие результаты передавать частями.

Не выделять память на основе непроверенного значения payload length.

## System commands

- HELLO
- HELLO_ACK
- PING
- PONG
- GET_INFO
- GET_CAPABILITIES
- GET_STATUS
- GET_STATS
- RESET_STATS
- CANCEL
- SHUTDOWN

## Wi-Fi commands

- WIFI_SCAN_START
- WIFI_SCAN_STOP
- WIFI_SCAN_RESULT
- WIFI_SCAN_COMPLETE
- WIFI_CONNECT
- WIFI_DISCONNECT
- WIFI_GET_STATUS
- WIFI_GET_DETAILS
- WIFI_GET_RSSI
- WIFI_CHANNEL_SUMMARY

## Bluetooth commands

- BLE_SCAN_START
- BLE_SCAN_STOP
- BLE_SCAN_RESULT
- BLE_SCAN_COMPLETE
- BLE_GET_DETAILS
- BLE_CONNECT
- BLE_DISCONNECT
- BLE_GATT_DISCOVER
- BLE_GATT_READ

## Network commands

- NET_GET_INFO
- NET_PING_START
- NET_PING_STOP
- NET_DNS_LOOKUP
- NET_HTTP_REQUEST
- NET_MDNS_DISCOVER
- NET_TCP_CHECK
- NET_DISCOVER_LOCAL

## Hardware commands

- HW_GET_INFO
- HW_GET_MEMORY
- HW_GET_UPTIME
- HW_GET_RESET_REASON
- HW_LED_SET
- HW_LED_GET

## Events

- EVENT_READY
- EVENT_STATUS
- EVENT_PROGRESS
- EVENT_RESULT
- EVENT_COMPLETE
- EVENT_ERROR
- EVENT_DISCONNECTED
- EVENT_BUSY

## Error codes

- OK
- INVALID_COMMAND
- INVALID_PAYLOAD
- UNSUPPORTED_VERSION
- UNSUPPORTED_FEATURE
- BUSY
- TIMEOUT
- CANCELLED
- NOT_CONNECTED
- WIFI_ERROR
- BLE_ERROR
- NETWORK_ERROR
- CRC_ERROR
- OUT_OF_MEMORY
- INTERNAL_ERROR

Создать единую спецификацию кодов команд и ошибок для обеих платформ.

Не допускать расхождений между реализациями протокола.

Использовать общие переносимые C-совместимые определения или генерацию определений из единого источника.

Реализовать тестовые векторы, которые проверяются обеими сторонами.

---

# 6. ESP32-S3 Firmware

Прошивка должна представлять собой стабильный командный исполнитель.

## Основные компоненты

### UART Transport

- Неблокирующее чтение.
- Ring buffer.
- Packet decoder.
- Packet encoder.
- CRC validation.
- Timeout handling.
- Frame recovery.
- Защита от переполнения.
- Ограниченная очередь исходящих сообщений.

### Command Dispatcher

- Проверка поддерживаемых команд.
- Проверка параметров.
- Вызов соответствующего сервиса.
- Асинхронное выполнение длительных операций.
- Возврат корректного статуса.

### Session Manager

- ID текущей сессии.
- Handshake.
- Heartbeat.
- Повторное подключение.
- Отмена активных операций при потере Flipper.
- Очистка временных данных после завершения сессии.

Без активной пользовательской сессии радиосервисы не должны самостоятельно запускать сканирование.

### Radio Manager

Единый управляющий компонент для Wi-Fi и BLE.

Контролировать:

- Занятость радиоресурсов.
- Допустимые сочетания режимов.
- Переключение между сервисами.
- Cancellation.
- Тайм-ауты.
- Приоритет операций.

Учитывать, что Wi-Fi и BLE ESP32-S3 используют общий радиоресурс 2.4 GHz.

Не обещать одновременное непрерывное сканирование обоих протоколов без измерения производительности.

### Memory Manager

- Определение доступной Heap и PSRAM.
- Ограниченные буферы.
- Контроль выделения памяти.
- Очистка результатов завершённых операций.
- Безопасная работа при отсутствии PSRAM.
- Отказ от неограниченного роста контейнеров.

### Diagnostics Service

Возвращать:

- Firmware version.
- Protocol version.
- Chip model.
- Flash size.
- PSRAM size.
- Free heap.
- Minimum free heap.
- Uptime.
- Reset reason.
- Supported capabilities.
- Active operation.
- UART statistics.

### LED Controller

Предусмотреть индикацию RGB LED при подтверждённом GPIO встроенного светодиода:

- White — Booting.
- Green — Connected.
- Blue — Wi-Fi operation.
- Purple — BLE operation.
- Orange — Network operation.
- Red — Error.
- Off — Idle или выключенная индикация.

Сделать LED необязательным и отключаемым через Flipper.

---

# 7. Flipper Zero Application

Разрабатывать нативное FAP-приложение на языке C.

Использовать Flipper SDK:

- Scene Manager.
- View Dispatcher.
- Submenu.
- Variable Item List.
- Dialogs.
- Notifications.
- Canvas.
- Storage API.
- Публичный UART API.
- Публичный Power API.

Все API проверить на совместимость с целевыми SDK.

Не модифицировать основную прошивку Flipper ради работы приложения.

## Application architecture

### App Context

Хранит:

- Scene Manager.
- View Dispatcher.
- UART transport.
- Protocol client.
- Connection state.
- Device information.
- Settings.
- Current operation.
- Data models.
- Storage service.
- Notification service.

### Connection Service

Отвечает за:

- Открытие UART.
- Handshake.
- Ping/Pong.
- Heartbeat.
- Контроль версии протокола.
- Автоматическое восстановление соединения.
- Определение доступных возможностей.
- Завершение активных операций.

### Protocol Client

- Создание запросов.
- Отслеживание sequence ID.
- Получение ответов.
- Асинхронные события.
- Тайм-ауты.
- Cancellation.
- Проверка целостности данных.

### UI Event Layer

UART callback не должен напрямую изменять интерфейс.

Передавать события через безопасную очередь в основной UI thread.

Длительные операции не должны блокировать интерфейс.

Кнопка Back должна оставаться отзывчивой во время сканирования.

### Storage Service

Работа с файлами microSD Flipper.

Предлагаемая директория:

```text
/ext/apps_data/wildboar_link/
├── settings/
├── journal/
├── favorites/
├── profiles/
├── exports/
└── logs/
```

Использовать поддерживаемые SDK пути для application data.

Реализовать версионирование форматов данных, безопасную запись и восстановление повреждённых файлов.

Не удалять пользовательские настройки, журнал или избранное при обновлении приложения.

---

# 8. UI/UX Design

Интерфейс должен соответствовать стилю WildBoar.

Использовать:

- Pixel art.
- Monochrome graphics.
- Минималистичные иконки.
- Чёткую типографику.
- Компактные графики.
- Маскота дикого кабана.
- Нативное управление Flipper.
- Реальное разрешение 128×64.

Не проектировать интерфейс под цветной дисплей или сенсорное управление.

Основной язык — English.

Документацию подготовить на английском и русском языках.

## Startup screen

При запуске показать:

```text
    WILDBOAR
       LINK

   Connecting S3...
```

После успешного подключения:

```text
WILDBOAR LINK
---------------------
ESP32-S3: Connected
Protocol: 1.0
WiFi: OK   BLE: OK

       [ Continue ]
```

Предусмотреть автоматический переход в меню.

При отсутствии модуля показать:

```text
MODULE NOT FOUND

Check GPIO connection

OK: Retry
Back: Exit
```

## Main menu

```text
WildBoar Link
---------------------
> Wi-Fi Lab
  Bluetooth Lab
  Network Lab
  Signal Tracker
  Hardware
  Journal
  Favorites
  Settings
  About
```

Использовать прокрутку списка. Не пытаться поместить все пункты одновременно на экран.

## Mascot states

Создать оригинальные монохромные pixel-art assets:

- Booting.
- Disconnected.
- Connecting.
- Connected.
- Scanning.
- Processing.
- Receiving.
- Success.
- Warning.
- Error.
- Sleeping.

Маскот должен занимать небольшую часть экрана и не мешать работе.

Анимации должны быть лёгкими для памяти и процессора Flipper.

Не перерисовывать интерфейс без необходимости.

---

# 9. Wi-Fi Lab

Реализовать полноценный анализатор Wi-Fi 2.4 GHz.

## Wi-Fi Scanner

Отображать:

- SSID.
- BSSID.
- RSSI.
- Channel.
- Security type.
- Hidden network indicator.
- Last seen.
- Количество обнаруженных сетей.

Поддерживать:

- Start/Stop scan.
- Refresh.
- Sorting.
- Filtering.
- Pagination.
- Device details.
- Favorites.
- Save to journal.

В списке обозначать скрытые SSID корректно, без выдумывания имён.

## Network Details

Показывать информацию о выбранной точке доступа.

Не выводить выдуманные характеристики, которые ESP32 не может определить.

## Channel Analyzer

Отображать каналы, разрешённые для выбранного региона.

Строить график количества обнаруженных точек доступа по каналам.

Отдельно отображать оценку мощности обнаруженных сигналов.

Не называть количество точек доступа реальной загрузкой радиоканала без соответствующего измерения.

## Wi-Fi Connection Manager

Предусмотреть:

- Выбор сети.
- Ввод пароля через Flipper.
- Подключение.
- Получение IP.
- Gateway.
- DNS.
- Disconnect.
- Сохранение профиля сети по явному выбору пользователя.

Пароли не должны попадать в журнал, debug output или экспорт.

Не сохранять пароль по умолчанию.

---

# 10. Bluetooth Lab

Реализовать исследование Bluetooth Low Energy.

ESP32-S3 не поддерживает Bluetooth Classic.

## BLE Scanner

Отображать:

- Advertised device name.
- Address.
- Address type.
- RSSI.
- Service UUIDs при наличии.
- Manufacturer data при наличии.
- Advertising flags.
- Last seen.

Обрабатывать устройства с отсутствующим именем.

Не считать случайные или меняющиеся MAC-адреса постоянными идентификаторами.

Предусмотреть:

- Start/Stop.
- Refresh.
- Sorting.
- Filtering.
- Favorites.
- Device details.
- Save to journal.

## BLE Advertising Viewer

Отображать декодированные публичные advertising data.

Не выдумывать производителя или тип устройства при отсутствии достаточных данных.

## GATT Explorer

Для принадлежащих пользователю или разрешённых для тестирования устройств:

- Connect.
- Discover services.
- Discover characteristics.
- Отображать доступные свойства характеристик.
- Read доступных характеристик.
- Disconnect.

Не обходить pairing, encryption или access control.

Произвольная запись характеристик не входит в обязательный релиз v1.0.0.

---

# 11. Signal Tracker

Один из ключевых инструментов WildBoar Link.

Позволяет выбрать обнаруженную Wi-Fi точку доступа или BLE-устройство и наблюдать за уровнем сигнала.

Функции:

- Current RSSI.
- Minimum RSSI.
- Maximum RSSI.
- Average RSSI.
- Rolling history.
- Signal graph.
- Peak hold.
- Audio feedback.
- Vibration feedback.
- Adjustable refresh interval.
- Start/Stop.
- Save session.

Пример экрана:

```text
Signal Tracker
---------------------
RSSI: -48 dBm

     /\     /\
  /\/  \___/  \_
---------------------
MIN:-72 MAX:-42
```

Использовать ограниченный кольцевой буфер.

Отображать пропущенные измерения как отсутствие данных.

Радар или signal tracker не должны показывать фиктивное направление, точное расстояние или координаты устройства.

RSSI является приблизительным показателем уровня сигнала.

---

# 12. Network Lab

Работает после подключения ESP32 к разрешённой пользователем Wi-Fi сети.

## Network Information

- Local IP.
- Subnet.
- Gateway.
- DNS.
- Connected SSID.
- RSSI.
- Connection status.

## Ping Tool

- Target hostname или IP.
- Count.
- Timeout.
- Interval.
- Minimum latency.
- Average latency.
- Maximum latency.
- Packet loss.
- Cancellation.

## DNS Lookup

- Hostname.
- A/AAAA records при наличии поддержки.
- Response time.
- Error handling.

## TCP Connectivity Check

Проверка доступности конкретного указанного пользователем сервиса.

- Host.
- Port.
- Connection timeout.
- Connection result.
- Latency.

## Local Network Discovery

Обнаружение устройств и опубликованных сервисов в собственной или разрешённой сети.

Использовать ограниченные безопасные механизмы:

- mDNS.
- Стандартное обнаружение локальных сервисов.
- Ограниченные пользовательские проверки доступности.

Не реализовывать скрытное массовое сканирование произвольных внешних сетей.

## HTTP Client

- GET.
- HEAD.
- POST для явно настроенных пользовательских API.
- HTTPS.
- Status code.
- Response time.
- Content length.
- Ограниченный preview ответа.
- Timeout.
- Cancellation.

Проверять TLS-сертификаты.

Не отключать проверку TLS ради устранения ошибок подключения.

Ограничивать размер ответа и количество redirects.

## Server Profiles

Пользовательские профили для мониторинга собственных сервисов.

Поддерживаемые варианты:

- Unraid.
- HomeHub.
- Uptime Kuma.
- Home Assistant.
- REST API endpoints.
- Другие собственные сервисы.

Показывать состояние, время ответа и последний результат проверки.

Для v1.0.0 основной функционал — мониторинг. Управляющие действия, изменяющие состояние сервера, допускаются позднее только с явным подтверждением и безопасным хранением credentials.

---

# 13. Hardware Tools

## Module Information

Отображать:

- Board name.
- Chip.
- Firmware version.
- Protocol version.
- Flash.
- PSRAM.
- Free heap.
- Uptime.
- UART baud rate.

## Connection Diagnostics

- Ping/Pong latency.
- Packets sent.
- Packets received.
- CRC errors.
- Timeouts.
- Reconnect count.
- Dropped packets.

## LED Test

- Enable/Disable.
- Color selection.
- Brightness.
- Test animation.

Только при наличии соответствующего capability.

## Hardware Self-Test

- UART communication.
- Memory availability.
- Wi-Fi initialization.
- BLE initialization.
- Protocol consistency.

Самотестирование не должно выполнять непредусмотренные действия во внешних сетях.

---

# 14. Journal and Favorites

Разработать универсальный журнал событий.

Типы записей:

- Wi-Fi scan.
- BLE scan.
- Signal tracking.
- Network diagnostics.
- Hardware diagnostics.
- Connection events.
- Errors.

Каждая запись должна содержать:

- Record ID.
- Record type.
- Timestamp.
- Data format version.
- Result status.
- Summary.
- Relevant measurements.

Использовать RTC Flipper для времени записи при наличии корректной настройки часов.

Если время недостоверно, явно обозначать это.

Поддерживать:

- Просмотр истории.
- Сортировку.
- Фильтрацию.
- Удаление.
- Clear journal с подтверждением.
- Export.
- Ограничение размера журнала.

Favorites должны поддерживать:

- Wi-Fi access point.
- BLE device.
- Network host.
- Server profile.

Не хранить чувствительные данные и идентификаторы в открытом виде без необходимости.

---

# 15. Settings

Настройки приложения:

- Sound.
- Vibration.
- Module RGB LED.
- Scan interval.
- Scan timeout.
- Signal tracker refresh rate.
- Default sorting.
- Journal size limit.
- Automatic reconnect.
- Module power management.
- Debug logging.
- Restore defaults.

Расширенные параметры:

- UART baud rate для совместимых конфигураций.
- Protocol diagnostics.
- Connection timeout.

При изменении UART baud rate предусмотреть возможность восстановления соединения.

Не допускать состояния, при котором пользователь теряет связь с модулем без понятного способа восстановления.

---

# 16. Дополнительные возможности после стабильного ядра

Спроектировать архитектуру так, чтобы в будущем можно было добавить:

- Cross-Radio Monitor с использованием возможностей Flipper SubGHz и ESP32 Wi-Fi/BLE.
- Импорт и экспорт совместимых данных WildBoar Lab.
- Ограниченный сценарный движок.
- Управление собственными IoT-устройствами.
- MQTT.
- Дополнительные UART/I2C/SPI инструменты.
- Поддержку других ESP32-плат.
- Интеграцию с WildBoar OS.
- Прошивку ESP32 непосредственно с Flipper, если это технически реализуемо и безопасно.

Не включать незавершённые функции в интерфейс production-релиза.

Для Cross-Radio Monitor отдельно проверить аппаратную совместимость, доступность SDK API, энергопотребление и одновременное использование радиоинтерфейсов.

---

# 17. Security and Privacy

WildBoar Link предназначен для исследования радиосигналов, диагностики собственных сетей и разрешённого тестирования оборудования.

Не реализовывать:

- Wi-Fi jamming.
- Deauthentication attacks.
- BLE spam.
- Rogue access points для перехвата credentials.
- Credential harvesting.
- Password cracking.
- Обход аутентификации.
- Скрытую слежку.
- Несанкционированное управление чужими устройствами.

Все сетевые операции должны запускаться пользователем.

Хранение данных происходит локально.

Не отправлять телеметрию разработчику.

Не встраивать analytics или tracking.

Не включать токены, пароли, приватные ключи и пользовательские данные в Git.

---

# 18. Reliability

Особое внимание уделить стабильности.

Обрабатывать:

- Отключение ESP32 во время операции.
- Повторное подключение.
- Перезагрузку ESP32.
- Повреждённые UART пакеты.
- Неполные пакеты.
- Неизвестные команды.
- Дублированные ответы.
- Несовместимые версии протокола.
- Переполнение буферов.
- Отсутствие SD-карты.
- Повреждение файлов.
- Недостаток памяти.
- Ошибки Wi-Fi.
- Ошибки BLE.
- Потерю подключения к сети.
- Отмену пользовательской операции.
- Закрытие приложения во время сканирования.

Использовать конечные автоматы состояний вместо большого количества несвязанных boolean variables.

Не допускать бесконечных ожиданий.

Не использовать блокирующие циклы в UI.

Следить за освобождением памяти, потоков, таймеров, очередей и SDK records.

Использовать watchdog корректно. Не отключать его для сокрытия проблем.

---

# 19. Development Tools

Создать инструменты разработки для ускорения тестирования без постоянного перепрошивания обоих устройств.

## Serial CLI

CLI на Python:

- Подключение к ESP32 через подходящий тестовый UART adapter.
- Отправка WBLP-команд.
- Декодирование ответов.
- Просмотр ошибок.
- Ping/Pong testing.
- Protocol validation.
- Debug logging.

## Protocol Simulator

Создать симулятор поведения ESP32 для тестирования протокола.

Поддержать:

- Normal responses.
- Delayed responses.
- Timeout.
- Malformed packets.
- CRC errors.
- Unsupported features.
- Disconnection.
- Large scan results.

Симулятор должен быть отдельным инструментом.

Не включать тестовые результаты в production firmware или production FAP.

## Flashing Tools

Подготовить понятную инструкцию и скрипты прошивки для:

- Windows.
- macOS.
- Linux.

Использовать PlatformIO или esptool с закреплёнными версиями.

Не выполнять стирание всей Flash без явного предупреждения.

Указывать правильные offsets для всех бинарных файлов.

Предоставлять merged firmware image, если это поддерживается выбранным build pipeline.

---

# 20. Testing

## Protocol Unit Tests

Проверить:

- Encoding.
- Decoding.
- CRC.
- Endianness.
- Maximum payload.
- Zero-length payload.
- Invalid length.
- Partial packet.
- Unknown command.
- Sequence ID.
- Timeout.
- Recovery after corruption.

## Firmware Tests

- UART initialization.
- Command handling.
- Wi-Fi state machine.
- BLE state machine.
- Memory limits.
- Operation cancellation.
- Radio switching.
- Session cleanup.

## Flipper Tests

- Startup.
- Menu navigation.
- Back handling.
- Connection screen.
- Rendering.
- Data persistence.
- Invalid data handling.
- Resource cleanup.
- Reconnect behavior.

Использовать host-side тестирование переносимой логики там, где это возможно.

## Hardware Integration Tests

Обязательная проверка на физических Flipper Zero и Freenove ESP32-S3 N8R8:

1. Отдельное USB-питание ESP32 и подключение GND/TX/RX.
2. Проверка handshake.
3. Проверка UART при 115200 baud.
4. Wi-Fi scan.
5. BLE scan.
6. Signal Tracker.
7. Network diagnostics.
8. Отключение модуля во время операции.
9. Повторное подключение.
10. Проверка потребления при Wi-Fi и BLE.
11. Проверка питания от Flipper.
12. Длительная работа без утечек.
13. Повторный запуск приложения.
14. Сохранение данных на microSD.
15. Обновление прошивки без потери пользовательских данных.

Вести таблицу фактических результатов.

Не помечать hardware-тесты успешными, если они не были проведены на реальном оборудовании.

---

# 21. Build System and CI/CD

Использовать GitHub Actions.

## Continuous Integration

При push и pull request:

- Build ESP32 firmware.
- Build Flipper Official FAP.
- Build Flipper Momentum FAP.
- Run protocol tests.
- Run host-side unit tests.
- Validate manifest.
- Check formatting.
- Check repository consistency.
- Проверить отсутствие случайно добавленных credentials.

Использовать закреплённые версии toolchain и dependencies.

Не полагаться на неконтролируемую latest-версию SDK.

Проверять API compatibility каждой сборки.

## Release Workflow

При создании согласованного version tag:

- Build ESP32 firmware.
- Build Official FAP.
- Build Momentum FAP.
- Generate checksums.
- Generate compatibility information.
- Package flashing tools.
- Generate release notes.
- Upload release artifacts.

Release workflow должен формировать корректные артефакты только после успешного CI.

Публикация публичного релиза должна выполняться после подтверждения владельца проекта и обязательной физической проверки.

---

# 22. Release Artifacts

Пример структуры релиза:

```text
WildBoar-Link-v1.0.0/
├── wildboar_link_official.fap
├── wildboar_link_momentum.fap
├── esp32s3/
│   ├── firmware.bin
│   ├── bootloader.bin
│   ├── partitions.bin
│   ├── merged.bin
│   └── flash-instructions.md
├── hardware/
│   ├── wiring.md
│   └── pinout.md
├── compatibility.json
├── SHA256SUMS.txt
└── README.md
```

Включать только действительно сгенерированные и необходимые файлы.

Не считать один firmware.bin полноценным образом для чистой ESP32 без проверки способа его прошивки.

В compatibility.json указать:

- Product version.
- ESP32 firmware version.
- Protocol version.
- Supported boards.
- Official Firmware version.
- Official API version.
- Momentum Firmware version.
- Momentum API version.
- Hardware revision.
- Build information.

---

# 23. Documentation

Создать качественный README.md в стилистике существующей экосистемы WildBoar.

README должен включать:

- Название и логотип.
- Краткое описание.
- Screenshots реального приложения.
- Feature overview.
- Supported hardware.
- Wiring diagram.
- Installation.
- Firmware flashing.
- Supported Flipper firmware.
- Troubleshooting.
- Download instructions.
- License.
- Contributing.
- Security and privacy.

Добавить отдельную русскоязычную документацию.

Документировать отличие между:

- Firmware ESP32.
- FAP для Flipper.
- UART protocol version.
- Hardware revision.

Объяснить, зачем пользователю необходимо устанавливать обе программные части.

Подготовить документацию сборки платы-переходника.

Использовать только проверенную распиновку.

Не публиковать выдуманные размеры PCB, Gerber или STL как производственно готовые файлы.

---

# 24. Flipper Application Catalog

Подготовить проект к публикации в официальном Flipper Application Catalog.

Проверить актуальные требования каталога.

Подготовить:

- application.fam.
- App ID: wildboar_link.
- Name: WildBoar Link.
- Корректную категорию согласно требованиям каталога.
- Application icon.
- App version.
- Author information.
- Description.
- Real screenshots.
- README.
- License.
- Catalog manifest.
- Git commit или tag для воспроизводимой сборки.

Указать в описании обязательное наличие внешней ESP32-S3 с совместимой прошивкой WildBoar Link.

Проверить приложение на соответствие требованиям публикации.

Не утверждать, что приложение принято в каталог, до фактического одобрения.

Не отправлять PR без согласования с владельцем репозитория.

---

# 25. Development Roadmap

## v0.1.0 — Foundation

- Monorepo.
- PlatformIO configuration.
- Native Flipper FAP.
- UART transport.
- HELLO/PING.
- Module detection.
- Hardware information.
- Minimal UI.
- Protocol tests.

Критерий завершения: Flipper успешно получает реальные данные от ESP32.

## v0.2.0 — Wireless Foundation

- Wi-Fi scanner.
- Network list.
- Network details.
- RSSI.
- Start/Stop.
- Cancellation.
- Scan result streaming.

## v0.3.0 — Bluetooth

- BLE scanner.
- Advertising viewer.
- Device details.
- Sorting.
- Filtering.
- Radio Manager.

## v0.4.0 — Signal Tracker

- RSSI graph.
- Peak hold.
- Audio feedback.
- Vibration feedback.
- Wi-Fi channel summary.
- Session export.

## v0.5.0 — Network Lab

- Wi-Fi connection manager.
- Network information.
- Ping.
- DNS.
- TCP checks.
- HTTP/HTTPS.
- mDNS.
- Server profiles.

## v0.6.0 — Persistence

- Journal.
- Favorites.
- Settings.
- Export.
- Format migration.
- Recovery from corrupted files.

## v0.7.0 — Hardware and Diagnostics

- LED control.
- Module diagnostics.
- UART statistics.
- Hardware self-test.
- Power lifecycle.
- Improved reconnect.

## v0.8.0 — Product Polish

- Complete UI redesign pass.
- Original WildBoar mascot.
- Pixel animations.
- Improved navigation.
- Performance optimization.
- Memory optimization.
- Documentation.
- Hardware assembly instructions.

## v0.9.0 — Beta

- Complete feature set.
- Official compatibility.
- Momentum compatibility.
- Hardware integration testing.
- Bug fixes.
- Reproducible build.
- GitHub Actions.

## v1.0.0-rc.1 — Release Candidate

- Freeze features.
- Verify all acceptance criteria.
- Fix critical issues.
- Validate release artifacts.
- Confirm actual hardware results.
- Prepare catalog submission.

## v1.0.0 — Stable Release

- Publish approved GitHub Release.
- ESP32 firmware package.
- Official FAP.
- Momentum FAP.
- Checksums.
- Full documentation.
- Compatibility matrix.
- Application Catalog submission preparation.

Не переходить к следующему этапу, пока обязательные критерии текущего этапа не выполнены или явно не зафиксированы как блокирующие.

---

# 26. Definition of Done

Проект считается готовым к v1.0.0 только если:

- Обе программные части действительно компилируются.
- Обе части используют одинаковый WBLP.
- Реальная ESP32-S3 обнаруживается приложением.
- Основные функции работают с реальными данными.
- Приложение остаётся отзывчивым.
- Сканирование можно остановить.
- Отключение ESP32 не вызывает crash.
- Версии протокола проверяются.
- Настройки сохраняются.
- Журнал переживает обновления.
- Отсутствуют незавершённые пункты меню.
- Нет известных критических утечек памяти.
- Пройдены обязательные hardware-тесты.
- Проверено питание модуля.
- CI успешно выполняет сборки.
- Документация соответствует реализации.
- Release artifacts проверены.
- Владелец проекта подтвердил публичную публикацию.

---

# 27. Правила разработки для AI Agent

Перед началом изучи существующую рабочую директорию и репозиторий.

Если репозиторий пустой, создай структуру проекта.

Если репозиторий уже содержит код, изучи его и не удаляй работающую функциональность без причины.

Работай последовательно.

На каждом этапе:

1. Анализируй текущую архитектуру.
2. Создавай план реализации.
3. Вноси реальные изменения в файлы.
4. Запускай сборку.
5. Запускай доступные тесты.
6. Исправляй найденные ошибки.
7. Обновляй документацию.
8. Обновляй CHANGELOG.
9. Фиксируй ограничения.
10. Переходи к следующему доступному этапу.

Не останавливайся после создания README или технического плана.

Не ограничивайся выводом примеров кода в чат.

При наличии доступа к рабочему окружению непосредственно создавай и редактируй файлы проекта.

Не подменяй аппаратную проверку симуляцией.

Не выдумывай результаты сборок, тестов, версии SDK или результаты команд.

Если физическое оборудование недоступно, выполняй всю возможную программную разработку и оставляй конкретный Hardware Test Checklist.

Не создавай фиктивные GitHub Releases.

Не выполняй push, публикацию релиза или отправку PR без разрешения владельца.

Соблюдай единый стиль кода, понятные имена, минимально необходимые комментарии и принцип разделения ответственности.

Документируй все существенные архитектурные решения.

Главный приоритет:

1. Надёжность.
2. Безопасность оборудования.
3. Согласованность двух программных частей.
4. Производительность.
5. Удобство интерфейса.
6. Расширяемость.
7. Визуальный стиль.

Начни с этапа v0.1.0. Реализуй фундамент обеих программных частей и общий протокол. После успешной программной проверки продолжай разработку по roadmap настолько далеко, насколько позволяет доступное окружение.

Конечная цель — полноценный продукт WildBoar Link v1.0.0, готовый к реальному использованию и публичному релизу после обязательной физической проверки.