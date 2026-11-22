package ru.hsse.cloudstorage.integration;

import com.fasterxml.jackson.databind.JsonNode;
import com.fasterxml.jackson.databind.ObjectMapper;
import com.sun.net.httpserver.HttpServer;
import org.junit.jupiter.api.AfterEach;
import org.junit.jupiter.api.BeforeEach;
import org.junit.jupiter.api.Test;
import ru.hsse.cloudstorage.client.HttpNotificationClient;
import ru.hsse.cloudstorage.controller.TariffController;
import ru.hsse.cloudstorage.controller.UserController;
import ru.hsse.cloudstorage.dto.ApiResponse;
import ru.hsse.cloudstorage.dto.PingResponse;
import ru.hsse.cloudstorage.dto.TariffResponse;
import ru.hsse.cloudstorage.dto.UserResponse;
import ru.hsse.cloudstorage.handler.Router;
import ru.hsse.cloudstorage.model.Tariff;
import ru.hsse.cloudstorage.model.User;
import ru.hsse.cloudstorage.repository.TariffRepository;
import ru.hsse.cloudstorage.repository.UserRepository;
import ru.hsse.cloudstorage.service.PasswordHasher;
import ru.hsse.cloudstorage.service.TariffService;
import ru.hsse.cloudstorage.service.UserService;

import java.io.IOException;
import java.net.InetSocketAddress;
import java.nio.charset.StandardCharsets;
import java.util.*;
import java.util.concurrent.ConcurrentHashMap;
import java.util.concurrent.atomic.AtomicReference;

import static org.junit.jupiter.api.Assertions.*;

/**
 * Сквозные интеграционные тесты жизненного цикла через CloudStorageCore:
 * регистрация пользователя -> проверка сохранения -> отправка события в NotificationService ->
 * получение тарифов -> обработка ошибок и дубликатов.
 */
class CoreIntegrationTest {

    private final ObjectMapper objectMapper = new ObjectMapper();
    private final AtomicReference<String> receivedNotificationBody = new AtomicReference<>();

    private HttpServer notificationMockServer;
    private Router router;
    private InMemoryUserRepository userRepository;

    @BeforeEach
    void setUp() throws IOException {
        // Поднимаем HTTP сервер для имитации NotificationService
        notificationMockServer = HttpServer.create(new InetSocketAddress("127.0.0.1", 0), 0);
        notificationMockServer.createContext("/api/v1/notification", exchange -> {
            String body = new String(exchange.getRequestBody().readAllBytes(), StandardCharsets.UTF_8);
            receivedNotificationBody.set(body);
            byte[] response = "{\"ok\":true,\"status\":\"success\"}".getBytes(StandardCharsets.UTF_8);
            exchange.getResponseHeaders().set("Content-Type", "application/json");
            exchange.sendResponseHeaders(200, response.length);
            exchange.getResponseBody().write(response);
            exchange.close();
        });
        notificationMockServer.start();

        String notificationUrl = "http://127.0.0.1:" + notificationMockServer.getAddress().getPort() + "/api/v1/notification";
        HttpNotificationClient notificationClient = new HttpNotificationClient(notificationUrl, objectMapper);

        userRepository = new InMemoryUserRepository();
        InMemoryTariffRepository tariffRepository = new InMemoryTariffRepository();

        PasswordHasher passwordHasher = new PasswordHasher();
        UserService userService = new UserService(userRepository, tariffRepository, passwordHasher, notificationClient);
        TariffService tariffService = new TariffService(tariffRepository);

        UserController userController = new UserController(userService, objectMapper);
        TariffController tariffController = new TariffController(tariffService);

        router = new Router(userController, tariffController);
    }

    @AfterEach
    void tearDown() {
        if (notificationMockServer != null) {
            notificationMockServer.stop(0);
        }
    }

    @Test
    void testCorePingHealthcheck() {
        ApiResponse response = router.route("GET", "/ping", "");
        assertEquals(200, response.status());
        assertEquals(PingResponse.pong(), response.body());
    }

    @Test
    void testCoreTariffList() {
        ApiResponse response = router.route("GET", "/api/v1/tariffs", "");
        assertEquals(200, response.status());
        List<?> tariffs = (List<?>) response.body();
        assertEquals(2, tariffs.size());
        TariffResponse first = (TariffResponse) tariffs.get(0);
        assertEquals("Free", first.name());
        assertEquals("15.0 GB", first.maxData());
    }

    @Test
    void testFullRegistrationFlowThroughCoreToNotificationService() throws Exception {
        String requestJson = """
            {
              "username": "ilyashka",
              "email": "ilyaskripnichenko2311@ya.ru",
              "password": "StrongPassword123",
              "phoneNumber": "+79991234567",
              "telegramUsername": "@hsse_cloud_storage_bot"
            }
            """;

        ApiResponse createResponse = router.route("POST", "/api/v1/users", requestJson);
        assertEquals(201, createResponse.status());

        UserResponse createdUser = (UserResponse) createResponse.body();
        assertNotNull(createdUser.id());
        assertEquals("ilyashka", createdUser.username());
        assertEquals("ilyaskripnichenko2311@ya.ru", createdUser.email());
        assertEquals("hsse_cloud_storage_bot", createdUser.telegramUsername());

        // 1. Проверяем получение созданного пользователя через Core GET
        ApiResponse getResponse = router.route("GET", "/api/v1/users/" + createdUser.id(), "");
        assertEquals(200, getResponse.status());
        UserResponse fetched = (UserResponse) getResponse.body();
        assertEquals(createdUser.id(), fetched.id());

        // 2. Проверяем, что событие user_registered было доставлено в NotificationService
        String notificationJson = receivedNotificationBody.get();
        assertNotNull(notificationJson, "NotificationService должен был получить событие");

        JsonNode eventNode = objectMapper.readTree(notificationJson);
        assertEquals("user_registered", eventNode.get("eventType").asText());
        assertEquals(createdUser.id(), eventNode.get("user").get("userId").asText());
        assertEquals("ilyaskripnichenko2311@ya.ru", eventNode.get("user").get("email").asText());
        assertEquals("hsse_cloud_storage_bot", eventNode.get("user").get("tg_chat").asText());
        assertEquals("0 GB", eventNode.get("event_info").get("actual_size").asText());
        assertEquals("15.0 GB", eventNode.get("event_info").get("max_size").asText());
    }

    @Test
    void testDuplicateEmailRegistrationReturnsConflict() {
        String requestJson = """
            {
              "username": "user1",
              "email": "duplicate@example.com",
              "password": "password123"
            }
            """;

        ApiResponse res1 = router.route("POST", "/api/v1/users", requestJson);
        assertEquals(201, res1.status());

        ApiResponse res2 = router.route("POST", "/api/v1/users", requestJson);
        assertEquals(409, res2.status());
    }

    @Test
    void testInvalidUserRegistrationReturnsBadRequest() {
        String invalidJson = """
            {
              "username": "u",
              "email": "not-an-email",
              "password": "123"
            }
            """;

        ApiResponse response = router.route("POST", "/api/v1/users", invalidJson);
        assertEquals(400, response.status());
        assertNull(receivedNotificationBody.get(), "При ошибке валидации уведомление не должно отправляться");
    }

    // --- Вспомогательные in-memory репозитории для автономных тестов без Testcontainers ---

    private static class InMemoryUserRepository implements UserRepository {
        private final Map<UUID, User> byId = new ConcurrentHashMap<>();
        private final Map<String, User> byEmail = new ConcurrentHashMap<>();

        @Override
        public void save(User user) {
            byId.put(user.id(), user);
            byEmail.put(user.email().toLowerCase(Locale.ROOT), user);
        }

        @Override
        public Optional<User> findById(UUID id) {
            return Optional.ofNullable(byId.get(id));
        }

        @Override
        public Optional<User> findByEmail(String email) {
            return Optional.ofNullable(byEmail.get(email.toLowerCase(Locale.ROOT)));
        }

        @Override
        public List<User> findAll() {
            return new ArrayList<>(byId.values());
        }

        @Override
        public boolean update(User user) {
            if (!byId.containsKey(user.id())) return false;
            byId.put(user.id(), user);
            byEmail.put(user.email().toLowerCase(Locale.ROOT), user);
            return true;
        }

        @Override
        public boolean deleteById(UUID id) {
            User removed = byId.remove(id);
            if (removed != null) {
                byEmail.remove(removed.email().toLowerCase(Locale.ROOT));
                return true;
            }
            return false;
        }
    }

    private static class InMemoryTariffRepository implements TariffRepository {
        private final Map<UUID, Tariff> tariffs = new HashMap<>();

        InMemoryTariffRepository() {
            tariffs.put(UserService.DEFAULT_TARIFF_ID,
                    new Tariff(UserService.DEFAULT_TARIFF_ID, "Free", 15L * 1024 * 1024 * 1024, 0, 1));
            tariffs.put(UUID.fromString("00000000-0000-0000-0000-000000000002"),
                    new Tariff(UUID.fromString("00000000-0000-0000-0000-000000000002"), "Pro", 100L * 1024 * 1024 * 1024, 299, 5));
        }

        @Override
        public Optional<Tariff> findById(UUID id) {
            return Optional.ofNullable(tariffs.get(id));
        }

        @Override
        public List<Tariff> findAll() {
            return new ArrayList<>(tariffs.values());
        }
    }
}
