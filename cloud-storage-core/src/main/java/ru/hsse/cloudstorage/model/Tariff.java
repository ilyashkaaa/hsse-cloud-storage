package ru.hsse.cloudstorage.model;

import java.util.UUID;

/** Тарифный план (таблица tariff). maxData - лимит в байтах. */
public record Tariff(UUID id, String name, long maxData, int price, int countUser) {
}
