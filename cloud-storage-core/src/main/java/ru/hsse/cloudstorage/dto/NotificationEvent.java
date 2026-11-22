package ru.hsse.cloudstorage.dto;

import com.fasterxml.jackson.annotation.JsonProperty;

/**
 * Событие для NotificationService. Имена полей в JSON строго по контракту из README:
 * eventId, eventType, timestamp, user{userId, email, tg_chat}, event_info{actual_size, max_size}.
 */
public record NotificationEvent(
        String eventId,
        String eventType,
        String timestamp,
        UserInfo user,
        @JsonProperty("event_info") EventInfo eventInfo) {

    public static final String USER_REGISTERED = "user_registered";

    public record UserInfo(
            String userId,
            String email,
            @JsonProperty("tg_chat") String tgChat) {
    }

    public record EventInfo(
            @JsonProperty("actual_size") String actualSize,
            @JsonProperty("max_size") String maxSize) {
    }
}
