#include <gtest/gtest.h>

#include "../src/repository/notification_repository.h"
#include "../src/service/notification_service.h"

class NotificationServiceTest : public ::testing::Test {
 protected:
  void SetUp() override {
    auto tg = std::make_shared<TgClient>("mock");
    auto smtp = std::make_shared<SmtpClient>(
        SmtpConfig{"mock", "", 0, "", "", "test@local"});
    auto repo = std::make_shared<InMemoryNotificationRepository>();
    service = std::make_unique<NotificationService>(tg, smtp, repo);
  }
  std::unique_ptr<NotificationService> service;
};

TEST_F(NotificationServiceTest, ParseValidMiroJson) {
  std::string jsonStr = R"({
      "eventId": "evt_9f82c3d1e4b5",
      "eventType": "storage_full",
      "timestamp": "2026-11-01T11:30:00Z",
      "user": {
        "userId": "usr_71621",
        "email": "user@example.com",
        "tg_chat": "12345"
      },
      "event_info": {
        "actual_size": "25gb",
        "max_size": "27gb"
      }
    })";

  NotificationDto dto;
  std::string err;
  EXPECT_TRUE(service->parseJson(jsonStr, dto, err));
  EXPECT_TRUE(err.empty());
  EXPECT_EQ(dto.eventId, "evt_9f82c3d1e4b5");
  EXPECT_EQ(dto.eventType, "storage_full");
  EXPECT_EQ(dto.timestamp, "2026-11-01T11:30:00Z");
  EXPECT_EQ(dto.user.userId, "usr_71621");
  EXPECT_EQ(dto.user.email, "user@example.com");
  EXPECT_EQ(dto.user.tgChat, "12345");
  EXPECT_EQ(dto.eventInfo.actualSize, "25gb");
  EXPECT_EQ(dto.eventInfo.maxSize, "27gb");
}

TEST_F(NotificationServiceTest, ParseMissingEventId) {
  std::string jsonStr = R"({
      "eventType": "storage_full",
      "user": { "userId": "usr_71621" }
    })";

  NotificationDto dto;
  std::string err;
  EXPECT_FALSE(service->parseJson(jsonStr, dto, err));
  EXPECT_FALSE(err.empty());
}

TEST_F(NotificationServiceTest, ParseMalformedJson) {
  std::string malformed = "{ eventId: 123, broken... ";
  NotificationDto dto;
  std::string err;
  EXPECT_FALSE(service->parseJson(malformed, dto, err));
  EXPECT_NE(err.find("Ошибка синтаксиса"), std::string::npos);
}

TEST_F(NotificationServiceTest, FormatTelegramMessage) {
  NotificationDto dto;
  dto.eventId = "evt_001";
  dto.eventType = "storage_warning";
  dto.timestamp = "2026-11-13T12:00:00Z";
  dto.eventInfo.actualSize = "900mb";
  dto.eventInfo.maxSize = "1gb";

  std::string msg = service->formatTelegramMessage(dto);
  EXPECT_NE(msg.find("evt_001"), std::string::npos);
  EXPECT_NE(msg.find("storage_warning"), std::string::npos);
  EXPECT_NE(msg.find("900mb из 1gb"), std::string::npos);
}

TEST_F(NotificationServiceTest, FormatHtmlEmail) {
  NotificationDto dto;
  dto.eventId = "evt_002";
  dto.eventType = "storage_full";
  dto.user.userId = "usr_999";
  dto.eventInfo.actualSize = "10gb";
  dto.eventInfo.maxSize = "10gb";

  std::string html = service->formatHtmlEmail(dto);
  EXPECT_NE(html.find("<!DOCTYPE html>"), std::string::npos);
  EXPECT_NE(html.find("storage_full"), std::string::npos);
  EXPECT_NE(html.find("usr_999"), std::string::npos);
  EXPECT_NE(html.find("10gb</b> / 10gb"), std::string::npos);
}

TEST_F(NotificationServiceTest, ProcessNotificationMockSuccess) {
  NotificationDto dto;
  dto.eventId = "evt_test";
  dto.eventType = "storage_full";
  dto.user.tgChat = "12345678";
  dto.user.email = "student@example.com";
  dto.eventInfo.actualSize = "15gb";
  dto.eventInfo.maxSize = "15gb";

  EXPECT_TRUE(service->processNotification(dto));
  EXPECT_EQ(service->getRepository()->count(), 1);

  auto record = service->getRepository()->findByEventId("evt_test");
  ASSERT_TRUE(record.has_value());
  EXPECT_EQ(record->dto.eventId, "evt_test");
  EXPECT_TRUE(record->tgSent);
  EXPECT_TRUE(record->emailSent);
}

TEST(NotificationRepositoryTest, BasicOperations) {
  InMemoryNotificationRepository repo;
  EXPECT_EQ(repo.count(), 0);

  NotificationDto dto;
  dto.eventId = "evt_repo_1";
  dto.eventType = "storage_alert";

  repo.save(dto, true, false);
  EXPECT_EQ(repo.count(), 1);

  auto found = repo.findByEventId("evt_repo_1");
  ASSERT_TRUE(found.has_value());
  EXPECT_EQ(found->dto.eventId, "evt_repo_1");
  EXPECT_TRUE(found->tgSent);
  EXPECT_FALSE(found->emailSent);

  auto notFound = repo.findByEventId("non_existent");
  EXPECT_FALSE(notFound.has_value());

  auto all = repo.getAll();
  EXPECT_EQ(all.size(), 1);
}

int main(int argc, char** argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
