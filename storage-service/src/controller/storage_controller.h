#pragma once

#include <memory>
#include <string>

#include <drogon/HttpController.h>

#include "../service/storage_service.h"

class StorageController : public drogon::HttpController<StorageController> {
 public:
  METHOD_LIST_BEGIN
  ADD_METHOD_TO(StorageController::uploadFile, "/api/v1/file", drogon::Post);
  ADD_METHOD_TO(StorageController::uploadFile, "/file", drogon::Post);
  ADD_METHOD_TO(StorageController::getFile, "/api/v1/file/{1}", drogon::Get);
  ADD_METHOD_TO(StorageController::getFile, "/file/{1}", drogon::Get);
  ADD_METHOD_TO(StorageController::deleteFile, "/api/v1/file/{1}",
                drogon::Delete);
  ADD_METHOD_TO(StorageController::deleteFile, "/file/{1}", drogon::Delete);
  ADD_METHOD_TO(StorageController::ping, "/ping", drogon::Get);
  METHOD_LIST_END

  void uploadFile(
      const drogon::HttpRequestPtr& req,
      std::function<void(const drogon::HttpResponsePtr&)>&& callback);

  void getFile(const drogon::HttpRequestPtr& req,
               std::function<void(const drogon::HttpResponsePtr&)>&& callback,
               std::string fileId);

  void deleteFile(
      const drogon::HttpRequestPtr& req,
      std::function<void(const drogon::HttpResponsePtr&)>&& callback,
      std::string fileId);

  void ping(const drogon::HttpRequestPtr& req,
            std::function<void(const drogon::HttpResponsePtr&)>&& callback);

  static void setService(std::shared_ptr<StorageService> service) {
    service_ = std::move(service);
  }

  static std::shared_ptr<StorageService> getService() {
    return service_;
  }

 private:
  static inline std::shared_ptr<StorageService> service_{nullptr};
};
