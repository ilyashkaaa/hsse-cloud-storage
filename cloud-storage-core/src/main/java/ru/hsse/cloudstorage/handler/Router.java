package ru.hsse.cloudstorage.handler;

import ru.hsse.cloudstorage.controller.TariffController;
import ru.hsse.cloudstorage.controller.UserController;
import ru.hsse.cloudstorage.dto.ApiResponse;
import ru.hsse.cloudstorage.dto.PingResponse;
import ru.hsse.cloudstorage.exception.EmailAlreadyExistsException;
import ru.hsse.cloudstorage.exception.NotFoundException;
import ru.hsse.cloudstorage.exception.ValidationException;
import org.slf4j.Logger;
import org.slf4j.LoggerFactory;

/**
 * Решает, какой метод контроллера вызвать по HTTP-методу и пути,
 * и превращает исключения в ответы с нужным статус-кодом.
 */
public class Router {

    private static final Logger log = LoggerFactory.getLogger(Router.class);

    private static final String USERS = "/api/v1/users";
    private static final String TARIFFS = "/api/v1/tariffs";

    private final UserController userController;
    private final TariffController tariffController;

    public Router(UserController userController, TariffController tariffController) {
        this.userController = userController;
        this.tariffController = tariffController;
    }

    public ApiResponse route(String method, String path, String body) {
        try {
            return dispatch(method, stripTrailingSlash(path), body);
        } catch (ValidationException e) {
            return ApiResponse.error(400, "bad_request", e.getMessage());
        } catch (NotFoundException e) {
            return ApiResponse.error(404, "not_found", e.getMessage());
        } catch (EmailAlreadyExistsException e) {
            return ApiResponse.error(409, "conflict", e.getMessage());
        } catch (Exception e) {
            log.error("Необработанная ошибка на {} {}", method, path, e);
            return ApiResponse.error(500, "internal_error", "Внутренняя ошибка сервера");
        }
    }

    private ApiResponse dispatch(String method, String path, String body) {
        if (path.equals("/ping")) {
            return method.equals("GET") ? ApiResponse.ok(PingResponse.pong()) : methodNotAllowed();
        }
        if (path.equals(TARIFFS)) {
            return method.equals("GET") ? tariffController.getAll() : methodNotAllowed();
        }
        if (path.equals(USERS)) {
            return switch (method) {
                case "POST" -> userController.create(body);
                case "GET" -> userController.getAll();
                default -> methodNotAllowed();
            };
        }
        if (path.startsWith(USERS + "/")) {
            String id = path.substring(USERS.length() + 1);
            return switch (method) {
                case "GET" -> userController.getById(id);
                case "PUT" -> userController.update(id, body);
                case "DELETE" -> userController.delete(id);
                default -> methodNotAllowed();
            };
        }
        return ApiResponse.error(404, "not_found", "Нет такого адреса: " + path);
    }

    private ApiResponse methodNotAllowed() {
        return ApiResponse.error(405, "method_not_allowed", "Метод не поддерживается для этого адреса");
    }

    private String stripTrailingSlash(String path) {
        return path.length() > 1 && path.endsWith("/") ? path.substring(0, path.length() - 1) : path;
    }
}
