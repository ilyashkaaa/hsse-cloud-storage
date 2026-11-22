#pragma once

#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "../model/storage_model.h"

struct StoredFileRecord {
  FileDto dto;
  FileEntry entry;
};

class IStorageRepository {
 public:
  virtual ~IStorageRepository() = default;
  virtual void save(const FileDto& dto, const FileEntry& entry) = 0;
  virtual std::optional<StoredFileRecord> findByFileId(
      const std::string& fileId) const = 0;
  virtual bool remove(const std::string& fileId) = 0;
  virtual size_t count() const = 0;
};

class InMemoryStorageRepository : public IStorageRepository {
 public:
  InMemoryStorageRepository() = default;
  ~InMemoryStorageRepository() override = default;

  void save(const FileDto& dto, const FileEntry& entry) override;
  std::optional<StoredFileRecord> findByFileId(
      const std::string& fileId) const override;
  bool remove(const std::string& fileId) override;
  size_t count() const override;

 private:
  mutable std::mutex mutex_;
  std::vector<StoredFileRecord> records_;
};
