-- Схема БД CloudStorageCore. Выполняется один раз при первом старте postgres
-- (файл смонтирован в /docker-entrypoint-initdb.d).

CREATE TABLE IF NOT EXISTS tariff (
    id         UUID PRIMARY KEY,
    name       VARCHAR(100) NOT NULL UNIQUE,
    max_data   BIGINT       NOT NULL,   -- лимит хранилища в байтах
    price      INT          NOT NULL,   -- цена в рублях за месяц
    count_user INT          NOT NULL    -- сколько пользователей может быть на тарифе
);

CREATE TABLE IF NOT EXISTS users (
    id                UUID PRIMARY KEY,
    tariff_id         UUID         NOT NULL REFERENCES tariff (id),
    username          VARCHAR(50)  NOT NULL,
    email             VARCHAR(255) NOT NULL UNIQUE,
    password_hash     VARCHAR(255) NOT NULL,
    phone_number      VARCHAR(20),
    telegram_username VARCHAR(64),
    created_at        TIMESTAMPTZ  NOT NULL DEFAULT now()
);

CREATE TABLE IF NOT EXISTS file (
    id        UUID PRIMARY KEY,
    name      VARCHAR(255) NOT NULL,
    size      BIGINT       NOT NULL,
    owner_id  UUID         NOT NULL REFERENCES users (id) ON DELETE CASCADE,
    folder_id UUID                   -- NULL = файл лежит в корне
);

CREATE TABLE IF NOT EXISTS folders (
    id         UUID         PRIMARY KEY,
    user_id    UUID         NOT NULL REFERENCES users (id) ON DELETE CASCADE,
    parent_id  UUID         REFERENCES folders (id) ON DELETE CASCADE,
    name       VARCHAR(255) NOT NULL,
    created_at TIMESTAMPTZ  NOT NULL DEFAULT now(),
    deleted_at TIMESTAMPTZ
);

CREATE TABLE IF NOT EXISTS storage_metadata (
    id           UUID          PRIMARY KEY,
    user_id      UUID          NOT NULL REFERENCES users (id) ON DELETE CASCADE,
    folder_id    UUID          REFERENCES folders (id) ON DELETE SET NULL,
    file_name    VARCHAR(255)  NOT NULL,
    content_type VARCHAR(255)  NOT NULL DEFAULT 'application/octet-stream',
    bucket       VARCHAR(255)  NOT NULL,
    object_key   VARCHAR(1024) NOT NULL,
    status       VARCHAR(32)   NOT NULL,
    size_byte    BIGINT        NOT NULL,
    created_at   TIMESTAMPTZ   NOT NULL DEFAULT now(),
    updated_at   TIMESTAMPTZ   NOT NULL DEFAULT now(),
    deleted_at   TIMESTAMPTZ
);

-- Тарифы по умолчанию. Первый (Free) получает каждый новый пользователь.
INSERT INTO tariff (id, name, max_data, price, count_user)
VALUES ('00000000-0000-0000-0000-000000000001', 'Free', 16106127360, 0, 1),
       ('00000000-0000-0000-0000-000000000002', 'Pro', 107374182400, 299, 5)
ON CONFLICT (id) DO NOTHING;
