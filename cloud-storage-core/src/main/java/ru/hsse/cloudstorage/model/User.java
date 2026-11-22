package ru.hsse.cloudstorage.model;

import java.time.Instant;
import java.util.UUID;

/** Пользователь в том виде, в каком он лежит в таблице users. */
public record User(
        UUID id,
        UUID tariffId,
        String username,
        String email,
        String passwordHash,
        String phoneNumber,
        String telegramUsername,
        Instant createdAt) {

    /** Хеш пароля не должен попадать в логи, поэтому не печатаем его. */
    @Override
    public String toString() {
        return "User{id=" + id + ", username=" + username + ", email=" + email + "}";
    }
}
