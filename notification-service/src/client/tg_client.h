#pragma once

#include <algorithm>
#include <atomic>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <unordered_map>

#include <tgbot/tgbot.h>
#include <trantor/utils/Logger.h>

class TgClient {
 public:
  explicit TgClient(std::string botToken = "mock",
                    std::string storePath = "/app/data/tg_chats.tsv")
      : botToken_(std::move(botToken)), storePath_(std::move(storePath)) {
    loadMappings();
    if (!botToken_.empty() && botToken_ != "mock") {
      try {
        bot_ = std::make_unique<TgBot::Bot>(botToken_);
        setupBotHandlers();
      } catch (const std::exception& e) {
        LOG_ERROR << "[TgClient] Ошибка инициализации TgBot: " << e.what();
      }
    }
  }

  ~TgClient() { polling_.store(false); }

  void startPollingAsync() {
    if (!bot_ || polling_.exchange(true)) return;
    std::thread([this]() {
      try {
        auto me = bot_->getApi().getMe();
        if (me && !me->username.empty()) {
          LOG_INFO << "[TgClient] Бот @" << me->username << " запущен (long-polling)";
        }
      } catch (const std::exception& e) {
        LOG_WARN << "[TgClient] Не удалось получить getMe: " << e.what();
      }
      while (polling_.load()) {
        try {
          TgBot::TgLongPoll longPoll(*bot_);
          while (polling_.load()) longPoll.start();
        } catch (const std::exception& e) {
          LOG_WARN << "[TgClient] Ошибка long-polling: " << e.what();
          std::this_thread::sleep_for(std::chrono::seconds(3));
        }
      }
    }).detach();
  }

  void registerChatMapping(const std::string& username, int64_t chatId) {
    std::string key = normalizeUsername(username);
    if (key.empty()) return;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      auto val = std::to_string(chatId);
      if (usernameToChatId_[key] == val) return;
      usernameToChatId_[key] = val;
      saveMappingsLocked();
    }
    LOG_INFO << "[TgClient] Зарегистрирован @username: @" << key
             << " -> chat_id=" << chatId;
  }

  std::string resolveChatTarget(const std::string& chatIdOrUsername) const {
    if (isNumericChatId(chatIdOrUsername)) return chatIdOrUsername;
    std::string key = normalizeUsername(chatIdOrUsername);
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = usernameToChatId_.find(key);
    return (it != usernameToChatId_.end()) ? it->second : chatIdOrUsername;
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
    if (!isNumericChatId(resolved)) {
      LOG_WARN << "[TgClient] Нет сохранённого chat_id для @"
               << normalizeUsername(resolved)
               << " (пользователь должен написать /start боту)";
      return false;
    }

    try {
      sendWithHtmlFallback(std::stoll(resolved), text);
      LOG_INFO << "[TgClient] ✅ Доставлено в Telegram chat_id=" << resolved;
      return true;
    } catch (const std::exception& e) {
      LOG_ERROR << "[TgClient] ❌ Ошибка отправки в Telegram (chat_id="
                << resolved << "): " << e.what();
      return false;
    }
  }

 private:
  void setupBotHandlers() {
    bot_->getEvents().onAnyMessage([this](const TgBot::Message::Ptr& msg) {
      if (!msg || !msg->chat) return;
      bool isNew = false;
      auto recordIf = [&](const std::string& uname) {
        std::string key = normalizeUsername(uname);
        if (key.empty()) return;
        std::lock_guard<std::mutex> lock(mutex_);
        auto val = std::to_string(msg->chat->id);
        if (usernameToChatId_[key] != val) {
          usernameToChatId_[key] = val;
          saveMappingsLocked();
          isNew = true;
        }
      };
      if (msg->from && !msg->from->username.empty()) recordIf(msg->from->username);
      if (!msg->chat->username.empty()) recordIf(msg->chat->username);

      if (isNew) {
        LOG_INFO << "[TgClient] Сохранён новый чат: id=" << msg->chat->id;
      }

      if (msg->text.rfind("/start", 0) == 0 || msg->text.rfind("/ping", 0) == 0) {
        try {
          std::string uname = (msg->from && !msg->from->username.empty())
                                  ? ("@" + msg->from->username)
                                  : "ваш аккаунт";
          (void)bot_->getApi().sendMessage(
              msg->chat->id,
              "☁️ <b>HSSE Диск подключён!</b>\n\n"
              "Привязан профиль: <b>" + uname + "</b>\n"
              "Ваш chat_id: <code>" + std::to_string(msg->chat->id) + "</code>\n\n"
              "Теперь уведомления о регистрации, смене тарифа и квоте будут приходить сюда.",
              nullptr, nullptr, nullptr, "HTML");
        } catch (const std::exception& e) {
          LOG_WARN << "[TgClient] Ошибка ответа на /start: " << e.what();
        }
      }
    });
  }

  void sendWithHtmlFallback(int64_t chatId, const std::string& text) {
    try {
      (void)bot_->getApi().sendMessage(chatId, text, nullptr, nullptr, nullptr,
                                       "HTML");
    } catch (const std::exception& innerEx) {
      LOG_WARN << "[TgClient] Повторная попытка отправки без HTML: "
               << innerEx.what();
      (void)bot_->getApi().sendMessage(chatId, text);
    }
  }

  void loadMappings() {
    std::ifstream in(storePath_);
    if (!in.is_open()) return;
    std::string line;
    while (std::getline(in, line)) {
      auto tab = line.find('\t');
      if (tab == std::string::npos) continue;
      std::string k = normalizeUsername(line.substr(0, tab));
      std::string v = line.substr(tab + 1);
      if (!k.empty() && isNumericChatId(v)) usernameToChatId_[k] = v;
    }
    LOG_INFO << "[TgClient] Загружено Telegram-чатов из файла: "
             << usernameToChatId_.size();
  }

  void saveMappingsLocked() {
    try {
      std::filesystem::path p(storePath_);
      if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path());
      std::ofstream out(storePath_, std::ios::trunc);
      for (const auto& [k, v] : usernameToChatId_) {
        out << k << '\t' << v << '\n';
      }
    } catch (const std::exception& e) {
      LOG_WARN << "[TgClient] Не удалось сохранить tg_chats.tsv: " << e.what();
    }
  }

  static bool isNumericChatId(const std::string& value) {
    if (value.empty()) return false;
    size_t start = (value[0] == '-' ? 1 : 0);
    if (start >= value.size()) return false;
    for (size_t i = start; i < value.size(); ++i) {
      if (!std::isdigit(static_cast<unsigned char>(value[i]))) return false;
    }
    return true;
  }

  static std::string normalizeUsername(std::string username) {
    if (!username.empty() && username[0] == '@') username.erase(0, 1);
    std::transform(username.begin(), username.end(), username.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return username;
  }

  std::string botToken_;
  std::string storePath_;
  std::unique_ptr<TgBot::Bot> bot_;
  std::atomic<bool> polling_{false};
  mutable std::mutex mutex_;
  std::unordered_map<std::string, std::string> usernameToChatId_;
};
