#pragma once

#include <memory>
#include <string>

#include <json/json.h>

#include "../client/s3_client.h"
#include "../model/storage_model.h"
#include "../repository/storage_repository.h"

class StorageService {
 public:
  StorageService(
      std::shared_ptr<S3Client> s3Client = std::make_shared<S3Client>(),
      std::shared_ptr<IStorageRepository> repository =
          std::make_shared<InMemoryStorageRepository>());

  static bool parseJson(const std::string& jsonStr, FileDto& outDto,
                        std::string& err);
  static bool parseJson(const Json::Value& root, FileDto& outDto,
                        std::string& err);

  bool saveFile(const FileDto& dto, FileEntry& outEntry);
  bool getFile(const std::string& fileId, FileDto& outDto);
  bool deleteFile(const std::string& fileId);

  std::shared_ptr<IStorageRepository> getRepository() const {
    return repository_;
  }

  std::shared_ptr<S3Client> getS3Client() const {
    return s3Client_;
  }

 private:
  std::shared_ptr<S3Client> s3Client_;
  std::shared_ptr<IStorageRepository> repository_;
};
