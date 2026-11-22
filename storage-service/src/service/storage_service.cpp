#include "storage_service.h"

#include <sstream>

#include <drogon/utils/Utilities.h>
#include <trantor/utils/Logger.h>

StorageService::StorageService(std::shared_ptr<S3Client> s3Client,
                               std::shared_ptr<IStorageRepository> repository)
    : s3Client_(std::move(s3Client)), repository_(std::move(repository)) {}

bool StorageService::parseJson(const std::string& jsonStr, FileDto& outDto,
                               std::string& err) {
  Json::CharReaderBuilder builder;
  Json::Value root;
  std::string parseErr;
  std::istringstream stream(jsonStr);

  if (!Json::parseFromStream(builder, stream, &root, &parseErr)) {
    err = "Ошибка синтаксиса JSON: " + parseErr;
    LOG_WARN << "[StorageService] " << err;
    return false;
  }
  return parseJson(root, outDto, err);
}

bool StorageService::parseJson(const Json::Value& root, FileDto& outDto,
                               std::string& err) {
  if (!root.isMember("fileId") || !root["fileId"].isString()) {
    err = "Поле 'fileId' отсутствует или имеет неверный тип";
    LOG_WARN << "[StorageService] " << err;
    return false;
  }
  if (!root.isMember("content") || !root["content"].isString()) {
    err = "Поле 'content' отсутствует или имеет неверный тип";
    LOG_WARN << "[StorageService] " << err;
    return false;
  }

  outDto.fileId = root["fileId"].asString();
  outDto.fileName = root.get("fileName", "file.bin").asString();
  outDto.contentType =
      root.get("contentType", "application/octet-stream").asString();
  outDto.userId = root.get("userId", "default_user").asString();

  std::string rawContent = root["content"].asString();
  if (root.get("base64", false).asBool() ||
      outDto.contentType.rfind("image/", 0) == 0 ||
      rawContent.rfind("iVBOR", 0) == 0 || rawContent.rfind("/9j/", 0) == 0) {
    if (drogon::utils::isBase64(rawContent)) {
      try {
        outDto.content = drogon::utils::base64Decode(rawContent);
      } catch (...) {
        outDto.content = rawContent;
      }
    } else {
      outDto.content = rawContent;
    }
  } else {
    outDto.content = rawContent;
  }

  LOG_INFO << "[StorageService] Распарсен FileDto: id=" << outDto.fileId
           << ", name=" << outDto.fileName
           << ", size=" << outDto.content.size();
  return true;
}

bool StorageService::saveFile(const FileDto& dto, FileEntry& outEntry) {
  std::string s3Key = dto.fileId + "_" + dto.fileName;
  if (!dto.userId.empty()) {
    s3Key = dto.userId + "/" + s3Key;
  }

  bool ok = s3Client_->putObject(s3Key, dto.content, dto.contentType, outEntry);
  if (!ok) {
    LOG_ERROR << "[StorageService] Ошибка сохранения файла в S3: "
              << dto.fileId;
    return false;
  }

  repository_->save(dto, outEntry);
  LOG_INFO << "[StorageService] Файл успешно сохранен в S3 как FileEntry: "
           << outEntry.bucket << "/" << outEntry.key;
  return true;
}

bool StorageService::getFile(const std::string& fileId, FileDto& outDto) {
  auto record = repository_->findByFileId(fileId);
  if (!record.has_value()) {
    LOG_WARN << "[StorageService] Файл не найден в каталоге: " << fileId;
    return false;
  }

  std::string data;
  std::string ct;
  bool ok = s3Client_->getObject(record->entry.key, data, ct);
  if (!ok) {
    LOG_ERROR << "[StorageService] Ошибка чтения из S3: " << record->entry.key;
    return false;
  }

  outDto = record->dto;
  outDto.content = std::move(data);
  if (!ct.empty()) {
    outDto.contentType = ct;
  }
  return true;
}

bool StorageService::deleteFile(const std::string& fileId) {
  auto record = repository_->findByFileId(fileId);
  if (!record.has_value()) {
    LOG_WARN << "[StorageService] Файл для удаления не найден: " << fileId;
    return false;
  }

  bool ok = s3Client_->deleteObject(record->entry.key);
  if (!ok) {
    LOG_ERROR << "[StorageService] Ошибка удаления из S3: "
              << record->entry.key;
    return false;
  }

  repository_->remove(fileId);
  LOG_INFO << "[StorageService] Файл удален: " << fileId;
  return true;
}
