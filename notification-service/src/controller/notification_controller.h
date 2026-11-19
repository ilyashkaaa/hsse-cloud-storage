#pragma once

#include <memory>

#include <drogon/HttpController.h>

#include "../service/notification_service.h"

class NotificationController
    : public drogon::HttpController<NotificationController> {
 public:
  METHOD_LIST_BEGIN
  ADD_METHOD_TO(NotificationController::notify, "/api/v1/notification",
                drogon::Post);
  ADD_METHOD_TO(NotificationController::notify, "/notify", drogon::Post);
  ADD_METHOD_TO(NotificationController::ping, "/ping", drogon::Get);
  METHOD_LIST_END

  void notify(const drogon::HttpRequestPtr& req,
              std::function<void(const drogon::HttpResponsePtr&)>&& callback);

  void ping(const drogon::HttpRequestPtr& req,
            std::function<void(const drogon::HttpResponsePtr&)>&& callback);

  static void setService(std::shared_ptr<NotificationService> service) {
    service_ = std::move(service);
  }

  static std::shared_ptr<NotificationService> getService() {
    return service_;
  }

 private:
  static inline std::shared_ptr<NotificationService> service_{nullptr};
};
