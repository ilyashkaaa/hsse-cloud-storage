# --- Этап 1: сборка jar ---
FROM maven:3.9-eclipse-temurin-21 AS build
WORKDIR /app
# Сначала только pom.xml: слой с зависимостями кешируется, пока pom не менялся.
COPY pom.xml .
RUN mvn -q -B dependency:go-offline
COPY src ./src
# Тесты здесь не запускаем: им нужен Docker (Testcontainers). Они идут через `mvn test` на хосте.
RUN mvn -q -B package -DskipTests

# --- Этап 2: маленький образ только с JRE и jar ---
FROM eclipse-temurin:21-jre
WORKDIR /app
RUN useradd --system --no-create-home core
COPY --from=build /app/target/cloud-storage-core.jar app.jar
USER core
EXPOSE 8080
ENTRYPOINT ["java", "-jar", "app.jar"]
