package ru.hsse.cloudstorage.service;

import org.junit.jupiter.api.Test;
import org.junit.jupiter.params.ParameterizedTest;
import org.junit.jupiter.params.provider.ValueSource;
import ru.hsse.cloudstorage.dto.CreateUserRequest;
import ru.hsse.cloudstorage.dto.UpdateUserRequest;
import ru.hsse.cloudstorage.exception.ValidationException;

import static org.junit.jupiter.api.Assertions.assertDoesNotThrow;
import static org.junit.jupiter.api.Assertions.assertThrows;

class UserValidatorTest {

    private static final String PASSWORD = "secret-password";

    private CreateUserRequest request(String username, String email, String password,
                                      String phone, String telegram) {
        return new CreateUserRequest(username, email, password, phone, telegram);
    }

    @Test
    void acceptsFullValidRequest() {
        assertDoesNotThrow(() -> UserValidator.validate(
                request("gleb", "gleb@example.com", PASSWORD, "+79991234567", "@gleb_tg")));
    }

    @Test
    void acceptsRequestWithoutOptionalFields() {
        assertDoesNotThrow(() -> UserValidator.validate(
                request("gleb", "gleb@example.com", PASSWORD, null, null)));
    }

    @Test
    void rejectsNullRequest() {
        assertThrows(ValidationException.class, () -> UserValidator.validate((CreateUserRequest) null));
    }

    @ParameterizedTest
    @ValueSource(strings = {"", "   ", "ab", "this-username-is-definitely-longer-than-fifty-characters"})
    void rejectsBadUsername(String username) {
        assertThrows(ValidationException.class, () -> UserValidator.validate(
                request(username, "gleb@example.com", PASSWORD, null, null)));
    }

    @Test
    void rejectsMissingUsername() {
        assertThrows(ValidationException.class, () -> UserValidator.validate(
                request(null, "gleb@example.com", PASSWORD, null, null)));
    }

    @ParameterizedTest
    @ValueSource(strings = {"", "plain", "no-at.example.com", "a@b", "two@@example.com", "space in@example.com"})
    void rejectsBadEmail(String email) {
        assertThrows(ValidationException.class, () -> UserValidator.validate(
                request("gleb", email, PASSWORD, null, null)));
    }

    @ParameterizedTest
    @ValueSource(strings = {"", "short", "1234567"})
    void rejectsBadPassword(String password) {
        assertThrows(ValidationException.class, () -> UserValidator.validate(
                request("gleb", "gleb@example.com", password, null, null)));
    }

    @Test
    void rejectsMissingPassword() {
        assertThrows(ValidationException.class, () -> UserValidator.validate(
                request("gleb", "gleb@example.com", null, null, null)));
    }

    @ParameterizedTest
    @ValueSource(strings = {"12345", "phone", "+7 999 123 45 67", "++79991234567"})
    void rejectsBadPhone(String phone) {
        assertThrows(ValidationException.class, () -> UserValidator.validate(
                request("gleb", "gleb@example.com", PASSWORD, phone, null)));
    }

    @ParameterizedTest
    @ValueSource(strings = {"abc", "@abc", "with space", "кириллица"})
    void rejectsBadTelegram(String telegram) {
        assertThrows(ValidationException.class, () -> UserValidator.validate(
                request("gleb", "gleb@example.com", PASSWORD, null, telegram)));
    }

    @Test
    void updateAllowsMissingPassword() {
        assertDoesNotThrow(() -> UserValidator.validate(
                new UpdateUserRequest("gleb", "gleb@example.com", null, null, null)));
    }

    @Test
    void updateRejectsShortPassword() {
        assertThrows(ValidationException.class, () -> UserValidator.validate(
                new UpdateUserRequest("gleb", "gleb@example.com", "short", null, null)));
    }
}
