# Сборка и допуск к релизу WildBoar Link

CI собирает ESP32-S3 отдельно от приложений Flipper Zero. Для приложений закреплены SDK Official 1.5.1 (API 88.2) и Momentum mntm-012 (API 87.1). CI проверяет SHA‑256 скачанного SDK и передаёт проверенный архив в uFBT. [Official 1.5.1](https://update.flipperzero.one/builds/firmware/1.5.1/) · [Momentum mntm-012](https://github.com/Next-Flip/Momentum-Firmware/releases/tag/mntm-012)

## Проверки без устройств

Требуются Python 3.11, pyserial 3.5 и компиляторы C/C++.

```sh
python3 -m pip install pyserial==3.5
bash tools/release/host-tests.sh
WILDBOAR_LOOPBACK_TESTS=1 bash tools/release/host-tests.sh
```

Вторая команда тестирует протокол, радиосценарии, диагностику, TLS и хранение данных с заглушками устройств. Последняя команда дополнительно проверяет TCP и HTTP на локальных сокетах. На машине, где песочница запрещает сокеты, эти тесты можно выполнить в обычном терминале или CI.

## Сборка архива

Соберите прошивку через PlatformIO 6.1.18 и два приложения через uFBT 0.2.6. Для каждого приложения используйте отдельное SDK, а перед вторым запуском сохраните результат первого. CI выполняет эти сборки в разных заданиях. Затем установите esptool 4.9.0 в окружение упаковщика и запустите из корня проекта:

```sh
pio run --project-dir firmware --environment freenove-n8r8
python3 -m pip install esptool==4.9.0
python3 tools/release/package.py \
  --build-dir firmware/.pio/build/freenove-n8r8 \
  --boot-app0 "${PLATFORMIO_CORE_DIR:-$HOME/.platformio}/packages/framework-arduinoespressif32/tools/partitions/boot_app0.bin" \
  --official-fap /path/to/official/wildboar_link.fap \
  --momentum-fap /path/to/momentum/wildboar_link.fap \
  --output-dir /path/to/package
```

В архив входят два FAP, полный образ ESP32-S3 для записи по адресу `0x0`, инструкция INSTALL.md, `manifest.json` и `SHA256SUMS`. Отдельный файл `.zip.sha256` проверяет архив целиком. Упаковщик сверяет название, версию, API и модель Flipper в метаданных FAP, проверяет заголовки образов ESP32-S3 и границы разделов N8R8. В архиве фиксированы порядок файлов и время записи. Два запуска с одинаковыми двоичными файлами, версией и идентификатором коммита дают одинаковые архивы. Для архива из Git укажите `--source-revision` с полным хешем коммита. Начиная с 0.9.1-dev, упаковщик также сверяет точную версию по идентификатору внутри каждого двоичного файла. При изменении версии обновите `VERSION` и `protocol/shared/link_build.h`.

## Офлайн-проверка архива

Сохрани ZIP и файл `.zip.sha256` из доверенного источника в одной папке.
Проверку можно запустить без распаковки и без сети:

```sh
python3 tools/release/verify.py builds/0.9.1-dev/wildboar-link-0.9.1-dev.zip   --expected-version 0.9.1-dev
```

Команда сверяет SHA-256 архива и вложенных файлов, версию и метаданные
комплекта. Доверие к контрольной сумме определяется её источником.

## Проверка CI и согласования владельца

Скачайте артефакт `wildboar-link-package` из успешного запуска **WildBoar Link CI**. Используйте ZIP и соседний `.zip.sha256` из этого артефакта. Сохраните данные того же запуска:

```sh
gh run view "$RUN_ID" --repo "$REPOSITORY" \
  --json url,workflowName,headSha,event,status,conclusion,jobs > ci-run.json
```

Затем можно работать офлайн. Подставьте путь к скачанному ZIP в `ARCHIVE`, а в `REPOSITORY` укажите репозиторий GitHub в формате `OWNER/REPO`.

```sh
python3 tools/release/software_signoff.py init "$ARCHIVE" \
  --repository "$REPOSITORY" --ci ci-run.json > owner-approval.json
python3 tools/release/software_signoff.py check "$ARCHIVE" \
  --repository "$REPOSITORY" --ci ci-run.json --approval owner-approval.json
```

Перед второй командой владелец сверяет источник CI, аппаратный протокол и SHA-256 архива, затем заполняет `owner`, `approved_at` с часовым поясом и `publication_approved`. Проверка сопоставляет архив, коммит CI, результаты пяти обязательных заданий и решение, записанное владельцем. Оператор отдельно подтверждает происхождение записей. [Справка GitHub CLI для `gh run view`](https://cli.github.com/manual/gh_run_view)

## Аппаратный допуск 1.0.0

Прогоните [чек-лист на физических устройствах](hardware-check.md) с теми же артефактами, которые пойдут в релиз. Запишите версию, SHA‑256 артефактов, модель модуля, прошивки Flipper, дату и результаты в [протокол аппаратной приёмки](hardware-acceptance-template.md). Проверьте оба FAP, подключение и восстановление UART, сканирование Wi‑Fi и BLE, подключение к своей Wi‑Fi сети, DNS, TCP, HTTP, TLS, mDNS, сохранение данных, восстановление после сбоя питания и аппаратную диагностику.

Для машинной проверки протокола создай форму для конкретного ZIP:

```sh
python3 tools/release/acceptance.py init builds/0.9.1-dev/wildboar-link-0.9.1-dev.zip > acceptance.json
python3 tools/release/acceptance.py check builds/0.9.1-dev/wildboar-link-0.9.1-dev.zip acceptance.json
```

Укажи результаты ESP32, Official и Momentum. Для каждой выполненной
проверки приложи журнал или снимок и его SHA-256. Пути к файлам указываются
относительно формы. Проверка покажет незаполненные сценарии, ошибки и
расхождения контрольных сумм. Результаты испытаний затем сверяет оператор.

До прохождения аппаратного прогона упаковщик сохраняет `hardware_verified: false`. Для версии без суффикса, например `1.0.0`, он помечает имя архива суффиксом `-unverified`. GitHub Actions сохраняет результаты сборки как артефакты CI. Публикация стабильного релиза остаётся отдельным действием после аппаратной приёмки.

Для подачи в каталог подготовлен [черновик манифеста](catalog-submission.md).

## Общая проверка перед релизом

```sh
python3 tools/release/preflight.py "$ARCHIVE" --expected-version 0.9.6-dev   --hardware-record acceptance.json --repository OWNER/REPO   --ci ci-run.json --approval owner-approval.json
```

Без дополнительных файлов команда проверяет архив и перечисляет
недостающие результаты аппаратной приёмки, CI и подтверждения владельца.
Оператор сверяет доказательства перед выпуском.
