# Подготовка к Flipper Apps Catalog

Категория Tools, ID wildboar_link. Имя, версия, автор и иконка
указаны в `flipper/application.fam`. Иконка монохромная, 10 × 10 пикселей.

Проект использует внешнюю ESP32-S3. В описании каталога это условие
указано отдельно, чтобы установившие FAP могли сразу подобрать плату.

## Черновик манифеста

Файл каталога `applications/Tools/wildboar_link/manifest.yml`:

```yaml
sourcecode:
  type: git
  location:
    origin: "<PUBLIC_GITHUB_REPOSITORY_URL>"
    commit_sha: "<FULL_COMMIT_SHA>"
    subdir: flipper
short_description: Network diagnostics with ESP32-S3
description: >
  Requires a Freenove ESP32-S3 N8R8 running the matching WildBoar Link
  firmware. View nearby Wi-Fi security modes and BLE advertisements,
  diagnose your network, and inspect the module link from Flipper Zero.
changelog: >
  Added module diagnostics and expanded the network checks.
screenshots:
  - flipper/screenshots/hardware.png
```

Перед подачей нужно подтвердить лицензию, записать URL и SHA публичного
репозитория, добавить снимок из qFlipper и выполнить сборку манифеста
скриптом каталога. Черновик уже содержит категорию, идентификатор,
подкаталог сборки и описание оборудования. Стабильную версию и её
заметки внеси по итогам аппаратной приёмки. [Спецификация манифеста](https://github.com/flipperdevices/flipper-application-catalog/blob/main/documentation/Manifest.md) · [Порядок подачи](https://github.com/flipperdevices/flipper-application-catalog/blob/main/documentation/Contributing.md)
