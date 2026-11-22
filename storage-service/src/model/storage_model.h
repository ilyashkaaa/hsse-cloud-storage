#pragma once

#include <string>

struct FileDto {
  std::string fileId;
  std::string fileName;
  std::string contentType{"application/octet-stream"};
  std::string userId;
  std::string content;
};

struct FileEntry {
  std::string bucket;
  std::string key;
  std::string contentType;
  size_t size{0};
  std::string etag;
};
