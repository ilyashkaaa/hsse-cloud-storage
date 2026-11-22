package ru.hsse.cloudstorage;

import ru.hsse.cloudstorage.client.HttpNotificationClient;
import ru.hsse.cloudstorage.client.NotificationClient;
import ru.hsse.cloudstorage.config.AppConfig;
import ru.hsse.cloudstorage.config.DataSourceFactory;
import ru.hsse.cloudstorage.controller.TariffController;
import ru.hsse.cloudstorage.controller.UserController;
import ru.hsse.cloudstorage.handler.HttpRequestHandler;
import ru.hsse.cloudstorage.handler.Router;
import ru.hsse.cloudstorage.repository.JdbcTariffRepository;
import ru.hsse.cloudstorage.repository.JdbcUserRepository;
import ru.hsse.cloudstorage.repository.TariffRepository;
import ru.hsse.cloudstorage.repository.UserRepository;
import ru.hsse.cloudstorage.server.HttpServer;
import ru.hsse.cloudstorage.service.PasswordHasher;
import ru.hsse.cloudstorage.service.TariffService;
import ru.hsse.cloudstorage.service.UserService;
import com.fasterxml.jackson.databind.DeserializationFeature;
import com.fasterxml.jackson.databind.ObjectMapper;
import com.zaxxer.hikari.HikariDataSource;
import org.slf4j.Logger;
import org.slf4j.LoggerFactory;

/** Точка входа: собирает все слои вручную (без Spring) и запускает сервер. */
public class Main {

    private static final Logger log = LoggerFactory.getLogger(Main.class);

    public static void main(String[] args) throws InterruptedException {
        AppConfig config = AppConfig.fromEnv();
        log.info("Старт с настройками {}", config);

        ObjectMapper objectMapper = new ObjectMapper()
                .configure(DeserializationFeature.FAIL_ON_UNKNOWN_PROPERTIES, false);
        HikariDataSource dataSource = DataSourceFactory.create(config);

        // Repository -> Service -> Controller -> Handler
        UserRepository userRepository = new JdbcUserRepository(dataSource);
        TariffRepository tariffRepository = new JdbcTariffRepository(dataSource);
        NotificationClient notificationClient =
                new HttpNotificationClient(config.notificationUrl(), objectMapper);

        UserService userService = new UserService(
                userRepository, tariffRepository, new PasswordHasher(), notificationClient);
        TariffService tariffService = new TariffService(tariffRepository);

        Router router = new Router(
                new UserController(userService, objectMapper),
                new TariffController(tariffService));
        HttpServer server = new HttpServer(config.serverPort(), new HttpRequestHandler(router, objectMapper));

        Runtime.getRuntime().addShutdownHook(new Thread(() -> {
            server.stop();
            dataSource.close();
        }));

        server.start();
        server.awaitShutdown();
    }
}
