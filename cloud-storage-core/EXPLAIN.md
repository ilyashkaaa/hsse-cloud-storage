# CloudStorageCore: шпаргалка к созвону

## Что делает сервис

Принимает HTTP-запросы с JSON, хранит пользователей и тарифы в PostgreSQL, после регистрации сообщает об этом NotificationService. Путь одного запроса `POST /api/v1/users`:

```
Netty -> HttpRequestHandler -> Router -> UserController -> UserService -> JdbcUserRepository -> PostgreSQL
                                                              |
                                                              +-> HttpNotificationClient -> NotificationService
```

## Netty и зачем он здесь

Netty - библиотека для сетевых приложений. Она сама слушает порт, принимает соединения и разбирает байты в HTTP-запросы. Нам остаётся написать обработчик (handler): получил запрос - верни ответ. Spring в проекте запрещён, а писать разбор HTTP вручную на сокетах долго и легко ошибиться, поэтому взят Netty.

Внутри Netty запрос идёт по конвейеру (pipeline), он собран в [HttpServer.java](src/main/java/ru/hsse/cloudstorage/server/HttpServer.java):
1. `HttpServerCodec` - байты в объекты HTTP и обратно.
2. `HttpObjectAggregator` - склеивает куски в один целый запрос с телом.
3. `HttpRequestHandler` - наш код.

Netty асинхронный: несколько потоков (event loop) обслуживают много соединений и не должны ничего ждать. А запрос в базу через JDBC блокирует поток. Поэтому наш handler запускается в отдельном пуле из 16 потоков (`businessGroup`), а не в потоках Netty.

## Три слоя и DTO

| Слой | Файлы | Что знает | Чего не знает |
|---|---|---|---|
| Handler | [HttpRequestHandler](src/main/java/ru/hsse/cloudstorage/handler/HttpRequestHandler.java), [Router](src/main/java/ru/hsse/cloudstorage/handler/Router.java) | Netty, пути, HTTP-коды | SQL, правила бизнеса |
| Controller | [UserController](src/main/java/ru/hsse/cloudstorage/controller/UserController.java) | JSON -> DTO, какой статус у успеха | Netty, SQL |
| Service | [UserService](src/main/java/ru/hsse/cloudstorage/service/UserService.java), [UserValidator](src/main/java/ru/hsse/cloudstorage/service/UserValidator.java), [PasswordHasher](src/main/java/ru/hsse/cloudstorage/service/PasswordHasher.java) | правила: валидация, уникальный email, хеш, тариф, уведомление | HTTP, SQL |
| Repository | [JdbcUserRepository](src/main/java/ru/hsse/cloudstorage/repository/JdbcUserRepository.java) | SQL | HTTP, правила |

Зачем делить: каждый слой можно менять и тестировать отдельно. В тестах сервиса репозиторий подменён моком, база не нужна.

**Модель** ([User](src/main/java/ru/hsse/cloudstorage/model/User.java)) - строка таблицы, в ней есть `passwordHash`. **DTO** - то, что ходит наружу: [CreateUserRequest](src/main/java/ru/hsse/cloudstorage/dto/CreateUserRequest.java) приходит от клиента (там пароль), [UserResponse](src/main/java/ru/hsse/cloudstorage/dto/UserResponse.java) уходит клиенту (пароля и хеша там нет вообще). Если бы наружу отдавалась модель, хеш утёк бы в ответ. Ещё DTO позволяют менять таблицу, не ломая API.

## PK, FK, JDBC, PreparedStatement

- **PK (primary key)** - столбец, который однозначно определяет строку. У нас везде `id UUID`. UUID генерирует Java (`UUID.randomUUID()`), он уникален без обращения к базе.
- **FK (foreign key)** - ссылка на PK другой таблицы. `users.tariff_id -> tariff.id`: база не даст создать пользователя с несуществующим тарифом. `file.owner_id -> users.id ON DELETE CASCADE`: при удалении пользователя его файлы удалятся сами.
- **JDBC** - стандартный API Java для SQL-баз: `Connection` (соединение), `PreparedStatement` (запрос), `ResultSet` (строки ответа). Драйвер PostgreSQL реализует этот API. HikariCP держит пул готовых соединений, чтобы не открывать новое на каждый запрос.
- **PreparedStatement** - запрос с местами под значения: `SELECT ... WHERE email = ?`. Значение передаётся отдельно (`setString(1, email)`), и база всегда считает его данными, а не частью SQL.
- **Почему не склеиваем SQL.** При `"... WHERE email = '" + email + "'"` злоумышленник пришлёт `' OR '1'='1` или `'; DROP TABLE users; --`, и это выполнится как SQL. Это SQL-инъекция. Тест `sqlInjectionAttemptIsStoredAsPlainText` в [JdbcUserRepositoryTest](src/test/java/ru/hsse/cloudstorage/repository/JdbcUserRepositoryTest.java) показывает, что у нас такая строка просто сохраняется как имя.

## Зачем Docker Compose

Сервису нужны база и сервис уведомлений. [docker-compose.yml](docker-compose.yml) описывает все три контейнера в одном файле: образы, порты, переменные, порядок старта (`core` ждёт, пока postgres пройдёт healthcheck). Одна команда `docker compose up` даёт одинаковый стенд на любом компьютере, ничего не надо ставить руками. Внутри общей сети контейнеры видят друг друга по именам: `postgres:5432`, `notification-service:8081`.

[Dockerfile](Dockerfile) двухэтапный: первый этап с Maven собирает jar, второй берёт только JRE и jar. Итоговый образ меньше, в нём нет исходников и Maven.

## REST и RESTful

**REST** - набор принципов для API поверх HTTP: есть ресурсы с адресами (`/api/v1/users/{id}`), действие задаётся методом HTTP (GET читает, POST создаёт, PUT заменяет, DELETE удаляет), результат - статус-кодом, сервер не хранит состояние клиента между запросами. **RESTful** называют конкретный API, который этим принципам следует. То есть REST - идея, RESTful - свойство реализации.

Наш API RESTful: существительные в путях, правильные методы и коды. Не RESTful было бы `POST /deleteUser?id=5` с ответом 200 и `{"error": ...}` внутри. Строго по Филдингу в REST входят ещё ссылки на связанные ресурсы в ответах (HATEOAS), этого у нас нет, как и почти ни у кого.

## Как сервисы общаются по JSON

Java и C++ сервисы не знают о классах друг друга. Их связывает **контракт**: адрес, метод и точные имена полей JSON (README в корне). Java-объект [NotificationEvent](src/main/java/ru/hsse/cloudstorage/dto/NotificationEvent.java) библиотека Jackson превращает в строку JSON, [HttpNotificationClient](src/main/java/ru/hsse/cloudstorage/client/HttpNotificationClient.java) отправляет её POST-запросом, C++ сервис парсит строку в свою структуру. Имена `tg_chat`, `event_info`, `actual_size`, `max_size` заданы через `@JsonProperty`, потому что в Java поля пишут в camelCase, а контракт требует подчёркивания.

## 10 вероятных вопросов

1. **Как хранится пароль?** Только хеш PBKDF2-HMAC-SHA256, 210 000 итераций, случайная соль 16 байт на каждый пароль. Формат строки `pbkdf2$итерации$соль$хеш`. [PasswordHasher](src/main/java/ru/hsse/cloudstorage/service/PasswordHasher.java).
2. **Зачем соль и итерации?** Соль - чтобы одинаковые пароли давали разные хеши и не работали готовые таблицы. Итерации делают один подбор медленным. Обычный SHA-256 слишком быстрый для паролей.
3. **Что если NotificationService лежит?** Регистрация всё равно вернёт 201. Клиент ловит ошибку, пишет WARN и возвращает `false`. Таймауты 2 и 3 секунды. [HttpNotificationClient](src/main/java/ru/hsse/cloudstorage/client/HttpNotificationClient.java), тест `registerSucceedsWhenNotificationFails`. Минус: при лежащем сервисе ответ на регистрацию задерживается до 2-3 с; лечится асинхронной отправкой или очередью.
4. **Откуда берётся 409?** Два уровня. Сервис сначала ищет email (`findByEmail`). Но два запроса могут прийти одновременно, поэтому главный страж - `UNIQUE` в базе: репозиторий ловит код ошибки `23505` и бросает `EmailAlreadyExistsException`.
5. **Где исключения превращаются в коды?** В одном месте - [Router.route](src/main/java/ru/hsse/cloudstorage/handler/Router.java): Validation -> 400, NotFound -> 404, EmailAlreadyExists -> 409, всё остальное -> 500 без деталей наружу (детали в логе).
6. **Почему handler в отдельном пуле потоков?** JDBC блокирующий. Если занять им event loop Netty, зависнут все соединения этого потока. [HttpServer](src/main/java/ru/hsse/cloudstorage/server/HttpServer.java), `businessGroup`.
7. **Как собраны зависимости без Spring?** Вручную в [Main](src/main/java/ru/hsse/cloudstorage/Main.java): создаём репозитории, передаём их в конструктор сервиса, сервис в контроллер и так далее. Это и есть dependency injection, только без фреймворка. Благодаря конструкторам в тестах легко подставить моки.
8. **Как тестируется?** Unit-тесты сервиса с Mockito (мок репозитория и клиента уведомлений), тесты валидации и DTO, тест клиента на маленьком HTTP-сервере из JDK, интеграционный тест репозитория на настоящем PostgreSQL через Testcontainers. Всего 83 теста, плюс Postman-коллекция с ассертами.
9. **Что не попадает в логи?** Пароли и хеши. Тело запроса не логируется вообще, у `User`, `CreateUserRequest`, `AppConfig` переопределён `toString` без секретов. Уровень задаётся `LOG_LEVEL`, [logback.xml](src/main/resources/logback.xml).
10. **PUT или PATCH?** Сделан PUT: клиент присылает пользователя целиком, пропущенные `phoneNumber` и `telegramUsername` обнуляются. Исключение - пароль: если его нет в теле, остаётся старый. PATCH (частичное обновление) можно добавить позже.

## Что честно сказать про ограничения

- Нет авторизации: любой может читать и удалять пользователей. Логин и токены - следующий шаг (метод `PasswordHasher.matches` для логина уже есть).
- `GET /api/v1/users` без пагинации.
- Таблицы `file` и `storage_metadata` созданы, но API для них нет.
- Схема создаётся одним `schema.sql`; для изменений на живой базе нужны миграции (Flyway/Liquibase).
- В `tg_chat` уходит ник Telegram, а боту Ильи нужен числовой chat id - это надо согласовать.
