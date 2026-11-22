# HSSE Cloud Storage

Облачная платформа хранения данных с микросервисной архитектурой.

## Архитектура системы

Система построена на взаимодействии специализированных сервисов:

```
                  ┌───────────────┐
                  │   Frontend    │
                  └───────┬───────┘
                          │
                          ▼
              ┌───────────────────────┐
              │  CloudStorageCore     │ ──► [PostgreSQL]
              │       (Java)          │
              └───────┬───────┬───────┘
                      │       │
      NotificationDto │       │ FileDto
                      │       │
                      ▼       ▼
       ┌──────────────────┐  ┌──────────────────┐
       │ Notification     │  │ Storage          │
       │ Service (C++)    │  │ Service (C++)    │
       │ [SMTP]    [TG]   │  │                  │
       └───────┬──────────┘  └────────┬─────────┘
               │                      │
               ▼                      ▼
        [Пользователь]             [AWS S3]
   (Email / Telegram Bot)
```

### Компоненты платформы
* **`notification-service/`** (C++ / Drogon) — микросервис доставки уведомлений пользователям через SMTP (брендированные HTML-письма) и Telegram Bot (`@hsse_cloud_storage_bot`).
* **`storage-service/`** (C++) — высокопроизводительный сервис работы с объектным хранилищем S3 (чтение, запись, удаление файлов).
* **`cloud-storage-core/`** (Java) — центральный сервис бизнес-логики, авторизации и хранения метаданных в PostgreSQL.
* **`frontend/`** — веб-интерфейс пользователя.

---

## Notification Service

Микросервис асинхронной отправки оповещений о событиях в хранилище (превышение квоты, системные алерты). Слушает на порту **8081**.

### 3-уровневая архитектура
1. **Controller Layer** (`src/controller/`): Обработка входящих HTTP REST-запросов, валидация JSON и возврат статусных кодов.
2. **Service Layer** (`src/service/`): Бизнес-логика, расчёт процента заполнения диска (например `99.33%`), выбор каналов отправки и генерация адаптивных HTML/Markdown шаблонов.
3. **Repository & Clients** (`src/repository/`, `src/client/`): Хранилище истории событий и отказоустойчивые клиенты для Telegram API и SMTP (поддержка SSL/TLS порт 465 и STARTTLS порт 587).

### API контракты

#### Healthcheck
`GET /ping`
```json
{
  "service": "NotificationService (C++)",
  "status": "pong"
}
```

#### Отправка уведомления
`POST /api/v1/notification` (или `POST /notify`)

**Заголовки:** `Content-Type: application/json`

**Тело запроса:**
```json
{
  "eventId": "evt_9f82c3d1e4b5",
  "eventType": "storage_full",
  "timestamp": "2026-11-20T12:00:00Z",
  "user": {
    "userId": "usr_71621",
    "email": "user@example.com",
    "tg_chat": "1080462335"
  },
  "event_info": {
    "actual_size": "29.8 GB",
    "max_size": "30.0 GB"
  }
}
```

**Ответ (200 OK):**
```json
{
  "eventId": "evt_9f82c3d1e4b5",
  "ok": true,
  "status": "success"
}
```

---

## Storage Service

Микросервис работы с объектным хранилищем S3 (**RustFS**). Слушает на порту **8082**.
Принимает запросы `FileDto` от центрального бэкенда `CloudStorageCore` (Java) и сохраняет объекты как `FileEntry` в S3.

### 3-уровневая архитектура
1. **Controller Layer** (`src/controller/storage_controller.*`): Обработка REST API запросов добавления, чтения и удаления файлов.
2. **Service Layer** (`src/service/storage_service.*`): Парсинг `FileDto`, генерация ключей и работа с хранилищем.
3. **Repository & Clients** (`src/repository/storage_repository.*`, `src/client/s3_client.h`): Каталог файлов в памяти и S3-клиент для RustFS с поддержкой mock-режима.

### API контракты

#### Healthcheck
`GET /ping`
```json
{
  "service": "StorageService (C++)",
  "status": "pong"
}
```

#### Добавление файла (Save)
`POST /api/v1/file` (или `POST /file`)

**Заголовки:** `Content-Type: application/json`

**Тело запроса (`FileDto`):**
```json
{
  "fileId": "img_001",
  "fileName": "avatar.png",
  "contentType": "image/png",
  "userId": "usr_71621",
  "content": "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mNk+M9QDwADhgGAWjR9awAAAABJRU5ErkJggg=="
}
```

**Ответ (200 OK):**
```json
{
  "bucket": "hsse-cloud-storage",
  "fileId": "img_001",
  "key": "usr_71621/img_001_avatar.png",
  "ok": true,
  "size": 68,
  "status": "success"
}
```

#### Чтение файла (Read)
`GET /api/v1/file/{fileId}`

Возвращает бинарные байты файла с заголовками `Content-Type` и `Content-Disposition`.

#### Удаление файла (Delete)
`DELETE /api/v1/file/{fileId}`

**Ответ (200 OK):**
```json
{
  "fileId": "img_001",
  "ok": true,
  "status": "deleted"
}
```

---

## Развертывание в Docker Compose

Все компоненты системы (хранилище RustFS, StorageService, NotificationService) поднимаются одной командой:

```bash
docker compose up -d --build
```

### Запущенные сервисы:
* **RustFS S3 REST API:** `http://localhost:9000`
* **RustFS Web Console:** `http://localhost:9001` (логин: `rustfsadmin`, пароль: `rustfsadmin`)
* **StorageService (C++):** `http://localhost:8082`
* **NotificationService (C++):** `http://localhost:8081`

---

## Сборка и запуск локально

### Требования
* CMake >= 3.16
* Компилятор C++17 (Clang / GCC)
* Drogon Framework
* Libcurl & OpenSSL
* GoogleTest

### Сборка
```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

### Запуск тестов
```bash
# Тесты NotificationService
./build/notification-service/unit_tests

# Тесты StorageService (включая Mock S3 и проверку сохранения/чтения картинок)
./build/storage-service/storage_unit_tests
```

### Тестирование через Postman
Коллекции запросов и переменные окружения для Postman находятся в папках сервисов:
* **StorageService:** [`storage-service/postman/StorageService.postman_collection.json`](file:///Users/ilyashka/CLionProjects/hsse-cloud-storage/storage-service/postman/StorageService.postman_collection.json) и [`storage-service/postman/StorageService.postman_environment.json`](file:///Users/ilyashka/CLionProjects/hsse-cloud-storage/storage-service/postman/StorageService.postman_environment.json)
* **NotificationService:** [`notification-service/postman/NotificationService.postman_collection.json`](file:///Users/ilyashka/CLionProjects/hsse-cloud-storage/notification-service/postman/NotificationService.postman_collection.json) и [`notification-service/postman/NotificationService.postman_environment.json`](file:///Users/ilyashka/CLionProjects/hsse-cloud-storage/notification-service/postman/NotificationService.postman_environment.json)

### Проверка работы с картинкой (Save, Read, Delete)
Для быстрой консольной проверки жизненного цикла файла-картинки доступен скрипт:

```bash
./scripts/test_image_flow.sh
```
