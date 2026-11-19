#pragma once

#include <string>

struct UserDto {
  std::string userId;
  std::string email;
  std::string tgChat;
};

struct EventInfoDto {
  std::string actualSize;
  std::string maxSize;
};

struct NotificationDto {
  std::string eventId;
  std::string eventType;
  std::string timestamp;
  UserDto user;
  EventInfoDto eventInfo;
};
