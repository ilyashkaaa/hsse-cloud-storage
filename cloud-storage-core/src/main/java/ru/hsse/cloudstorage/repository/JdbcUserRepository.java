package ru.hsse.cloudstorage.repository;

import ru.hsse.cloudstorage.exception.DataAccessException;
import ru.hsse.cloudstorage.exception.EmailAlreadyExistsException;
import ru.hsse.cloudstorage.model.User;

import javax.sql.DataSource;
import java.sql.Connection;
import java.sql.PreparedStatement;
import java.sql.ResultSet;
import java.sql.SQLException;
import java.sql.Timestamp;
import java.util.ArrayList;
import java.util.List;
import java.util.Optional;
import java.util.UUID;

/**
 * Работа с таблицей users через JDBC.
 * Все значения подставляются через "?" (PreparedStatement), SQL из строк не склеиваем.
 */
public class JdbcUserRepository implements UserRepository {

    /** Код PostgreSQL для нарушения UNIQUE-ограничения. */
    private static final String UNIQUE_VIOLATION = "23505";

    private static final String COLUMNS =
            "id, tariff_id, username, email, password_hash, phone_number, telegram_username, created_at";

    private static final String INSERT =
            "INSERT INTO users (" + COLUMNS + ") VALUES (?, ?, ?, ?, ?, ?, ?, ?)";
    private static final String SELECT_BY_ID = "SELECT " + COLUMNS + " FROM users WHERE id = ?";
    private static final String SELECT_BY_EMAIL = "SELECT " + COLUMNS + " FROM users WHERE email = ?";
    private static final String SELECT_ALL = "SELECT " + COLUMNS + " FROM users ORDER BY created_at";
    private static final String UPDATE =
            "UPDATE users SET username = ?, email = ?, password_hash = ?, phone_number = ?, "
                    + "telegram_username = ? WHERE id = ?";
    private static final String DELETE = "DELETE FROM users WHERE id = ?";

    private final DataSource dataSource;

    public JdbcUserRepository(DataSource dataSource) {
        this.dataSource = dataSource;
    }

    @Override
    public void save(User user) {
        try (Connection connection = dataSource.getConnection();
             PreparedStatement statement = connection.prepareStatement(INSERT)) {
            statement.setObject(1, user.id());
            statement.setObject(2, user.tariffId());
            statement.setString(3, user.username());
            statement.setString(4, user.email());
            statement.setString(5, user.passwordHash());
            statement.setString(6, user.phoneNumber());
            statement.setString(7, user.telegramUsername());
            statement.setTimestamp(8, Timestamp.from(user.createdAt()));
            statement.executeUpdate();
        } catch (SQLException e) {
            throw translate(e, "Не удалось сохранить пользователя");
        }
    }

    @Override
    public Optional<User> findById(UUID id) {
        try (Connection connection = dataSource.getConnection();
             PreparedStatement statement = connection.prepareStatement(SELECT_BY_ID)) {
            statement.setObject(1, id);
            return readOne(statement);
        } catch (SQLException e) {
            throw translate(e, "Не удалось найти пользователя по id");
        }
    }

    @Override
    public Optional<User> findByEmail(String email) {
        try (Connection connection = dataSource.getConnection();
             PreparedStatement statement = connection.prepareStatement(SELECT_BY_EMAIL)) {
            statement.setString(1, email);
            return readOne(statement);
        } catch (SQLException e) {
            throw translate(e, "Не удалось найти пользователя по email");
        }
    }

    @Override
    public List<User> findAll() {
        try (Connection connection = dataSource.getConnection();
             PreparedStatement statement = connection.prepareStatement(SELECT_ALL);
             ResultSet resultSet = statement.executeQuery()) {
            List<User> users = new ArrayList<>();
            while (resultSet.next()) {
                users.add(mapRow(resultSet));
            }
            return users;
        } catch (SQLException e) {
            throw translate(e, "Не удалось получить список пользователей");
        }
    }

    @Override
    public boolean update(User user) {
        try (Connection connection = dataSource.getConnection();
             PreparedStatement statement = connection.prepareStatement(UPDATE)) {
            statement.setString(1, user.username());
            statement.setString(2, user.email());
            statement.setString(3, user.passwordHash());
            statement.setString(4, user.phoneNumber());
            statement.setString(5, user.telegramUsername());
            statement.setObject(6, user.id());
            return statement.executeUpdate() == 1;
        } catch (SQLException e) {
            throw translate(e, "Не удалось обновить пользователя");
        }
    }

    @Override
    public boolean deleteById(UUID id) {
        try (Connection connection = dataSource.getConnection();
             PreparedStatement statement = connection.prepareStatement(DELETE)) {
            statement.setObject(1, id);
            return statement.executeUpdate() == 1;
        } catch (SQLException e) {
            throw translate(e, "Не удалось удалить пользователя");
        }
    }

    private Optional<User> readOne(PreparedStatement statement) throws SQLException {
        try (ResultSet resultSet = statement.executeQuery()) {
            return resultSet.next() ? Optional.of(mapRow(resultSet)) : Optional.empty();
        }
    }

    private User mapRow(ResultSet resultSet) throws SQLException {
        return new User(
                resultSet.getObject("id", UUID.class),
                resultSet.getObject("tariff_id", UUID.class),
                resultSet.getString("username"),
                resultSet.getString("email"),
                resultSet.getString("password_hash"),
                resultSet.getString("phone_number"),
                resultSet.getString("telegram_username"),
                resultSet.getTimestamp("created_at").toInstant());
    }

    private RuntimeException translate(SQLException e, String message) {
        if (UNIQUE_VIOLATION.equals(e.getSQLState())) {
            return new EmailAlreadyExistsException("Пользователь с таким email уже существует");
        }
        return new DataAccessException(message, e);
    }
}
