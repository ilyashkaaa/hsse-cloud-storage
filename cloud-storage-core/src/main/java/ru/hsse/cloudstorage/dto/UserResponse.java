package ru.hsse.cloudstorage.dto;

import ru.hsse.cloudstorage.model.User;

/** То, что отдаём клиенту о пользователе. Хеша пароля здесь нет специально. */
public record UserResponse(
        String id,
        String username,
        String email,
        String phoneNumber,
        String telegramUsername,
        String tariffId,
        String createdAt) {

    public static UserResponse from(User user) {
        return new UserResponse(
                user.id().toString(),
                user.username(),
                user.email(),
                user.phoneNumber(),
                user.telegramUsername(),
                user.tariffId().toString(),
                user.createdAt().toString());
    }
}
