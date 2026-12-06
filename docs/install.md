# Установка WildBoar Link

[Скачать файлы и установить по USB на WildBoar Hub](https://wildboar-lab.github.io/WildBoar-Hub/ru/apps/wildboar-link#downloads)

## Что нужно

- Flipper Zero с microSD и кабель USB с передачей данных.
- **Freenove FNK0085 ESP32-S3 N8R8** с 8 МБ Flash и 8 МБ PSRAM. ZIP включает готовый образ для этой платы.
- Три провода для UART или четыре для питания от Flipper. Для настольной сборки подойдут провода Dupont.
- Дополнительный готовый образ — **Espressif ESP32-S3-DevKitC-1 v1.0 N8** с 8 МБ Flash без PSRAM. Это экспериментальный профиль. У ревизии v1.1 отличается GPIO встроенного RGB LED.

Для другой ESP32-S3 нужно сверить Flash, PSRAM и распиновку и собрать собственный профиль. ESP32, ESP32-C3 и ESP32-S2 не совместимы с этими готовыми образами.

## Установить на Flipper

Через сайт в настольном Chrome или Edge нажми **Установить через USB**. Закрой qFlipper, выйди из Link и подключи Flipper по USB. Сайт определит версию прошивки и API, затем предложит подходящий FAP.

Для ручной установки распакуй ZIP. Проверь файлы командой `shasum -a 256 -c SHA256SUMS` на macOS или `sha256sum -c SHA256SUMS` на Linux. В qFlipper скопируй ровно один FAP в `apps/Tools/wildboar_link.fap`. Для Official 1.5.1 нужен API 88.2, для Momentum mntm-012 — API 87.1.

Обычное обновление сохраняет папку `apps_data/wildboar_link` с Wi-Fi, журналом и профилями. Для сброса настроек закрой Link и переименуй папку в `apps_data/wildboar_link.old`. В этой копии Wi-Fi пароли хранятся без шифрования.

## Чистая установка на ESP32 по USB

Полное стирание удаляет предыдущую прошивку и все данные в SPI Flash. При необходимости сперва сохрани личный дамп. Отсоедини провод 5 В между Flipper и ESP32 перед подключением USB ESP32.

**Через браузер.** В Chrome или Edge на странице загрузок выбери **Прошить ESP32 по USB** и укажи точную модель с маркировки платы. Установщик проверит ESP32-S3, объём Flash, встроенную PSRAM и состояние защиты загрузки. После проверки и подтверждения он полностью сотрёт Flash, запишет образ и сверит записанные данные. USB определяет чип и память. Модель платы, ревизию и назначение выводов сверяй по маркировке и схеме.

**Из ZIP или отдельного BIN.** Установи esptool, укажи фактический порт и сначала прочитай данные чипа, памяти и защиты. Если порт не найден или нет связи с загрузчиком, удерживай BOOT, коротко нажми RESET/EN, затем отпусти BOOT и повтори.

```sh
python3 -m pip install esptool==4.9.0
python3 -m esptool --chip esp32s3 --port PORT flash_id
python3 -m esptool --chip esp32s3 --port PORT get_security_info
```

Продолжай только если модель сверена по маркировке, чип ESP32-S3, обнаружено 8 МБ Flash, PSRAM совпадает с профилем и Secure Boot, Secure Download и шифрование Flash выключены. Для Freenove используй следующий файл. Для DevKitC-1 v1.0 N8 подставь имя его отдельного BIN. Команда стирает всю Flash и пишет образ с адреса 0x0.

```sh
python3 -m esptool --chip esp32s3 --port PORT write_flash --erase-all 0x0 wildboar_link_esp32s3_full_flash.bin
```

## Собрать и проверить модуль

1. С отключённым питанием соедини **Flipper 13 TX → ESP32 GPIO21 RX**, **Flipper 14 RX ← ESP32 GPIO47 TX**, **Flipper 8 GND ↔ ESP32 GND**. Логика UART 3,3 В, скорость 115200, 8N1.
2. Для первой проверки питай ESP32 через USB и оставь провод 5 В между платами отсоединённым. Открой **Apps → Tools → WildBoar Link**. На Home появится связь с ESP32 и информация о памяти.
3. В **Hardware → Flipper UART** нажми **OK** для PING. Затем запусти поиск Wi-Fi, выбери свою сеть и нажми **OK** для подключения. После выдачи IP меню **OK → Network Tools** открывает проверки сети.
4. Для питания от Flipper отключи USB ESP32 и проведи четвёртый провод **Flipper 1 (+5 В) → подтверждённый вход 5V платы ESP32**. При питании Flipper от аккумулятора включи выход через **Home → вниз → 5V**. При подключённом USB Flipper питание пина 1 поступает напрямую с USB.

[Распиновка, альтернативные платы, схемы переходников и корпус](https://github.com/WildBoar-Lab/WildBoar-Link/blob/main/docs/hardware/assembly.md)
