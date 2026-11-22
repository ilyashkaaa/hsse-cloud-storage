package ru.hsse.cloudstorage.service;

import org.junit.jupiter.api.Test;

import static org.junit.jupiter.api.Assertions.assertFalse;
import static org.junit.jupiter.api.Assertions.assertNotEquals;
import static org.junit.jupiter.api.Assertions.assertTrue;

class PasswordHasherTest {

    private final PasswordHasher hasher = new PasswordHasher();

    @Test
    void hashDoesNotContainPassword() {
        String hash = hasher.hash("secret-password");

        assertFalse(hash.contains("secret-password"));
        assertTrue(hash.startsWith("pbkdf2$"));
    }

    @Test
    void samePasswordGivesDifferentHashesBecauseOfSalt() {
        assertNotEquals(hasher.hash("secret-password"), hasher.hash("secret-password"));
    }

    @Test
    void matchesAcceptsCorrectPassword() {
        String hash = hasher.hash("secret-password");

        assertTrue(hasher.matches("secret-password", hash));
    }

    @Test
    void matchesRejectsWrongPassword() {
        String hash = hasher.hash("secret-password");

        assertFalse(hasher.matches("wrong-password", hash));
    }

    @Test
    void matchesRejectsBrokenHash() {
        assertFalse(hasher.matches("secret-password", "not-a-hash"));
    }
}
