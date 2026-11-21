package ru.hsse.cloudstorage.exception;

/** Пользователь с таким email уже есть (HTTP 409). */
public class EmailAlreadyExistsException extends RuntimeException {

    public EmailAlreadyExistsException(String message) {
        super(message);
    }
}
