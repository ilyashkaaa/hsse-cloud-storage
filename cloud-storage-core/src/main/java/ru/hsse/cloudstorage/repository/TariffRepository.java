package ru.hsse.cloudstorage.repository;

import ru.hsse.cloudstorage.model.Tariff;

import java.util.List;
import java.util.Optional;
import java.util.UUID;

public interface TariffRepository {

    Optional<Tariff> findById(UUID id);

    List<Tariff> findAll();
}
