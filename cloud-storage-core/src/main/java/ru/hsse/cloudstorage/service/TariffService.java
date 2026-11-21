package ru.hsse.cloudstorage.service;

import ru.hsse.cloudstorage.dto.TariffResponse;
import ru.hsse.cloudstorage.repository.TariffRepository;

import java.util.List;

public class TariffService {

    private final TariffRepository tariffRepository;

    public TariffService(TariffRepository tariffRepository) {
        this.tariffRepository = tariffRepository;
    }

    public List<TariffResponse> getAll() {
        return tariffRepository.findAll().stream().map(TariffResponse::from).toList();
    }
}
