#pragma once

#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include <drogon/HttpController.h>

#include "../client/s3_client.h"
#include "../repository/pg_client.h"

struct MultipartSession {
  std::string userId, fileId, fileName, contentType, objectKey, bucket, uploadId, folderId;
  long long sizeBytes{0};
  std::vector<std::pair<int, std::string>> parts;
};

class DriveController : public drogon::HttpController<DriveController> {
 public:
  METHOD_LIST_BEGIN
  ADD_METHOD_TO(DriveController::getTariffs, "/api/v1/tariffs", drogon::Get);
  ADD_METHOD_TO(DriveController::registerUser, "/api/v1/auth/register", drogon::Post);
  ADD_METHOD_TO(DriveController::login, "/api/v1/auth/login", drogon::Post);
  ADD_METHOD_TO(DriveController::logout, "/api/v1/auth/logout", drogon::Post);
  ADD_METHOD_TO(DriveController::me, "/api/v1/auth/me", drogon::Get);
  ADD_METHOD_TO(DriveController::updateProfile, "/api/v1/profile", drogon::Put);
  ADD_METHOD_TO(DriveController::changeTariff, "/api/v1/profile/tariff", drogon::Post);
  ADD_METHOD_TO(DriveController::getStats, "/api/v1/storage/stats", drogon::Get);
  ADD_METHOD_TO(DriveController::listFolders, "/api/v1/folders", drogon::Get);
  ADD_METHOD_TO(DriveController::createFolder, "/api/v1/folders", drogon::Post);
  ADD_METHOD_TO(DriveController::updateFolder, "/api/v1/folders/{1}", drogon::Put);
  ADD_METHOD_TO(DriveController::deleteFolder, "/api/v1/folders/{1}", drogon::Delete);
  ADD_METHOD_TO(DriveController::listFiles, "/api/v1/files", drogon::Get);
  ADD_METHOD_TO(DriveController::uploadSimple, "/api/v1/files/upload", drogon::Post);
  ADD_METHOD_TO(DriveController::initMultipart, "/api/v1/files/multipart/init", drogon::Post);
  ADD_METHOD_TO(DriveController::uploadPart, "/api/v1/files/multipart/{1}/part", drogon::Post);
  ADD_METHOD_TO(DriveController::completeMultipart, "/api/v1/files/multipart/{1}/complete", drogon::Post);
  ADD_METHOD_TO(DriveController::downloadFile, "/api/v1/files/{1}/download", drogon::Get);
  ADD_METHOD_TO(DriveController::updateFile, "/api/v1/files/{1}", drogon::Put);
  ADD_METHOD_TO(DriveController::deleteFile, "/api/v1/files/{1}", drogon::Delete);
  METHOD_LIST_END

  using Cb = std::function<void(const drogon::HttpResponsePtr&)>;

  void getTariffs(const drogon::HttpRequestPtr& req, Cb&& cb);
  void registerUser(const drogon::HttpRequestPtr& req, Cb&& cb);
  void login(const drogon::HttpRequestPtr& req, Cb&& cb);
  void logout(const drogon::HttpRequestPtr& req, Cb&& cb);
  void me(const drogon::HttpRequestPtr& req, Cb&& cb);
  void updateProfile(const drogon::HttpRequestPtr& req, Cb&& cb);
  void changeTariff(const drogon::HttpRequestPtr& req, Cb&& cb);
  void getStats(const drogon::HttpRequestPtr& req, Cb&& cb);
  void listFolders(const drogon::HttpRequestPtr& req, Cb&& cb);
  void createFolder(const drogon::HttpRequestPtr& req, Cb&& cb);
  void updateFolder(const drogon::HttpRequestPtr& req, Cb&& cb, std::string folderId);
  void deleteFolder(const drogon::HttpRequestPtr& req, Cb&& cb, std::string folderId);
  void listFiles(const drogon::HttpRequestPtr& req, Cb&& cb);
  void uploadSimple(const drogon::HttpRequestPtr& req, Cb&& cb);
  void initMultipart(const drogon::HttpRequestPtr& req, Cb&& cb);
  void uploadPart(const drogon::HttpRequestPtr& req, Cb&& cb, std::string fileId);
  void completeMultipart(const drogon::HttpRequestPtr& req, Cb&& cb, std::string fileId);
  void downloadFile(const drogon::HttpRequestPtr& req, Cb&& cb, std::string fileId);
  void updateFile(const drogon::HttpRequestPtr& req, Cb&& cb, std::string fileId);
  void deleteFile(const drogon::HttpRequestPtr& req, Cb&& cb, std::string fileId);

  static void configure(std::shared_ptr<S3Client> s3, std::shared_ptr<PgClient> pg,
                        std::string coreUrl, std::string notificationUrl) {
    s3_ = std::move(s3);
    pg_ = std::move(pg);
    coreUrl_ = std::move(coreUrl);
    notificationUrl_ = std::move(notificationUrl);
  }

 private:
  static inline std::shared_ptr<S3Client> s3_{nullptr};
  static inline std::shared_ptr<PgClient> pg_{nullptr};
  static inline std::string coreUrl_{"http://127.0.0.1:8080"};
  static inline std::string notificationUrl_{"http://127.0.0.1:8081/api/v1/notification"};
  static inline std::mutex uploadsMutex_;
  static inline std::unordered_map<std::string, MultipartSession> uploads_;
};
