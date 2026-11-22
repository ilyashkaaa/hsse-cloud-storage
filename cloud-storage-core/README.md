# CloudStorageCore (Java)

Центральный сервис HSSE Cloud Storage: пользователи, тарифы и метаданные в PostgreSQL.
После регистрации пользователя отправляет событие в NotificationService.

Стек: Java 21, Maven, Netty (HTTP), PostgreSQL 16, JDBC + HikariCP, Jackson, logback, JUnit 5 + Mockito + Testcontainers. Без Spring.

## Запуск

Нужен только Docker.

```bash
cd cloud-storage-core
cp .env.example .env
docker compose up -d --build --wait
curl http://localhost:8080/ping
```

Поднимаются три контейнера: `postgres`, `core` (этот сервис, порт 8080) и `notification-service` (мок на Node.js, порт 8081, отвечает по контракту настоящего C++ сервиса и печатает полученные события в лог).

Остановить и удалить базу: `docker compose down -v`.

Посмотреть, какие уведомления пришли: `docker compose logs notification-service`.

## Тесты

```bash
mvn test
```

83 теста. `JdbcUserRepositoryTest` поднимает настоящий PostgreSQL через Testcontainers, поэтому Docker должен быть запущен (без Docker этот класс пропускается, остальные идут).

Postman: импортируй `postman/CloudStorageCore.postman_collection.json` и нажми Run collection. Из консоли:

```bash
npx newman run postman/CloudStorageCore.postman_collection.json
```

## API

Все ответы в JSON. Ошибка всегда выглядит так: `{"error":"<код>","message":"<текст>"}`.

| Метод | Путь | Что делает | Коды |
|---|---|---|---|
| GET | `/ping` | проверка, что сервис жив | 200 |
| POST | `/api/v1/users` | регистрация | 201, 400, 409 |
| GET | `/api/v1/users` | список пользователей | 200 |
| GET | `/api/v1/users/{id}` | один пользователь | 200, 400, 404 |
| PUT | `/api/v1/users/{id}` | обновить | 200, 400, 404, 409 |
| DELETE | `/api/v1/users/{id}` | удалить | 200, 400, 404 |
| GET | `/api/v1/tariffs` | список тарифов | 200 |

400 - невалидные данные, сломанный JSON или id не UUID. 404 - нет такого пользователя или адреса. 405 - метод не поддерживается. 409 - email занят. 500 - внутренняя ошибка (детали только в логе).

### Примеры

```bash
curl http://localhost:8080/ping
# {"service":"CloudStorageCore (Java)","status":"pong"}

curl -X POST http://localhost:8080/api/v1/users -H 'Content-Type: application/json' \
  -d '{"username":"gleb","email":"gleb@example.com","password":"secret-password","phoneNumber":"+79991234567","telegramUsername":"@gleb_tg"}'
# 201 {"id":"c0ee978d-...","username":"gleb","email":"gleb@example.com","phoneNumber":"+79991234567",
#      "telegramUsername":"gleb_tg","tariffId":"00000000-0000-0000-0000-000000000001","createdAt":"2026-11-21T21:25:40.114Z"}

curl http://localhost:8080/api/v1/users/<id>

curl -X PUT http://localhost:8080/api/v1/users/<id> -H 'Content-Type: application/json' \
  -d '{"username":"gleb_new","email":"gleb.new@example.com","phoneNumber":"+79990000000"}'

curl -X DELETE http://localhost:8080/api/v1/users/<id>
# 200 {"id":"<id>","status":"deleted"}
```

### Правила для полей

| Поле | Обязательное | Правило |
|---|---|---|
| `username` | да | 3-50 символов |
| `email` | да | похоже на email, до 255 символов; хранится в нижнем регистре; уникальный |
| `password` | при регистрации да, при PUT нет | 8-128 символов; в базе только хеш PBKDF2 |
| `phoneNumber` | нет | 10-15 цифр, можно `+` в начале |
| `telegramUsername` | нет | 5-32 символа: латиница, цифры, `_`; `@` в начале убирается |

PUT заменяет пользователя целиком: если не передать `phoneNumber` или `telegramUsername`, они станут `null`. Если не передать `password`, пароль остаётся прежним.

## Схема БД

Файл `src/main/resources/schema.sql`, выполняется при первом старте postgres.

```
tariff                         users                            file
------                         -----                            ----
id UUID PK              <--+   id UUID PK                <--+   id UUID PK
name UNIQUE                +-- tariff_id UUID FK            |   name
max_data BIGINT (байты)        username                     +-- owner_id UUID FK (CASCADE)
price INT                      email UNIQUE                 |   size BIGINT
count_user INT                 password_hash                |   folder_id UUID NULL
                               phone_number                 |
                               telegram_username            |   storage_metadata
                               created_at                   |   ----------------
                                                            |   id UUID PK
                                                            +-- user_id UUID FK (CASCADE)
                                                                file_name, bucket, object_key,
                                                                status, size_byte,
                                                                created_at, updated_at, deleted_at
```

Тарифы по умолчанию: `Free` (15 GB, 0 руб, id `00000000-0000-0000-0000-000000000001`) - его получает каждый новый пользователь; `Pro` (100 GB, 299 руб).

Таблицы `file` и `storage_metadata` пока только созданы, API для них появится вместе со StorageService.

## Контракт с NotificationService

После успешной регистрации `UserService` шлёт `POST` на `NOTIFICATION_URL` с `Content-Type: application/json`:

```json
{
  "eventId": "evt_38fbc1d7-b793-4053-a196-a24956a8d882",
  "eventType": "user_registered",
  "timestamp": "2026-11-21T21:25:40Z",
  "user": {
    "userId": "c0ee978d-726c-4683-8eb1-febb4dd7eae6",
    "email": "gleb@example.com",
    "tg_chat": "gleb_tg"
  },
  "event_info": {
    "actual_size": "0 GB",
    "max_size": "15.0 GB"
  }
}
```

Ожидаемый ответ: `200 {"eventId":"...","ok":true,"status":"success"}`.

Если NotificationService не отвечает или вернул ошибку, регистрация всё равно проходит (201), а в логе появляется `WARN`. Таймауты: 2 с на соединение, 3 с на весь запрос.

## Настройки (переменные окружения)

| Переменная | По умолчанию | Зачем |
|---|---|---|
| `SERVER_PORT` | `8080` | порт HTTP |
| `DB_URL` | `jdbc:postgresql://postgres:5432/cloud_storage` | адрес базы |
| `DB_USER`, `DB_PASSWORD` | `cloud`, `cloud` | доступ к базе |
| `NOTIFICATION_URL` | `http://notification-service:8081/api/v1/notification` | куда слать события |
| `LOG_LEVEL` | `INFO` | `DEBUG` / `INFO` / `WARN` / `ERROR` |

Чтобы работать с настоящим C++ сервисом Ильи, запущенным на хосте, поставь в `.env`
`NOTIFICATION_URL=http://host.docker.internal:8081/api/v1/notification` и убери сервис `notification-service` из compose (или смени ему порт).

## Структура кода

```
src/main/java/ru/hsse/cloudstorage/
  Main.java            сборка всех слоёв и запуск
  config/              настройки из env, пул соединений
  server/              запуск Netty
  handler/             HttpRequestHandler (Netty <-> JSON), Router (путь -> контроллер, ошибки -> коды)
  controller/          JSON и id из запроса -> DTO, вызов сервиса
  service/             бизнес-логика, валидация, хеш пароля
  repository/          SQL через JDBC
  client/              HTTP-клиент NotificationService
  model/               User, Tariff (как в базе)
  dto/                 запросы, ответы, событие уведомления
  exception/           ошибки, которые Router превращает в 400/404/409/500
```

Объяснение простыми словами - в [EXPLAIN.md](EXPLAIN.md).
