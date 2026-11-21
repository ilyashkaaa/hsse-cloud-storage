package ru.hsse.cloudstorage.repository;

import com.zaxxer.hikari.HikariDataSource;
import org.junit.jupiter.api.AfterAll;
import org.junit.jupiter.api.BeforeAll;
import org.junit.jupiter.api.BeforeEach;
import org.junit.jupiter.api.Test;
import org.testcontainers.junit.jupiter.Container;
import org.testcontainers.junit.jupiter.Testcontainers;
import org.testcontainers.postgresql.PostgreSQLContainer;
import ru.hsse.cloudstorage.exception.EmailAlreadyExistsException;
import ru.hsse.cloudstorage.model.Tariff;
import ru.hsse.cloudstorage.model.User;
import ru.hsse.cloudstorage.service.UserService;

import java.sql.Connection;
import java.sql.Statement;
import java.time.Instant;
import java.time.temporal.ChronoUnit;
import java.util.List;
import java.util.Optional;
import java.util.UUID;

import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertFalse;
import static org.junit.jupiter.api.Assertions.assertThrows;
import static org.junit.jupiter.api.Assertions.assertTrue;

/**
 * Интеграционный тест: настоящий PostgreSQL 16 в Docker (Testcontainers) и наша schema.sql.
 * Если Docker не запущен, тест пропускается, а не падает.
 */
@Testcontainers(disabledWithoutDocker = true)
class JdbcUserRepositoryTest {

    @Container
    private static final PostgreSQLContainer POSTGRES =
            new PostgreSQLContainer("postgres:16-alpine").withInitScript("schema.sql");

    private static HikariDataSource dataSource;
    private static JdbcUserRepository userRepository;
    private static JdbcTariffRepository tariffRepository;

    @BeforeAll
    static void connect() {
        dataSource = new HikariDataSource();
        dataSource.setJdbcUrl(POSTGRES.getJdbcUrl());
        dataSource.setUsername(POSTGRES.getUsername());
        dataSource.setPassword(POSTGRES.getPassword());
        userRepository = new JdbcUserRepository(dataSource);
        tariffRepository = new JdbcTariffRepository(dataSource);
    }

    @AfterAll
    static void disconnect() {
        dataSource.close();
    }

    @BeforeEach
    void cleanUsers() throws Exception {
        try (Connection connection = dataSource.getConnection();
             Statement statement = connection.createStatement()) {
            statement.executeUpdate("DELETE FROM users");
        }
    }

    private User newUser(String email) {
        return new User(UUID.randomUUID(), UserService.DEFAULT_TARIFF_ID, "gleb", email,
                "pbkdf2$1$salt$hash", "+79991234567", "gleb_tg",
                Instant.now().truncatedTo(ChronoUnit.MILLIS));
    }

    @Test
    void schemaContainsDefaultTariff() {
        Optional<Tariff> tariff = tariffRepository.findById(UserService.DEFAULT_TARIFF_ID);

        assertTrue(tariff.isPresent());
        assertEquals("Free", tariff.get().name());
        assertEquals(15L * 1024 * 1024 * 1024, tariff.get().maxData());
        assertEquals(2, tariffRepository.findAll().size());
    }

    @Test
    void saveThenFindByIdReturnsSameUser() {
        User user = newUser("gleb@example.com");

        userRepository.save(user);

        assertEquals(Optional.of(user), userRepository.findById(user.id()));
    }

    @Test
    void findByEmailFindsUser() {
        User user = newUser("gleb@example.com");
        userRepository.save(user);

        assertEquals(Optional.of(user), userRepository.findByEmail("gleb@example.com"));
        assertTrue(userRepository.findByEmail("nobody@example.com").isEmpty());
    }

    @Test
    void findByIdReturnsEmptyForUnknownId() {
        assertTrue(userRepository.findById(UUID.randomUUID()).isEmpty());
    }

    @Test
    void saveRejectsDuplicateEmail() {
        userRepository.save(newUser("gleb@example.com"));

        assertThrows(EmailAlreadyExistsException.class,
                () -> userRepository.save(newUser("gleb@example.com")));
    }

    @Test
    void findAllReturnsEveryUser() {
        userRepository.save(newUser("a@example.com"));
        userRepository.save(newUser("b@example.com"));

        List<User> users = userRepository.findAll();

        assertEquals(2, users.size());
    }

    @Test
    void updateChangesFields() {
        User user = newUser("gleb@example.com");
        userRepository.save(user);
        User changed = new User(user.id(), user.tariffId(), "new_name", "new@example.com",
                user.passwordHash(), null, null, user.createdAt());

        assertTrue(userRepository.update(changed));

        assertEquals(Optional.of(changed), userRepository.findById(user.id()));
    }

    @Test
    void updateReturnsFalseForUnknownId() {
        assertFalse(userRepository.update(newUser("ghost@example.com")));
    }

    @Test
    void updateRejectsEmailOfAnotherUser() {
        userRepository.save(newUser("taken@example.com"));
        User user = newUser("gleb@example.com");
        userRepository.save(user);
        User changed = new User(user.id(), user.tariffId(), user.username(), "taken@example.com",
                user.passwordHash(), null, null, user.createdAt());

        assertThrows(EmailAlreadyExistsException.class, () -> userRepository.update(changed));
    }

    @Test
    void deleteRemovesUser() {
        User user = newUser("gleb@example.com");
        userRepository.save(user);

        assertTrue(userRepository.deleteById(user.id()));
        assertTrue(userRepository.findById(user.id()).isEmpty());
        assertFalse(userRepository.deleteById(user.id()));
    }

    @Test
    void sqlInjectionAttemptIsStoredAsPlainText() {
        User user = new User(UUID.randomUUID(), UserService.DEFAULT_TARIFF_ID,
                "x'); DROP TABLE users; --", "hacker@example.com", "pbkdf2$1$salt$hash",
                null, null, Instant.now().truncatedTo(ChronoUnit.MILLIS));

        userRepository.save(user);

        assertEquals("x'); DROP TABLE users; --", userRepository.findById(user.id()).orElseThrow().username());
    }
}
