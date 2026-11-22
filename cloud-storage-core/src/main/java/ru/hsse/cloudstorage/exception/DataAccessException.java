package ru.hsse.cloudstorage.exception;

/** Ошибка при работе с базой данных (HTTP 500). */
public class DataAccessException extends RuntimeException {

    public DataAccessException(String message, Throwable cause) {
        super(message, cause);
    }
}
