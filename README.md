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

Микросервис асинхронной отправки оповещений о событиях в хранилище (превышение квоты, системные алерты).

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

## Сборка и запуск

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
./build/notification-service/unit_tests
```

### Запуск сервиса нотификаций
```bash
./build/notification-service/notification_service
```
