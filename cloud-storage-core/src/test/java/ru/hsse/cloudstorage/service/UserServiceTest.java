package ru.hsse.cloudstorage.service;

import org.junit.jupiter.api.BeforeEach;
import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.extension.ExtendWith;
import org.mockito.ArgumentCaptor;
import org.mockito.Mock;
import org.mockito.junit.jupiter.MockitoExtension;
import ru.hsse.cloudstorage.client.NotificationClient;
import ru.hsse.cloudstorage.dto.CreateUserRequest;
import ru.hsse.cloudstorage.dto.NotificationEvent;
import ru.hsse.cloudstorage.dto.UpdateUserRequest;
import ru.hsse.cloudstorage.dto.UserResponse;
import ru.hsse.cloudstorage.exception.EmailAlreadyExistsException;
import ru.hsse.cloudstorage.exception.NotFoundException;
import ru.hsse.cloudstorage.exception.ValidationException;
import ru.hsse.cloudstorage.model.Tariff;
import ru.hsse.cloudstorage.model.User;
import ru.hsse.cloudstorage.repository.TariffRepository;
import ru.hsse.cloudstorage.repository.UserRepository;

import java.time.Instant;
import java.util.List;
import java.util.Optional;
import java.util.UUID;

import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertNotEquals;
import static org.junit.jupiter.api.Assertions.assertNull;
import static org.junit.jupiter.api.Assertions.assertThrows;
import static org.junit.jupiter.api.Assertions.assertTrue;
import static org.mockito.ArgumentMatchers.any;
import static org.mockito.Mockito.never;
import static org.mockito.Mockito.verify;
import static org.mockito.Mockito.verifyNoInteractions;
import static org.mockito.Mockito.when;

@ExtendWith(MockitoExtension.class)
class UserServiceTest {

    private static final long FIFTEEN_GB = 15L * 1024 * 1024 * 1024;
    private static final Tariff FREE =
            new Tariff(UserService.DEFAULT_TARIFF_ID, "Free", FIFTEEN_GB, 0, 1);
    private static final String PASSWORD = "secret-password";

    @Mock
    private UserRepository userRepository;
    @Mock
    private TariffRepository tariffRepository;
    @Mock
    private NotificationClient notificationClient;

    private final PasswordHasher passwordHasher = new PasswordHasher();
    private UserService userService;

    @BeforeEach
    void setUp() {
        userService = new UserService(userRepository, tariffRepository, passwordHasher, notificationClient);
    }

    private CreateUserRequest validRequest() {
        return new CreateUserRequest("gleb", "Gleb@Example.com", PASSWORD, "+79991234567", "@gleb_tg");
    }

    private User existingUser(UUID id, String email) {
        return new User(id, FREE.id(), "gleb", email, passwordHasher.hash(PASSWORD),
                null, null, Instant.parse("2026-11-20T12:00:00Z"));
    }

    @Test
    void registerSavesUserWithHashedPassword() {
        when(userRepository.findByEmail("gleb@example.com")).thenReturn(Optional.empty());
        when(tariffRepository.findById(UserService.DEFAULT_TARIFF_ID)).thenReturn(Optional.of(FREE));
        when(notificationClient.send(any())).thenReturn(true);

        UserResponse response = userService.register(validRequest());

        ArgumentCaptor<User> saved = ArgumentCaptor.forClass(User.class);
        verify(userRepository).save(saved.capture());
        User user = saved.getValue();
        assertEquals("gleb@example.com", user.email(), "email приводится к нижнему регистру");
        assertEquals("gleb_tg", user.telegramUsername(), "@ в начале ника убирается");
        assertEquals(FREE.id(), user.tariffId());
        assertNotEquals(PASSWORD, user.passwordHash(), "пароль не хранится в открытом виде");
        assertTrue(passwordHasher.matches(PASSWORD, user.passwordHash()));
        assertEquals(user.id().toString(), response.id());
        assertEquals("gleb", response.username());
    }

    @Test
    void registerSendsNotificationByContract() {
        when(userRepository.findByEmail(any())).thenReturn(Optional.empty());
        when(tariffRepository.findById(UserService.DEFAULT_TARIFF_ID)).thenReturn(Optional.of(FREE));
        when(notificationClient.send(any())).thenReturn(true);

        UserResponse response = userService.register(validRequest());

        ArgumentCaptor<NotificationEvent> sent = ArgumentCaptor.forClass(NotificationEvent.class);
        verify(notificationClient).send(sent.capture());
        NotificationEvent event = sent.getValue();
        assertTrue(event.eventId().startsWith("evt_"));
        assertEquals("user_registered", event.eventType());
        assertTrue(event.timestamp().endsWith("Z"), "время в UTC");
        Instant.parse(event.timestamp());
        assertEquals(response.id(), event.user().userId());
        assertEquals("gleb@example.com", event.user().email());
        assertEquals("gleb_tg", event.user().tgChat());
        assertEquals("0 GB", event.eventInfo().actualSize());
        assertEquals("15.0 GB", event.eventInfo().maxSize());
    }

    @Test
    void registerSendsEmptyTgChatWhenNoTelegram() {
        when(userRepository.findByEmail(any())).thenReturn(Optional.empty());
        when(tariffRepository.findById(UserService.DEFAULT_TARIFF_ID)).thenReturn(Optional.of(FREE));

        userService.register(new CreateUserRequest("gleb", "gleb@example.com", PASSWORD, null, null));

        ArgumentCaptor<NotificationEvent> sent = ArgumentCaptor.forClass(NotificationEvent.class);
        verify(notificationClient).send(sent.capture());
        assertEquals("", sent.getValue().user().tgChat());
    }

    @Test
    void registerSucceedsWhenNotificationFails() {
        when(userRepository.findByEmail(any())).thenReturn(Optional.empty());
        when(tariffRepository.findById(UserService.DEFAULT_TARIFF_ID)).thenReturn(Optional.of(FREE));
        when(notificationClient.send(any())).thenReturn(false);

        UserResponse response = userService.register(validRequest());

        assertEquals("gleb@example.com", response.email());
        verify(userRepository).save(any());
    }

    @Test
    void registerRejectsDuplicateEmail() {
        when(userRepository.findByEmail("gleb@example.com"))
                .thenReturn(Optional.of(existingUser(UUID.randomUUID(), "gleb@example.com")));

        assertThrows(EmailAlreadyExistsException.class, () -> userService.register(validRequest()));

        verify(userRepository, never()).save(any());
        verifyNoInteractions(notificationClient);
    }

    @Test
    void registerRejectsInvalidDataBeforeTouchingDatabase() {
        CreateUserRequest request = new CreateUserRequest("gleb", "not-an-email", PASSWORD, null, null);

        assertThrows(ValidationException.class, () -> userService.register(request));

        verifyNoInteractions(userRepository, notificationClient);
    }

    @Test
    void registerFailsWhenDefaultTariffIsMissing() {
        when(userRepository.findByEmail(any())).thenReturn(Optional.empty());
        when(tariffRepository.findById(UserService.DEFAULT_TARIFF_ID)).thenReturn(Optional.empty());

        assertThrows(IllegalStateException.class, () -> userService.register(validRequest()));

        verify(userRepository, never()).save(any());
    }

    @Test
    void getByIdReturnsUser() {
        UUID id = UUID.randomUUID();
        when(userRepository.findById(id)).thenReturn(Optional.of(existingUser(id, "gleb@example.com")));

        UserResponse response = userService.getById(id);

        assertEquals(id.toString(), response.id());
        assertEquals("gleb@example.com", response.email());
    }

    @Test
    void getByIdThrowsWhenUserIsMissing() {
        UUID id = UUID.randomUUID();
        when(userRepository.findById(id)).thenReturn(Optional.empty());

        assertThrows(NotFoundException.class, () -> userService.getById(id));
    }

    @Test
    void getAllMapsEveryUser() {
        when(userRepository.findAll()).thenReturn(List.of(
                existingUser(UUID.randomUUID(), "a@example.com"),
                existingUser(UUID.randomUUID(), "b@example.com")));

        List<UserResponse> users = userService.getAll();

        assertEquals(List.of("a@example.com", "b@example.com"),
                users.stream().map(UserResponse::email).toList());
    }

    @Test
    void updateKeepsOldPasswordWhenNewOneIsNotGiven() {
        UUID id = UUID.randomUUID();
        User existing = existingUser(id, "gleb@example.com");
        when(userRepository.findById(id)).thenReturn(Optional.of(existing));
        when(userRepository.findByEmail("new@example.com")).thenReturn(Optional.empty());
        when(userRepository.update(any())).thenReturn(true);

        UserResponse response = userService.update(id,
                new UpdateUserRequest("new_name", "new@example.com", null, null, null));

        ArgumentCaptor<User> updated = ArgumentCaptor.forClass(User.class);
        verify(userRepository).update(updated.capture());
        assertEquals(existing.passwordHash(), updated.getValue().passwordHash());
        assertEquals(existing.createdAt(), updated.getValue().createdAt());
        assertEquals("new_name", response.username());
        assertEquals("new@example.com", response.email());
        assertNull(response.phoneNumber());
    }

    @Test
    void updateRehashesPasswordWhenGiven() {
        UUID id = UUID.randomUUID();
        when(userRepository.findById(id)).thenReturn(Optional.of(existingUser(id, "gleb@example.com")));
        when(userRepository.findByEmail("gleb@example.com"))
                .thenReturn(Optional.of(existingUser(id, "gleb@example.com")));
        when(userRepository.update(any())).thenReturn(true);

        userService.update(id, new UpdateUserRequest("gleb", "gleb@example.com", "another-password", null, null));

        ArgumentCaptor<User> updated = ArgumentCaptor.forClass(User.class);
        verify(userRepository).update(updated.capture());
        assertTrue(passwordHasher.matches("another-password", updated.getValue().passwordHash()));
    }

    @Test
    void updateRejectsEmailOfAnotherUser() {
        UUID id = UUID.randomUUID();
        when(userRepository.findById(id)).thenReturn(Optional.of(existingUser(id, "gleb@example.com")));
        when(userRepository.findByEmail("taken@example.com"))
                .thenReturn(Optional.of(existingUser(UUID.randomUUID(), "taken@example.com")));

        assertThrows(EmailAlreadyExistsException.class, () -> userService.update(id,
                new UpdateUserRequest("gleb", "taken@example.com", null, null, null)));

        verify(userRepository, never()).update(any());
    }

    @Test
    void updateThrowsWhenUserIsMissing() {
        UUID id = UUID.randomUUID();
        when(userRepository.findById(id)).thenReturn(Optional.empty());

        assertThrows(NotFoundException.class, () -> userService.update(id,
                new UpdateUserRequest("gleb", "gleb@example.com", null, null, null)));
    }

    @Test
    void deleteRemovesUser() {
        UUID id = UUID.randomUUID();
        when(userRepository.deleteById(id)).thenReturn(true);

        userService.delete(id);

        verify(userRepository).deleteById(id);
    }

    @Test
    void deleteThrowsWhenUserIsMissing() {
        UUID id = UUID.randomUUID();
        when(userRepository.deleteById(id)).thenReturn(false);

        assertThrows(NotFoundException.class, () -> userService.delete(id));
    }
}
