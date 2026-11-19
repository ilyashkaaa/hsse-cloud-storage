#pragma once

#include <memory>
#include <string>

#include <json/json.h>

#include "../client/smtp_client.h"
#include "../client/tg_client.h"
#include "../model/notification_model.h"
#include "../repository/notification_repository.h"

class NotificationService {
 public:
  NotificationService(
      std::shared_ptr<TgClient> tgClient = std::make_shared<TgClient>(),
      std::shared_ptr<SmtpClient> smtpClient = std::make_shared<SmtpClient>(),
      std::shared_ptr<INotificationRepository> repository =
          std::make_shared<InMemoryNotificationRepository>(),
      std::string templatePath = "templates/email_template.html",
      std::string botUrl = "https://t.me/hsse_cloud_storage_bot");

  static bool parseJson(const std::string& jsonStr, NotificationDto& outDto,
                        std::string& err);
  static bool parseJson(const Json::Value& root, NotificationDto& outDto,
                        std::string& err);

  std::string formatTelegramMessage(const NotificationDto& dto) const;
  std::string formatHtmlEmail(const NotificationDto& dto) const;

  bool processNotification(const NotificationDto& dto);

  std::shared_ptr<INotificationRepository> getRepository() const {
    return repository_;
  }

  void setBotUrl(std::string botUrl) {
    botUrl_ = std::move(botUrl);
  }

  const std::string& getBotUrl() const {
    return botUrl_;
  }

 private:
  std::shared_ptr<TgClient> tgClient_;
  std::shared_ptr<SmtpClient> smtpClient_;
  std::shared_ptr<INotificationRepository> repository_;
  std::string templatePath_;
  std::string botUrl_;
};
