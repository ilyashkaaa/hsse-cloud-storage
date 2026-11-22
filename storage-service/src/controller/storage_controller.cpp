#include "storage_controller.h"

void StorageController::uploadFile(
    const drogon::HttpRequestPtr& req,
    std::function<void(const drogon::HttpResponsePtr&)>&& callback) {
  auto json = req->getJsonObject();
  if (!json) {
    Json::Value err;
    err["status"] = "error";
    err["ok"] = false;
    err["message"] = "Ожидался JSON в теле запроса (FileDto)";
    auto resp = drogon::HttpResponse::newHttpJsonResponse(err);
    resp->setStatusCode(drogon::k400BadRequest);
    callback(resp);
    return;
  }

  if (!service_) {
    Json::Value err;
    err["status"] = "error";
    err["ok"] = false;
    err["message"] = "Сервис хранилища не инициализирован";
    auto resp = drogon::HttpResponse::newHttpJsonResponse(err);
    resp->setStatusCode(drogon::k500InternalServerError);
    callback(resp);
    return;
  }

  FileDto dto;
  std::string err;
  if (!service_->parseJson(*json, dto, err)) {
    Json::Value res;
    res["status"] = "error";
    res["ok"] = false;
    res["message"] = err;
    auto resp = drogon::HttpResponse::newHttpJsonResponse(res);
    resp->setStatusCode(drogon::k400BadRequest);
    callback(resp);
    return;
  }

  FileEntry entry;
  bool ok = service_->saveFile(dto, entry);
  Json::Value res;
  res["status"] = ok ? "success" : "error";
  res["ok"] = ok;
  res["fileId"] = dto.fileId;
  res["bucket"] = entry.bucket;
  res["key"] = entry.key;
  res["size"] = static_cast<Json::UInt64>(entry.size);

  auto resp = drogon::HttpResponse::newHttpJsonResponse(res);
  if (!ok) {
    resp->setStatusCode(drogon::k500InternalServerError);
  }
  callback(resp);
}

void StorageController::getFile(
    const drogon::HttpRequestPtr&,
    std::function<void(const drogon::HttpResponsePtr&)>&& callback,
    std::string fileId) {
  if (!service_) {
    auto resp = drogon::HttpResponse::newHttpResponse();
    resp->setStatusCode(drogon::k500InternalServerError);
    callback(resp);
    return;
  }

  FileDto dto;
  if (!service_->getFile(fileId, dto)) {
    Json::Value err;
    err["status"] = "error";
    err["ok"] = false;
    err["message"] = "Файл не найден";
    auto resp = drogon::HttpResponse::newHttpJsonResponse(err);
    resp->setStatusCode(drogon::k404NotFound);
    callback(resp);
    return;
  }

  auto resp = drogon::HttpResponse::newHttpResponse();
  resp->setStatusCode(drogon::k200OK);
  resp->setContentTypeCode(drogon::CT_CUSTOM);
  resp->addHeader("Content-Type", dto.contentType);
  resp->addHeader("Content-Disposition",
                  "inline; filename=\"" + dto.fileName + "\"");
  resp->setBody(std::move(dto.content));
  callback(resp);
}

void StorageController::deleteFile(
    const drogon::HttpRequestPtr&,
    std::function<void(const drogon::HttpResponsePtr&)>&& callback,
    std::string fileId) {
  if (!service_) {
    auto resp = drogon::HttpResponse::newHttpResponse();
    resp->setStatusCode(drogon::k500InternalServerError);
    callback(resp);
    return;
  }

  bool ok = service_->deleteFile(fileId);
  Json::Value res;
  res["status"] = ok ? "deleted" : "error";
  res["ok"] = ok;
  res["fileId"] = fileId;

  auto resp = drogon::HttpResponse::newHttpJsonResponse(res);
  if (!ok) {
    resp->setStatusCode(drogon::k404NotFound);
  }
  callback(resp);
}

void StorageController::ping(
    const drogon::HttpRequestPtr&,
    std::function<void(const drogon::HttpResponsePtr&)>&& callback) {
  Json::Value res;
  res["service"] = "StorageService (C++)";
  res["status"] = "pong";
  callback(drogon::HttpResponse::newHttpJsonResponse(res));
}
