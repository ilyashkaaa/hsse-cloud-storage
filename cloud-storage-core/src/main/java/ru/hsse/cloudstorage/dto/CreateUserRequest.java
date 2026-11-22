package ru.hsse.cloudstorage.dto;

/** Тело запроса POST /api/v1/users. */
public record CreateUserRequest(
        String username,
        String email,
        String password,
        String phoneNumber,
        String telegramUsername) {

    /** Пароль не должен попадать в логи. */
    @Override
    public String toString() {
        return "CreateUserRequest{username=" + username + ", email=" + email + "}";
    }
}
