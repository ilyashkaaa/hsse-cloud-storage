#include <fstream>

#include <drogon/utils/Utilities.h>
#include <gtest/gtest.h>

#include "../src/client/s3_client.h"
#include "../src/repository/storage_repository.h"
#include "../src/service/storage_service.h"

class StorageServiceTest : public ::testing::Test {
 protected:
  void SetUp() override {
    auto s3 = std::make_shared<S3Client>(S3Config{"mock"});
    auto repo = std::make_shared<InMemoryStorageRepository>();
    service = std::make_unique<StorageService>(s3, repo);
  }

  std::unique_ptr<StorageService> service;
};

TEST_F(StorageServiceTest, ParseValidJson) {
  std::string jsonStr = R"({
    "fileId": "file_101",
    "fileName": "document.txt",
    "contentType": "text/plain",
    "userId": "usr_71621",
    "content": "raw_or_base64_data"
  })";

  FileDto dto;
  std::string err;
  EXPECT_TRUE(StorageService::parseJson(jsonStr, dto, err));
  EXPECT_TRUE(err.empty());
  EXPECT_EQ(dto.fileId, "file_101");
  EXPECT_EQ(dto.fileName, "document.txt");
  EXPECT_EQ(dto.contentType, "text/plain");
  EXPECT_EQ(dto.userId, "usr_71621");
  EXPECT_EQ(dto.content, "raw_or_base64_data");
}

TEST_F(StorageServiceTest, ParseMissingFileId) {
  std::string jsonStr = R"({
    "fileName": "photo.png",
    "content": "data"
  })";

  FileDto dto;
  std::string err;
  EXPECT_FALSE(StorageService::parseJson(jsonStr, dto, err));
  EXPECT_FALSE(err.empty());
}

TEST_F(StorageServiceTest, ParseMalformedJson) {
  std::string malformed = "{ fileId: 101, broken... ";
  FileDto dto;
  std::string err;
  EXPECT_FALSE(StorageService::parseJson(malformed, dto, err));
  EXPECT_NE(err.find("Ошибка синтаксиса"), std::string::npos);
}

TEST_F(StorageServiceTest, RealImageFileSaveReadDelete) {
  std::vector<std::string> candidatePaths = {
      "../tests/fixtures/real_image.png",
      "tests/fixtures/real_image.png",
      "storage-service/tests/fixtures/real_image.png",
      "../storage-service/tests/fixtures/real_image.png",
      "/app/tests/fixtures/real_image.png",
      "/app/storage-service/tests/fixtures/real_image.png"
  };

  std::string originalImageBytes;
  for (const auto& path : candidatePaths) {
    std::ifstream f(path, std::ios::binary);
    if (f.is_open()) {
      originalImageBytes.assign((std::istreambuf_iterator<char>(f)),
                                std::istreambuf_iterator<char>());
      if (!originalImageBytes.empty()) {
        break;
      }
    }
  }

  if (originalImageBytes.empty()) {
    static const unsigned char dummyPng[] = {
        0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d,
        0x49, 0x48, 0x44, 0x52, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01,
        0x08, 0x06, 0x00, 0x00, 0x00, 0x1f, 0x15, 0xc4, 0x89, 0x00, 0x00, 0x00,
        0x0a, 0x49, 0x44, 0x41, 0x54, 0x78, 0x9c, 0x63, 0x00, 0x01, 0x00, 0x00,
        0x05, 0x00, 0x01, 0x0d, 0x0a, 0x2d, 0xb4, 0x00, 0x00, 0x00, 0x00, 0x49,
        0x45, 0x4e, 0x44, 0xae, 0x42, 0x60, 0x82};
    originalImageBytes.assign(reinterpret_cast<const char*>(dummyPng),
                              sizeof(dummyPng));
  }

  ASSERT_GT(originalImageBytes.size(), 0);
  EXPECT_EQ(originalImageBytes.substr(0, 4), "\x89PNG");

  std::string base64Image = drogon::utils::base64Encode(
      reinterpret_cast<const unsigned char*>(originalImageBytes.data()),
      originalImageBytes.size());

  std::string jsonPayload =
      "{\n"
      "  \"fileId\": \"real_img_001\",\n"
      "  \"fileName\": \"nature.png\",\n"
      "  \"contentType\": \"image/png\",\n"
      "  \"userId\": \"usr_designer\",\n"
      "  \"content\": \"" +
      base64Image +
      "\"\n"
      "}";

  FileDto parsedDto;
  std::string err;
  ASSERT_TRUE(StorageService::parseJson(jsonPayload, parsedDto, err));
  EXPECT_EQ(parsedDto.content.size(), originalImageBytes.size());

  FileEntry entry;
  ASSERT_TRUE(service->saveFile(parsedDto, entry));
  EXPECT_EQ(entry.key, "usr_designer/real_img_001_nature.png");
  EXPECT_EQ(entry.size, originalImageBytes.size());

  FileDto downloadedDto;
  ASSERT_TRUE(service->getFile("real_img_001", downloadedDto));
  EXPECT_EQ(downloadedDto.content.size(), originalImageBytes.size());
  EXPECT_EQ(downloadedDto.content, originalImageBytes);
  EXPECT_EQ(downloadedDto.contentType, "image/png");

  ASSERT_TRUE(service->deleteFile("real_img_001"));
  EXPECT_FALSE(service->getFile("real_img_001", downloadedDto));
}

TEST(StorageRepositoryTest, BasicOperations) {
  InMemoryStorageRepository repo;
  EXPECT_EQ(repo.count(), 0);

  FileDto dto{"f1", "test.txt", "text/plain", "u1", "hello"};
  FileEntry entry{"bucket", "u1/f1_test.txt", "text/plain", 5, "etag"};

  repo.save(dto, entry);
  EXPECT_EQ(repo.count(), 1);

  auto found = repo.findByFileId("f1");
  ASSERT_TRUE(found.has_value());
  EXPECT_EQ(found->dto.fileId, "f1");
  EXPECT_EQ(found->entry.key, "u1/f1_test.txt");

  EXPECT_TRUE(repo.remove("f1"));
  EXPECT_EQ(repo.count(), 0);
  EXPECT_FALSE(repo.findByFileId("f1").has_value());
}
