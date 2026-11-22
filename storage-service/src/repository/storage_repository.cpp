#include "storage_repository.h"

#include <trantor/utils/Logger.h>

void InMemoryStorageRepository::save(const FileDto& dto,
                                     const FileEntry& entry) {
  std::lock_guard<std::mutex> lock(mutex_);
  records_.push_back({dto, entry});
  LOG_INFO << "[StorageRepository] Сохранен файл в репозиторий: " << dto.fileId
           << " (key=" << entry.key << ")";
}

std::optional<StoredFileRecord> InMemoryStorageRepository::findByFileId(
    const std::string& fileId) const {
  std::lock_guard<std::mutex> lock(mutex_);
  for (const auto& r : records_) {
    if (r.dto.fileId == fileId) {
      return r;
    }
  }
  return std::nullopt;
}

bool InMemoryStorageRepository::remove(const std::string& fileId) {
  std::lock_guard<std::mutex> lock(mutex_);
  for (auto it = records_.begin(); it != records_.end(); ++it) {
    if (it->dto.fileId == fileId) {
      records_.erase(it);
      LOG_INFO << "[StorageRepository] Удален файл из репозитория: " << fileId;
      return true;
    }
  }
  return false;
}

size_t InMemoryStorageRepository::count() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return records_.size();
}
