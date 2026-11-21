package ru.hsse.cloudstorage.dto;

public record PingResponse(String service, String status) {

    public static PingResponse pong() {
        return new PingResponse("CloudStorageCore (Java)", "pong");
    }
}
