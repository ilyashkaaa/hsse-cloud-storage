package ru.hsse.cloudstorage.config;

import java.util.Map;

/** Настройки из переменных окружения. Значения по умолчанию подходят для docker compose. */
public record AppConfig(
        int serverPort,
        String dbUrl,
        String dbUser,
        String dbPassword,
        String notificationUrl) {

    public static AppConfig fromEnv() {
        return fromMap(System.getenv());
    }

    public static AppConfig fromMap(Map<String, String> env) {
        return new AppConfig(
                Integer.parseInt(env.getOrDefault("SERVER_PORT", "8080")),
                env.getOrDefault("DB_URL", "jdbc:postgresql://postgres:5432/cloud_storage"),
                env.getOrDefault("DB_USER", "cloud"),
                env.getOrDefault("DB_PASSWORD", "cloud"),
                env.getOrDefault("NOTIFICATION_URL", "http://notification-service:8081/api/v1/notification"));
    }

    /** Пароль от базы не должен попадать в логи. */
    @Override
    public String toString() {
        return "AppConfig{serverPort=" + serverPort + ", dbUrl=" + dbUrl
                + ", dbUser=" + dbUser + ", notificationUrl=" + notificationUrl + "}";
    }
}
