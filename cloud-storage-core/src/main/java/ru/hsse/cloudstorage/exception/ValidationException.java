package ru.hsse.cloudstorage.exception;

/** Данные запроса не прошли проверку (HTTP 400). */
public class ValidationException extends RuntimeException {

    public ValidationException(String message) {
        super(message);
    }
}
