#pragma once

#include <memory>
#include <string>

#include <tgbot/tgbot.h>
#include <trantor/utils/Logger.h>

class TgClient {
 public:
  explicit TgClient(std::string botToken = "mock")
      : botToken_(std::move(botToken)) {
    if (!botToken_.empty() && botToken_ != "mock") {
      try {
        bot_ = std::make_unique<TgBot::Bot>(botToken_);
      } catch (const std::exception& e) {
        LOG_ERROR << "[TgClient] Ошибка инициализации TgBot: " << e.what();
      }
    }
  }

  bool sendMessage(const std::string& chatIdStr, const std::string& text) {
    if (chatIdStr.empty()) {
      LOG_WARN << "[TgClient] Не указан chatId";
      return false;
    }

    if (botToken_.empty() || botToken_ == "mock" || !bot_) {
      LOG_INFO << "[TgClient] [MOCK] chat_id=" << chatIdStr << " : " << text;
      return true;
    }

    try {
      bool isNumeric = !chatIdStr.empty();
      for (size_t i = (chatIdStr[0] == '-' ? 1 : 0); i < chatIdStr.size(); ++i) {
        if (!std::isdigit(static_cast<unsigned char>(chatIdStr[i]))) {
          isNumeric = false;
          break;
        }
      }

      if (isNumeric) {
        int64_t chatId = std::stoll(chatIdStr);
        try {
          (void)bot_->getApi().sendMessage(chatId, text, nullptr, nullptr, nullptr,
                                           "HTML");
        } catch (const std::exception& innerEx) {
          LOG_WARN << "[TgClient] Повторная попытка отправки без HTML: "
                   << innerEx.what();
          (void)bot_->getApi().sendMessage(chatId, text);
        }
      } else {
        std::string targetChat = (chatIdStr[0] == '@' ? chatIdStr : "@" + chatIdStr);
        try {
          (void)bot_->getApi().sendMessage(targetChat, text, nullptr, nullptr, nullptr,
                                           "HTML");
        } catch (const std::exception& innerEx) {
          LOG_WARN << "[TgClient] Повторная попытка отправки без HTML: "
                   << innerEx.what();
          (void)bot_->getApi().sendMessage(targetChat, text);
        }
      }
      LOG_INFO << "[TgClient] ✅ Сообщение успешно доставлено в Telegram chat_id="
               << chatIdStr;
      return true;
    } catch (const std::exception& e) {
      LOG_ERROR << "[TgClient] ❌ Ошибка отправки в Telegram (chat_id="
                << chatIdStr << "): " << e.what();
      return false;
    }
  }

 private:
  std::string botToken_;
  std::unique_ptr<TgBot::Bot> bot_;
};
