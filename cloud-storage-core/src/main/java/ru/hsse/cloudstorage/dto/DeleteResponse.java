package ru.hsse.cloudstorage.dto;

public record DeleteResponse(String id, String status) {

    public static DeleteResponse deleted(String id) {
        return new DeleteResponse(id, "deleted");
    }
}
