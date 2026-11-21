package ru.hsse.cloudstorage.client;

import com.fasterxml.jackson.databind.JsonNode;
import com.fasterxml.jackson.databind.ObjectMapper;
import com.sun.net.httpserver.HttpServer;
import org.junit.jupiter.api.AfterEach;
import org.junit.jupiter.api.BeforeEach;
import org.junit.jupiter.api.Test;
import ru.hsse.cloudstorage.dto.NotificationEvent;

import java.io.IOException;
import java.net.InetSocketAddress;
import java.nio.charset.StandardCharsets;
import java.util.concurrent.atomic.AtomicInteger;
import java.util.concurrent.atomic.AtomicReference;

import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertFalse;
import static org.junit.jupiter.api.Assertions.assertTrue;

/** Клиент проверяется на настоящем маленьком HTTP-сервере из JDK. */
class HttpNotificationClientTest {

    private final ObjectMapper objectMapper = new ObjectMapper();
    private final AtomicInteger statusToReturn = new AtomicInteger(200);
    private final AtomicReference<String> receivedBody = new AtomicReference<>();
    private final AtomicReference<String> receivedContentType = new AtomicReference<>();

    private HttpServer server;
    private String url;

    @BeforeEach
    void startServer() throws IOException {
        server = HttpServer.create(new InetSocketAddress("127.0.0.1", 0), 0);
        server.createContext("/api/v1/notification", exchange -> {
            receivedBody.set(new String(exchange.getRequestBody().readAllBytes(), StandardCharsets.UTF_8));
            receivedContentType.set(exchange.getRequestHeaders().getFirst("Content-Type"));
            byte[] response = "{\"ok\":true}".getBytes(StandardCharsets.UTF_8);
            exchange.sendResponseHeaders(statusToReturn.get(), response.length);
            exchange.getResponseBody().write(response);
            exchange.close();
        });
        server.start();
        url = "http://127.0.0.1:" + server.getAddress().getPort() + "/api/v1/notification";
    }

    @AfterEach
    void stopServer() {
        server.stop(0);
    }

    private NotificationEvent event() {
        return new NotificationEvent("evt_1", NotificationEvent.USER_REGISTERED, "2026-11-20T12:00:00Z",
                new NotificationEvent.UserInfo("usr_1", "user@example.com", ""),
                new NotificationEvent.EventInfo("0 GB", "15.0 GB"));
    }

    @Test
    void sendsJsonAndReturnsTrueOn200() throws Exception {
        boolean delivered = new HttpNotificationClient(url, objectMapper).send(event());

        assertTrue(delivered);
        assertEquals("application/json", receivedContentType.get());
        JsonNode json = objectMapper.readTree(receivedBody.get());
        assertEquals("evt_1", json.get("eventId").asText());
        assertEquals("", json.get("user").get("tg_chat").asText());
        assertEquals("0 GB", json.get("event_info").get("actual_size").asText());
    }

    @Test
    void returnsFalseOnServerError() {
        statusToReturn.set(500);

        assertFalse(new HttpNotificationClient(url, objectMapper).send(event()));
    }

    @Test
    void returnsFalseWhenServiceIsDown() {
        server.stop(0);

        assertFalse(new HttpNotificationClient(url, objectMapper).send(event()));
    }
}
