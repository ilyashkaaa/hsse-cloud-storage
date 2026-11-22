package ru.hsse.cloudstorage.dto;

import com.fasterxml.jackson.databind.DeserializationFeature;
import com.fasterxml.jackson.databind.JsonNode;
import com.fasterxml.jackson.databind.ObjectMapper;
import org.junit.jupiter.api.Test;
import ru.hsse.cloudstorage.model.User;

import java.time.Instant;
import java.util.Iterator;
import java.util.List;
import java.util.UUID;

import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertFalse;

class DtoTest {

    private final ObjectMapper objectMapper = new ObjectMapper()
            .configure(DeserializationFeature.FAIL_ON_UNKNOWN_PROPERTIES, false);

    private List<String> fieldNames(JsonNode node) {
        Iterator<String> names = node.fieldNames();
        List<String> result = new java.util.ArrayList<>();
        names.forEachRemaining(result::add);
        return result;
    }

    @Test
    void notificationEventJsonMatchesContract() throws Exception {
        NotificationEvent event = new NotificationEvent(
                "evt_123",
                NotificationEvent.USER_REGISTERED,
                "2026-11-20T12:00:00Z",
                new NotificationEvent.UserInfo("usr_1", "user@example.com", "gleb_tg"),
                new NotificationEvent.EventInfo("0 GB", "15.0 GB"));

        JsonNode json = objectMapper.readTree(objectMapper.writeValueAsString(event));

        assertEquals(List.of("eventId", "eventType", "timestamp", "user", "event_info"), fieldNames(json));
        assertEquals(List.of("userId", "email", "tg_chat"), fieldNames(json.get("user")));
        assertEquals(List.of("actual_size", "max_size"), fieldNames(json.get("event_info")));
        assertEquals("user_registered", json.get("eventType").asText());
        assertEquals("gleb_tg", json.get("user").get("tg_chat").asText());
        assertEquals("15.0 GB", json.get("event_info").get("max_size").asText());
    }

    @Test
    void createUserRequestIsReadFromJson() throws Exception {
        String json = """
                {"username":"gleb","email":"gleb@example.com","password":"secret-password",
                 "phoneNumber":"+79991234567","telegramUsername":"gleb_tg","unknownField":1}
                """;

        CreateUserRequest request = objectMapper.readValue(json, CreateUserRequest.class);

        assertEquals("gleb", request.username());
        assertEquals("gleb@example.com", request.email());
        assertEquals("secret-password", request.password());
        assertEquals("+79991234567", request.phoneNumber());
        assertEquals("gleb_tg", request.telegramUsername());
    }

    @Test
    void requestToStringHidesPassword() {
        CreateUserRequest create = new CreateUserRequest("gleb", "gleb@example.com", "secret-password", null, null);
        UpdateUserRequest update = new UpdateUserRequest("gleb", "gleb@example.com", "secret-password", null, null);

        assertFalse(create.toString().contains("secret-password"));
        assertFalse(update.toString().contains("secret-password"));
    }

    @Test
    void userResponseHasNoPasswordHash() throws Exception {
        User user = new User(UUID.randomUUID(), UUID.randomUUID(), "gleb", "gleb@example.com",
                "pbkdf2$1$salt$hash", "+79991234567", "gleb_tg", Instant.parse("2026-11-20T12:00:00Z"));

        String json = objectMapper.writeValueAsString(UserResponse.from(user));

        assertFalse(json.contains("pbkdf2"));
        assertFalse(json.contains("password"));
        assertFalse(user.toString().contains("pbkdf2"));
        assertEquals("2026-11-20T12:00:00Z", objectMapper.readTree(json).get("createdAt").asText());
    }

    @Test
    void pingResponseMatchesContract() throws Exception {
        assertEquals("{\"service\":\"CloudStorageCore (Java)\",\"status\":\"pong\"}",
                objectMapper.writeValueAsString(PingResponse.pong()));
    }
}
