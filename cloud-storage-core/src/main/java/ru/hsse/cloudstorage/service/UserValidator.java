package ru.hsse.cloudstorage.service;

import ru.hsse.cloudstorage.dto.CreateUserRequest;
import ru.hsse.cloudstorage.dto.UpdateUserRequest;
import ru.hsse.cloudstorage.exception.ValidationException;

import java.util.regex.Pattern;

/** Проверка входных данных пользователя. При ошибке бросает ValidationException. */
public final class UserValidator {

    private static final Pattern EMAIL = Pattern.compile("^[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\\.[A-Za-z]{2,}$");
    private static final Pattern PHONE = Pattern.compile("^\\+?[0-9]{10,15}$");
    private static final Pattern TELEGRAM = Pattern.compile("^@?[A-Za-z0-9_]{5,32}$");

    private static final int USERNAME_MIN = 3;
    private static final int USERNAME_MAX = 50;
    private static final int EMAIL_MAX = 255;
    private static final int PASSWORD_MIN = 8;
    private static final int PASSWORD_MAX = 128;

    private UserValidator() {
    }

    public static void validate(CreateUserRequest request) {
        if (request == null) {
            throw new ValidationException("Тело запроса пустое");
        }
        validateUsername(request.username());
        validateEmail(request.email());
        validatePassword(request.password());
        validatePhone(request.phoneNumber());
        validateTelegram(request.telegramUsername());
    }

    public static void validate(UpdateUserRequest request) {
        if (request == null) {
            throw new ValidationException("Тело запроса пустое");
        }
        validateUsername(request.username());
        validateEmail(request.email());
        if (request.password() != null) {
            validatePassword(request.password());
        }
        validatePhone(request.phoneNumber());
        validateTelegram(request.telegramUsername());
    }

    private static void validateUsername(String username) {
        if (isBlank(username)) {
            throw new ValidationException("Поле username обязательно");
        }
        int length = username.trim().length();
        if (length < USERNAME_MIN || length > USERNAME_MAX) {
            throw new ValidationException(
                    "username должен быть от " + USERNAME_MIN + " до " + USERNAME_MAX + " символов");
        }
    }

    private static void validateEmail(String email) {
        if (isBlank(email)) {
            throw new ValidationException("Поле email обязательно");
        }
        String trimmed = email.trim();
        if (trimmed.length() > EMAIL_MAX || !EMAIL.matcher(trimmed).matches()) {
            throw new ValidationException("Некорректный email");
        }
    }

    private static void validatePassword(String password) {
        if (password == null || password.isEmpty()) {
            throw new ValidationException("Поле password обязательно");
        }
        if (password.length() < PASSWORD_MIN || password.length() > PASSWORD_MAX) {
            throw new ValidationException(
                    "password должен быть от " + PASSWORD_MIN + " до " + PASSWORD_MAX + " символов");
        }
    }

    private static void validatePhone(String phone) {
        if (!isBlank(phone) && !PHONE.matcher(phone.trim()).matches()) {
            throw new ValidationException("phoneNumber: ожидается 10-15 цифр, можно с + в начале");
        }
    }

    private static void validateTelegram(String telegram) {
        if (!isBlank(telegram) && !TELEGRAM.matcher(telegram.trim()).matches()) {
            throw new ValidationException("telegramUsername: 5-32 символа (латиница, цифры, _)");
        }
    }

    private static boolean isBlank(String value) {
        return value == null || value.isBlank();
    }
}
