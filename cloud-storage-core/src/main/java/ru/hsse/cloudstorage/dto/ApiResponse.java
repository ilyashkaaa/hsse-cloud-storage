package ru.hsse.cloudstorage.dto;

/** Ответ контроллера: HTTP-статус и объект, который хендлер превратит в JSON. */
public record ApiResponse(int status, Object body) {

    public static ApiResponse ok(Object body) {
        return new ApiResponse(200, body);
    }

    public static ApiResponse created(Object body) {
        return new ApiResponse(201, body);
    }

    public static ApiResponse error(int status, String error, String message) {
        return new ApiResponse(status, new ErrorResponse(error, message));
    }
}
