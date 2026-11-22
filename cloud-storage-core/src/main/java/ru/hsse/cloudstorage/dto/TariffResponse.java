package ru.hsse.cloudstorage.dto;

import ru.hsse.cloudstorage.model.Tariff;

public record TariffResponse(String id, String name, long maxData, int price, int countUser) {

    public static TariffResponse from(Tariff tariff) {
        return new TariffResponse(
                tariff.id().toString(),
                tariff.name(),
                tariff.maxData(),
                tariff.price(),
                tariff.countUser());
    }
}
