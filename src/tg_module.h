#ifndef NOTIFICATION_SERVICE_SRC_TG_MODULE_H_
#define NOTIFICATION_SERVICE_SRC_TG_MODULE_H_

#include <string>
#include <thread>

#include <tgbot/tgbot.h>

class TgModule {
 public:
  explicit TgModule(const std::string& token) : bot_(token) {
    bot_.getEvents().onCommand("ping", [this](const TgBot::Message::Ptr& msg) {
      SendMessage(msg->chat->id,
                  "pong (chat_id: " + std::to_string(msg->chat->id) + ")");
    });
  }

  void StartAsync() const {
    std::thread([this]() {
      TgBot::TgLongPoll long_poll(bot_);
      while (true) {
        long_poll.start();
      }
    }).detach();
  }

  void SendMessage(int64_t chat_id, const std::string& text) const {
    (void)bot_.getApi().sendMessage(chat_id, text);
  }

 private:
  TgBot::Bot bot_;
};

#endif  // NOTIFICATION_SERVICE_SRC_TG_MODULE_H_
