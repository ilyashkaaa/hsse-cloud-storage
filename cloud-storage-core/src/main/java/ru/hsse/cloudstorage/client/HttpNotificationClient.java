package ru.hsse.cloudstorage.client;

import ru.hsse.cloudstorage.dto.NotificationEvent;
import com.fasterxml.jackson.databind.ObjectMapper;
import org.slf4j.Logger;
import org.slf4j.LoggerFactory;

import java.io.IOException;
import java.net.URI;
import java.net.http.HttpClient;
import java.net.http.HttpRequest;
import java.net.http.HttpResponse;
import java.time.Duration;

/** Шлёт событие POST-запросом с JSON. Таймауты короткие, чтобы регистрация не зависала. */
public class HttpNotificationClient implements NotificationClient {

    private static final Logger log = LoggerFactory.getLogger(HttpNotificationClient.class);

    private static final Duration CONNECT_TIMEOUT = Duration.ofSeconds(2);
    private static final Duration REQUEST_TIMEOUT = Duration.ofSeconds(3);

    private final HttpClient httpClient;
    private final ObjectMapper objectMapper;
    private final URI notificationUri;

    public HttpNotificationClient(String notificationUrl, ObjectMapper objectMapper) {
        this.httpClient = HttpClient.newBuilder().connectTimeout(CONNECT_TIMEOUT).build();
        this.objectMapper = objectMapper;
        this.notificationUri = URI.create(notificationUrl);
    }

    @Override
    public boolean send(NotificationEvent event) {
        try {
            HttpRequest request = HttpRequest.newBuilder(notificationUri)
                    .timeout(REQUEST_TIMEOUT)
                    .header("Content-Type", "application/json")
                    .POST(HttpRequest.BodyPublishers.ofString(objectMapper.writeValueAsString(event)))
                    .build();
            HttpResponse<String> response = httpClient.send(request, HttpResponse.BodyHandlers.ofString());
            if (response.statusCode() / 100 == 2) {
                log.debug("NotificationService принял событие {}", event.eventId());
                return true;
            }
            log.warn("NotificationService ответил {} на событие {}", response.statusCode(), event.eventId());
            return false;
        } catch (IOException e) {
            log.warn("NotificationService недоступен, событие {} не доставлено: {}", event.eventId(), e.toString());
            return false;
        } catch (InterruptedException e) {
            Thread.currentThread().interrupt();
            log.warn("Отправка события {} прервана", event.eventId());
            return false;
        }
    }
}
