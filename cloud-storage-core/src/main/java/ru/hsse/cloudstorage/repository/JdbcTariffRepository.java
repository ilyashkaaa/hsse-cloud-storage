package ru.hsse.cloudstorage.repository;

import ru.hsse.cloudstorage.exception.DataAccessException;
import ru.hsse.cloudstorage.model.Tariff;

import javax.sql.DataSource;
import java.sql.Connection;
import java.sql.PreparedStatement;
import java.sql.ResultSet;
import java.sql.SQLException;
import java.util.ArrayList;
import java.util.List;
import java.util.Optional;
import java.util.UUID;

public class JdbcTariffRepository implements TariffRepository {

    private static final String SELECT_BY_ID =
            "SELECT id, name, max_data, price, count_user FROM tariff WHERE id = ?";
    private static final String SELECT_ALL =
            "SELECT id, name, max_data, price, count_user FROM tariff ORDER BY price";

    private final DataSource dataSource;

    public JdbcTariffRepository(DataSource dataSource) {
        this.dataSource = dataSource;
    }

    @Override
    public Optional<Tariff> findById(UUID id) {
        try (Connection connection = dataSource.getConnection();
             PreparedStatement statement = connection.prepareStatement(SELECT_BY_ID)) {
            statement.setObject(1, id);
            try (ResultSet resultSet = statement.executeQuery()) {
                return resultSet.next() ? Optional.of(mapRow(resultSet)) : Optional.empty();
            }
        } catch (SQLException e) {
            throw new DataAccessException("Не удалось найти тариф", e);
        }
    }

    @Override
    public List<Tariff> findAll() {
        try (Connection connection = dataSource.getConnection();
             PreparedStatement statement = connection.prepareStatement(SELECT_ALL);
             ResultSet resultSet = statement.executeQuery()) {
            List<Tariff> tariffs = new ArrayList<>();
            while (resultSet.next()) {
                tariffs.add(mapRow(resultSet));
            }
            return tariffs;
        } catch (SQLException e) {
            throw new DataAccessException("Не удалось получить список тарифов", e);
        }
    }

    private Tariff mapRow(ResultSet resultSet) throws SQLException {
        return new Tariff(
                resultSet.getObject("id", UUID.class),
                resultSet.getString("name"),
                resultSet.getLong("max_data"),
                resultSet.getInt("price"),
                resultSet.getInt("count_user"));
    }
}
