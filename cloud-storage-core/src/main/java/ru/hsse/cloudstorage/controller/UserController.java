package ru.hsse.cloudstorage.controller;

import ru.hsse.cloudstorage.dto.ApiResponse;
import ru.hsse.cloudstorage.dto.CreateUserRequest;
import ru.hsse.cloudstorage.dto.DeleteResponse;
import ru.hsse.cloudstorage.dto.UpdateUserRequest;
import ru.hsse.cloudstorage.exception.ValidationException;
import ru.hsse.cloudstorage.service.UserService;
import com.fasterxml.jackson.core.JsonProcessingException;
import com.fasterxml.jackson.databind.ObjectMapper;

import java.util.UUID;

/**
 * Переводит "сырые" данные запроса (строка JSON, id из пути) в DTO,
 * вызывает сервис и выбирает HTTP-статус успешного ответа.
 */
public class UserController {

    private final UserService userService;
    private final ObjectMapper objectMapper;

    public UserController(UserService userService, ObjectMapper objectMapper) {
        this.userService = userService;
        this.objectMapper = objectMapper;
    }

    public ApiResponse create(String body) {
        CreateUserRequest request = parseBody(body, CreateUserRequest.class);
        return ApiResponse.created(userService.register(request));
    }

    public ApiResponse getById(String id) {
        return ApiResponse.ok(userService.getById(parseId(id)));
    }

    public ApiResponse getAll() {
        return ApiResponse.ok(userService.getAll());
    }

    public ApiResponse update(String id, String body) {
        UUID userId = parseId(id);
        UpdateUserRequest request = parseBody(body, UpdateUserRequest.class);
        return ApiResponse.ok(userService.update(userId, request));
    }

    public ApiResponse delete(String id) {
        UUID userId = parseId(id);
        userService.delete(userId);
        return ApiResponse.ok(DeleteResponse.deleted(userId.toString()));
    }

    private <T> T parseBody(String body, Class<T> type) {
        if (body == null || body.isBlank()) {
            throw new ValidationException("Тело запроса пустое");
        }
        try {
            T value = objectMapper.readValue(body, type);
            if (value == null) {
                throw new ValidationException("Тело запроса пустое");
            }
            return value;
        } catch (JsonProcessingException e) {
            throw new ValidationException("Некорректный JSON в теле запроса");
        }
    }

    private UUID parseId(String id) {
        try {
            return UUID.fromString(id);
        } catch (IllegalArgumentException e) {
            throw new ValidationException("id должен быть в формате UUID");
        }
    }
}
