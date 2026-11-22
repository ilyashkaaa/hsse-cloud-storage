package ru.hsse.cloudstorage.handler;

import com.fasterxml.jackson.databind.ObjectMapper;
import org.junit.jupiter.api.BeforeEach;
import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.extension.ExtendWith;
import org.mockito.Mock;
import org.mockito.junit.jupiter.MockitoExtension;
import ru.hsse.cloudstorage.controller.TariffController;
import ru.hsse.cloudstorage.controller.UserController;
import ru.hsse.cloudstorage.dto.ApiResponse;
import ru.hsse.cloudstorage.dto.CreateUserRequest;
import ru.hsse.cloudstorage.dto.ErrorResponse;
import ru.hsse.cloudstorage.dto.PingResponse;
import ru.hsse.cloudstorage.dto.UserResponse;
import ru.hsse.cloudstorage.exception.EmailAlreadyExistsException;
import ru.hsse.cloudstorage.exception.NotFoundException;
import ru.hsse.cloudstorage.service.TariffService;
import ru.hsse.cloudstorage.service.UserService;

import java.util.List;
import java.util.UUID;

import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertInstanceOf;
import static org.mockito.ArgumentMatchers.any;
import static org.mockito.Mockito.verify;
import static org.mockito.Mockito.when;

/** Проверяет связку Router + Controller: какой путь куда ведёт и какой статус возвращается. */
@ExtendWith(MockitoExtension.class)
class RouterTest {

    private static final String VALID_BODY =
            "{\"username\":\"gleb\",\"email\":\"gleb@example.com\",\"password\":\"secret-password\"}";

    @Mock
    private UserService userService;
    @Mock
    private TariffService tariffService;

    private Router router;

    @BeforeEach
    void setUp() {
        ObjectMapper objectMapper = new ObjectMapper();
        router = new Router(new UserController(userService, objectMapper), new TariffController(tariffService));
    }

    private UserResponse sampleUser(UUID id) {
        return new UserResponse(id.toString(), "gleb", "gleb@example.com", null, null,
                UserService.DEFAULT_TARIFF_ID.toString(), "2026-11-20T12:00:00Z");
    }

    @Test
    void pingReturnsPong() {
        ApiResponse response = router.route("GET", "/ping", "");

        assertEquals(200, response.status());
        assertEquals(PingResponse.pong(), response.body());
    }

    @Test
    void createReturns201() {
        when(userService.register(any(CreateUserRequest.class))).thenReturn(sampleUser(UUID.randomUUID()));

        ApiResponse response = router.route("POST", "/api/v1/users", VALID_BODY);

        assertEquals(201, response.status());
        assertInstanceOf(UserResponse.class, response.body());
    }

    @Test
    void brokenJsonReturns400() {
        ApiResponse response = router.route("POST", "/api/v1/users", "{not json");

        assertEquals(400, response.status());
        assertInstanceOf(ErrorResponse.class, response.body());
    }

    @Test
    void emptyBodyReturns400() {
        assertEquals(400, router.route("POST", "/api/v1/users", "").status());
    }

    @Test
    void badUuidReturns400() {
        assertEquals(400, router.route("GET", "/api/v1/users/42", "").status());
    }

    @Test
    void duplicateEmailReturns409() {
        when(userService.register(any())).thenThrow(new EmailAlreadyExistsException("занят"));

        assertEquals(409, router.route("POST", "/api/v1/users", VALID_BODY).status());
    }

    @Test
    void missingUserReturns404() {
        UUID id = UUID.randomUUID();
        when(userService.getById(id)).thenThrow(new NotFoundException("нет"));

        assertEquals(404, router.route("GET", "/api/v1/users/" + id, "").status());
    }

    @Test
    void unexpectedErrorReturns500WithoutDetails() {
        when(userService.getAll()).thenThrow(new IllegalStateException("секретные детали"));

        ApiResponse response = router.route("GET", "/api/v1/users", "");

        assertEquals(500, response.status());
        assertEquals("Внутренняя ошибка сервера", ((ErrorResponse) response.body()).message());
    }

    @Test
    void deleteReturns200AndCallsService() {
        UUID id = UUID.randomUUID();

        ApiResponse response = router.route("DELETE", "/api/v1/users/" + id, "");

        assertEquals(200, response.status());
        verify(userService).delete(id);
    }

    @Test
    void tariffsAreListed() {
        when(tariffService.getAll()).thenReturn(List.of());

        assertEquals(200, router.route("GET", "/api/v1/tariffs", "").status());
    }

    @Test
    void unknownPathReturns404() {
        assertEquals(404, router.route("GET", "/nope", "").status());
    }

    @Test
    void wrongMethodReturns405() {
        assertEquals(405, router.route("PATCH", "/api/v1/users", "").status());
    }
}
