#pragma once

#include <algorithm>
#include <atomic>
#include <cctype>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>

#include <tgbot/tgbot.h>
#include <trantor/utils/Logger.h>

class TgClient {
 public:
  explicit TgClient(std::string botToken = "mock")
      : botToken_(std::move(botToken)) {
    if (!botToken_.empty() && botToken_ != "mock") {
      try {
        bot_ = std::make_unique<TgBot::Bot>(botToken_);
        setupBotHandlers();
      } catch (const std::exception& e) {
        LOG_ERROR << "[TgClient] Ошибка инициализации TgBot: " << e.what();
      }
    }
  }

  ~TgClient() {
    polling_.store(false);
  }

  void startPollingAsync() {
    if (!bot_ || polling_.exchange(true)) {
      return;
    }
    std::thread([this]() {
      LOG_INFO << "[TgClient] Запуск Telegram long-polling для регистрации @username -> chat_id";
      while (polling_.load()) {
        try {
          TgBot::TgLongPoll longPoll(*bot_);
          while (polling_.load()) {
            longPoll.start();
          }
        } catch (const std::exception& e) {
          LOG_WARN << "[TgClient] Ошибка long-polling: " << e.what();
          std::this_thread::sleep_for(std::chrono::seconds(3));
        }
      }
    }).detach();
  }

  void registerChatMapping(const std::string& username, int64_t chatId) {
    std::string key = normalizeUsername(username);
    if (key.empty()) {
      return;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    usernameToChatId_[key] = std::to_string(chatId);
    LOG_INFO << "[TgClient] Зарегистрирован маппинг Telegram @" << key
             << " -> chat_id=" << chatId;
  }

  std::string resolveChatTarget(const std::string& chatIdOrUsername) const {
    if (isNumericChatId(chatIdOrUsername)) {
      return chatIdOrUsername;
    }
    std::string key = normalizeUsername(chatIdOrUsername);
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = usernameToChatId_.find(key);
    if (it != usernameToChatId_.end()) {
      return it->second;
    }
    return chatIdOrUsername;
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

    std::string resolved = resolveChatTarget(chatIdStr);

    try {
      if (isNumericChatId(resolved)) {
        sendWithHtmlFallback(std::stoll(resolved), text);
      } else {
        std::string targetChat =
            (resolved[0] == '@' ? resolved : "@" + resolved);
        sendWithHtmlFallback(targetChat, text);
      }
      LOG_INFO << "[TgClient] ✅ Сообщение успешно доставлено в Telegram target="
               << resolved;
      return true;
    } catch (const std::exception& e) {
      LOG_ERROR << "[TgClient] ❌ Ошибка отправки в Telegram (target="
                << resolved << "): " << e.what();
      return false;
    }
  }

 private:
  void setupBotHandlers() {
    auto handleStartOrPing = [this](const TgBot::Message::Ptr& msg) {
      if (!msg || !msg->chat) {
        return;
      }
      if (msg->from && !msg->from->username.empty()) {
        registerChatMapping(msg->from->username, msg->chat->id);
      }
      if (!msg->chat->username.empty()) {
        registerChatMapping(msg->chat->username, msg->chat->id);
      }
      try {
        (void)bot_->getApi().sendMessage(
            msg->chat->id,
            "☁️ <b>Cloud Storage Bot подключен!</b>\nВаш chat_id: <code>" +
                std::to_string(msg->chat->id) + "</code>",
            nullptr, nullptr, nullptr, "HTML");
      } catch (const std::exception& e) {
        LOG_WARN << "[TgClient] Ошибка ответа на команду бота: " << e.what();
      }
    };
    bot_->getEvents().onCommand("start", handleStartOrPing);
    bot_->getEvents().onCommand("ping", handleStartOrPing);
  }

  template <typename TargetT>
  void sendWithHtmlFallback(const TargetT& target, const std::string& text) {
    try {
      (void)bot_->getApi().sendMessage(target, text, nullptr, nullptr, nullptr,
                                       "HTML");
    } catch (const std::exception& innerEx) {
      LOG_WARN << "[TgClient] Повторная попытка отправки без HTML: "
               << innerEx.what();
      (void)bot_->getApi().sendMessage(target, text);
    }
  }

  static bool isNumericChatId(const std::string& value) {
    if (value.empty()) {
      return false;
    }
    size_t start = (value[0] == '-' ? 1 : 0);
    if (start >= value.size()) {
      return false;
    }
    for (size_t i = start; i < value.size(); ++i) {
      if (!std::isdigit(static_cast<unsigned char>(value[i]))) {
        return false;
      }
    }
    return true;
  }

  static std::string normalizeUsername(std::string username) {
    if (!username.empty() && username[0] == '@') {
      username.erase(0, 1);
    }
    std::transform(username.begin(), username.end(), username.begin(),
                   [](unsigned char c) {
                     return static_cast<char>(std::tolower(c));
                   });
    return username;
  }

  std::string botToken_;
  std::unique_ptr<TgBot::Bot> bot_;
  std::atomic<bool> polling_{false};
  mutable std::mutex mutex_;
  std::unordered_map<std::string, std::string> usernameToChatId_;
};
