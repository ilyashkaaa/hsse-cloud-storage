package ru.hsse.cloudstorage.dto;

/**
 * Тело запроса PUT /api/v1/users/{id}.
 * password можно не передавать - тогда пароль не меняется.
 */
public record UpdateUserRequest(
        String username,
        String email,
        String password,
        String phoneNumber,
        String telegramUsername) {

    @Override
    public String toString() {
        return "UpdateUserRequest{username=" + username + ", email=" + email + "}";
    }
}
