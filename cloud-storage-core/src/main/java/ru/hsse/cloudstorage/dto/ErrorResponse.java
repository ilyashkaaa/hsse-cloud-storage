package ru.hsse.cloudstorage.dto;

/** Единый формат ошибки: короткий код и понятное сообщение. */
public record ErrorResponse(String error, String message) {
}
