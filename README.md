# HSSE Cloud Storage

MVP облачного хранилища: веб-интерфейс, загрузка и скачивание файлов (до 5 GB через S3 multipart), потоковый просмотр медиа (`Range 206`), статистика, тарифы и уведомления в Telegram и на Email.

## Сервисы

| Компонент | Стек | Порт | Назначение |
|---|---|---|---|
| `frontend/` | React 19, TypeScript, Vite | `5173` | Веб-интерфейс (также деплоится на GitHub Pages) |
| `storage-service/` | C++20, Drogon | `8082` | Авторизация, сессии, файлы, S3 multipart, стриминг, тарифы |
| `notification-service/` | C++20, Drogon | `8081` | Отправка уведомлений в Telegram и по SMTP |
| `cloud-storage-core/` | Java 21 | `8080` | Сервис пользователей, тарифов и базовой схемы БД |
| `rustfs` | RustFS (S3) | `9000` / `9001` | S3-хранилище и веб-консоль (`rustfsadmin` / `rustfsadmin`) |
| `tunnel` | Cloudflare Tunnel | — | Публичный HTTPS-туннель до `storage-service:8082` |
| PostgreSQL 16 | PostgreSQL (на хосте) | `5432` | Основная БД (`cloud_storage`, пользователь `cloud`) |

## Быстрый старт (macOS)

1. Скопируйте конфиг и при необходимости заполните токены (Telegram / SMTP):

```bash
cp .env.example .env
```

2. Запустите локальный PostgreSQL:

```bash
brew services start postgresql@16
```

3. Поднимите инфраструктуру и бэкенд-сервисы в Docker:

```bash
docker compose up -d --build
```

4. Запустите фронтенд локально:

```bash
cd frontend
npm install
npm run dev
```

После запуска локальный интерфейс доступен по адресу `http://localhost:5173`.

## Полезные команды

- Логи сервисов и статус контейнеров:
  ```bash
  docker compose ps
  docker compose logs -f storage-service
  ```
- Получить публичный HTTPS-адрес туннеля (для GitHub Pages переменной `VITE_API_URL` или входа с других устройств):
  ```bash
  docker logs hsse-tunnel
  ```
- Остановить контейнеры:
  ```bash
  docker compose down
  ```
