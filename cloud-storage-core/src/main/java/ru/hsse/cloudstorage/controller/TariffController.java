package ru.hsse.cloudstorage.controller;

import ru.hsse.cloudstorage.dto.ApiResponse;
import ru.hsse.cloudstorage.service.TariffService;

public class TariffController {

    private final TariffService tariffService;

    public TariffController(TariffService tariffService) {
        this.tariffService = tariffService;
    }

    public ApiResponse getAll() {
        return ApiResponse.ok(tariffService.getAll());
    }
}
