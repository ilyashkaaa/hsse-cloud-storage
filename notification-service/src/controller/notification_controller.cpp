#include "notification_controller.h"

void NotificationController::notify(
    const drogon::HttpRequestPtr& req,
    std::function<void(const drogon::HttpResponsePtr&)>&& callback) {
  auto json = req->getJsonObject();
  if (!json) {
    Json::Value err;
    err["status"] = "error";
    err["ok"] = false;
    err["message"] = "Ожидался JSON в теле запроса";
    auto resp = drogon::HttpResponse::newHttpJsonResponse(err);
    resp->setStatusCode(drogon::k400BadRequest);
    callback(resp);
    return;
  }

  if (!service_) {
    Json::Value err;
    err["status"] = "error";
    err["ok"] = false;
    err["message"] = "Сервис уведомлений не инициализирован";
    auto resp = drogon::HttpResponse::newHttpJsonResponse(err);
    resp->setStatusCode(drogon::k500InternalServerError);
    callback(resp);
    return;
  }

  NotificationDto dto;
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

  bool ok = service_->processNotification(dto);
  Json::Value res;
  res["status"] = ok ? "success" : "partial_success";
  res["ok"] = ok;
  res["eventId"] = dto.eventId;
  callback(drogon::HttpResponse::newHttpJsonResponse(res));
}

void NotificationController::ping(
    const drogon::HttpRequestPtr&,
    std::function<void(const drogon::HttpResponsePtr&)>&& callback) {
  Json::Value res;
  res["status"] = "pong";
  res["service"] = "NotificationService (C++)";
  callback(drogon::HttpResponse::newHttpJsonResponse(res));
}
