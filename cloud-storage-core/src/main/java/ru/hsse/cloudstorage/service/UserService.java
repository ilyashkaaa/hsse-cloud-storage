package ru.hsse.cloudstorage.service;

import ru.hsse.cloudstorage.client.NotificationClient;
import ru.hsse.cloudstorage.dto.CreateUserRequest;
import ru.hsse.cloudstorage.dto.NotificationEvent;
import ru.hsse.cloudstorage.dto.UpdateUserRequest;
import ru.hsse.cloudstorage.dto.UserResponse;
import ru.hsse.cloudstorage.exception.EmailAlreadyExistsException;
import ru.hsse.cloudstorage.exception.NotFoundException;
import ru.hsse.cloudstorage.model.Tariff;
import ru.hsse.cloudstorage.model.User;
import ru.hsse.cloudstorage.repository.TariffRepository;
import ru.hsse.cloudstorage.repository.UserRepository;
import org.slf4j.Logger;
import org.slf4j.LoggerFactory;

import java.time.Instant;
import java.time.temporal.ChronoUnit;
import java.util.List;
import java.util.Locale;
import java.util.Optional;
import java.util.UUID;

/** Бизнес-логика пользователей: валидация, хеш пароля, тариф по умолчанию, уведомление. */
public class UserService {

    /** id тарифа Free из schema.sql - его получает каждый новый пользователь. */
    public static final UUID DEFAULT_TARIFF_ID = UUID.fromString("00000000-0000-0000-0000-000000000001");

    private static final Logger log = LoggerFactory.getLogger(UserService.class);

    private final UserRepository userRepository;
    private final TariffRepository tariffRepository;
    private final PasswordHasher passwordHasher;
    private final NotificationClient notificationClient;

    public UserService(UserRepository userRepository,
                       TariffRepository tariffRepository,
                       PasswordHasher passwordHasher,
                       NotificationClient notificationClient) {
        this.userRepository = userRepository;
        this.tariffRepository = tariffRepository;
        this.passwordHasher = passwordHasher;
        this.notificationClient = notificationClient;
    }

    public UserResponse register(CreateUserRequest request) {
        UserValidator.validate(request);
        String email = normalizeEmail(request.email());
        if (userRepository.findByEmail(email).isPresent()) {
            throw new EmailAlreadyExistsException("Пользователь с таким email уже существует");
        }
        Tariff tariff = tariffRepository.findById(DEFAULT_TARIFF_ID)
                .orElseThrow(() -> new IllegalStateException("В базе нет тарифа по умолчанию"));

        User user = new User(
                UUID.randomUUID(),
                tariff.id(),
                request.username().trim(),
                email,
                passwordHasher.hash(request.password()),
                normalizePhone(request.phoneNumber()),
                normalizeTelegram(request.telegramUsername()),
                Instant.now().truncatedTo(ChronoUnit.MILLIS));
        userRepository.save(user);
        log.info("Зарегистрирован пользователь id={}", user.id());

        sendRegistrationNotification(user, tariff);
        return UserResponse.from(user);
    }

    public UserResponse getById(UUID id) {
        return UserResponse.from(findOrThrow(id));
    }

    public List<UserResponse> getAll() {
        return userRepository.findAll().stream().map(UserResponse::from).toList();
    }

    public UserResponse update(UUID id, UpdateUserRequest request) {
        UserValidator.validate(request);
        User existing = findOrThrow(id);
        String email = normalizeEmail(request.email());
        ensureEmailIsFree(email, id);

        String passwordHash = request.password() == null
                ? existing.passwordHash()
                : passwordHasher.hash(request.password());
        User updated = new User(
                existing.id(),
                existing.tariffId(),
                request.username().trim(),
                email,
                passwordHash,
                normalizePhone(request.phoneNumber()),
                normalizeTelegram(request.telegramUsername()),
                existing.createdAt());
        if (!userRepository.update(updated)) {
            throw notFound(id);
        }
        log.info("Обновлён пользователь id={}", id);
        return UserResponse.from(updated);
    }

    public void delete(UUID id) {
        if (!userRepository.deleteById(id)) {
            throw notFound(id);
        }
        log.info("Удалён пользователь id={}", id);
    }

    /** Сбой уведомления не должен ломать регистрацию: клиент сам пишет WARN и возвращает false. */
    private void sendRegistrationNotification(User user, Tariff tariff) {
        NotificationEvent event = buildRegistrationEvent(user, tariff);
        boolean delivered = notificationClient.send(event);
        if (delivered) {
            log.info("Уведомление {} отправлено для пользователя id={}", event.eventId(), user.id());
        }
    }

    private NotificationEvent buildRegistrationEvent(User user, Tariff tariff) {
        String telegram = user.telegramUsername() == null ? "" : user.telegramUsername();
        return new NotificationEvent(
                "evt_" + UUID.randomUUID(),
                NotificationEvent.USER_REGISTERED,
                Instant.now().truncatedTo(ChronoUnit.SECONDS).toString(),
                new NotificationEvent.UserInfo(user.id().toString(), user.email(), telegram),
                new NotificationEvent.EventInfo("0 GB", SizeFormatter.toGigabytes(tariff.maxData())));
    }

    private User findOrThrow(UUID id) {
        return userRepository.findById(id).orElseThrow(() -> notFound(id));
    }

    private void ensureEmailIsFree(String email, UUID ownerId) {
        Optional<User> sameEmail = userRepository.findByEmail(email);
        if (sameEmail.isPresent() && !sameEmail.get().id().equals(ownerId)) {
            throw new EmailAlreadyExistsException("Пользователь с таким email уже существует");
        }
    }

    private NotFoundException notFound(UUID id) {
        return new NotFoundException("Пользователь " + id + " не найден");
    }

    private String normalizeEmail(String email) {
        return email.trim().toLowerCase(Locale.ROOT);
    }

    private String normalizePhone(String phone) {
        return phone == null || phone.isBlank() ? null : phone.trim();
    }

    /** Храним ник без "@" в начале. */
    private String normalizeTelegram(String telegram) {
        if (telegram == null || telegram.isBlank()) {
            return null;
        }
        String trimmed = telegram.trim();
        return trimmed.startsWith("@") ? trimmed.substring(1) : trimmed;
    }
}
