# WildBoar Link на русском

[English documentation](../../README.md) · [Страница установки](https://wildboar-lab.github.io/WildBoar-Hub/ru/apps/wildboar-link) · [Готовые файлы](https://github.com/WildBoar-Lab/WildBoar-Link/releases/tag/v1.0.0-rc.1)

## Установка

- **Flipper Zero.** На сайте в Chrome или Edge нажми **Установить через USB**. Закрой qFlipper и Link на устройстве. Для установки из файла выбери FAP для Official 1.5.1 (API 88.2) или Momentum mntm-012 (API 87.1) и скопируй его в `apps/Tools/wildboar_link.fap`.
- **ESP32.** Основная плата — Freenove FNK0085 ESP32-S3 N8R8. Отдельный экспериментальный BIN предназначен для DevKitC-1 v1.0 N8. Можно скачать ZIP или BIN либо воспользоваться **Прошить ESP32 по USB**. Установщик перед очисткой проверяет чип, Flash, PSRAM и защиту загрузки. Модель платы подтверждай по маркировке. Полная очистка удалит все данные ESP32.
- **Обновления.** Оставь `apps_data/wildboar_link/` на microSD Flipper, чтобы сохранить Wi-Fi, профили и журнал.

## Подключение модуля

При отключённом питании соедини **Flipper 13 TX → ESP32 GPIO21 RX**, **Flipper 14 RX ← ESP32 GPIO47 TX** и **Flipper 8 GND ↔ ESP32 GND**. UART использует логику 3,3 В, скорость 115200, 8N1.

Для первого запуска питай ESP32 через USB и оставь провод 5 В между платами отсоединённым. Для питания от Flipper отключи USB ESP32 и подсоедини пин 1 Flipper к подтверждённому входу 5 В платы. При питании Flipper от батареи открой **Home → вниз → 5V**. Когда Flipper подключён к питающему USB, пин 1 получает питание непосредственно от USB.

![Four-wire Link wiring](../images/link-power-wiring.png)

## Проверка

Открой **Apps → Tools → WildBoar Link**. На Home должна появиться информация об ESP32. В **Hardware → Flipper UART** нажми **OK** для пинга. В Wi-Fi выбери свою сеть и нажми **OK**. После выдачи IP кнопка **OK** открывает **Network Tools**.

[Полная установка на английском](../install.md) · [Распиновка и файлы KiCad](../hardware/assembly.md) · [Английский changelog](../../CHANGELOG.md)

## Своя ESP32-S3

Для **DevKitC-1 N8R8** и **Seeed XIAO ESP32S3** есть отдельные профили сборки из исходников. В обоих профилях подключай Flipper TX 13 к ESP32 GPIO1 (RX), Flipper RX 14 к GPIO2 (TX) и Flipper GND 8 к GND. На XIAO это D0 и D1. Образы на сайте предназначены для двух указанных там плат.

Для другой ESP32-S3 выбери профиль PlatformIO по чипу, Flash и PSRAM, затем задай `LINK_UART_RX`, `LINK_UART_TX` и `LINK_RGB_LED` в параметрах сборки. [Список профилей и команды сборки](../hardware/assembly.md#board-profiles)
