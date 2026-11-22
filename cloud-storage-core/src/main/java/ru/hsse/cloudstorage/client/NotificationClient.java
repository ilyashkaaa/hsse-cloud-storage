package ru.hsse.cloudstorage.client;

import ru.hsse.cloudstorage.dto.NotificationEvent;

public interface NotificationClient {

    /**
     * Отправляет событие в NotificationService.
     * Никогда не бросает исключений: при любой ошибке возвращает false.
     */
    boolean send(NotificationEvent event);
}
