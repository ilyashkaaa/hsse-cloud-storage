#include "notification_service.h"

#include <fstream>
#include <iomanip>
#include <sstream>

#include <trantor/utils/Logger.h>

NotificationService::NotificationService(
    std::shared_ptr<TgClient> tgClient, std::shared_ptr<SmtpClient> smtpClient,
    std::shared_ptr<INotificationRepository> repository,
    std::string templatePath, std::string botUrl)
    : tgClient_(std::move(tgClient)),
      smtpClient_(std::move(smtpClient)),
      repository_(std::move(repository)),
      templatePath_(std::move(templatePath)),
      botUrl_(std::move(botUrl)) {}

bool NotificationService::parseJson(const std::string& jsonStr,
                                    NotificationDto& outDto, std::string& err) {
  Json::CharReaderBuilder builder;
  Json::Value root;
  std::string parseErr;
  std::istringstream stream(jsonStr);

  if (!Json::parseFromStream(builder, stream, &root, &parseErr)) {
    err = "Ошибка синтаксиса JSON: " + parseErr;
    LOG_WARN << "[NotificationService] " << err;
    return false;
  }
  return parseJson(root, outDto, err);
}

bool NotificationService::parseJson(const Json::Value& root,
                                    NotificationDto& outDto, std::string& err) {
  if (!root.isMember("eventId") || !root["eventId"].isString()) {
    err = "Поле 'eventId' отсутствует или имеет неверный тип";
    LOG_WARN << "[NotificationService] " << err;
    return false;
  }
  if (!root.isMember("eventType") || !root["eventType"].isString()) {
    err = "Поле 'eventType' отсутствует или имеет неверный тип";
    LOG_WARN << "[NotificationService] " << err;
    return false;
  }
  if (!root.isMember("user") || !root["user"].isObject()) {
    err = "Объект 'user' отсутствует или имеет неверный тип";
    LOG_WARN << "[NotificationService] " << err;
    return false;
  }

  outDto.eventId = root["eventId"].asString();
  outDto.eventType = root["eventType"].asString();
  outDto.timestamp = root.get("timestamp", "").asString();

  const auto& u = root["user"];
  outDto.user.userId = u.get("userId", "").asString();
  outDto.user.email = u.get("email", "").asString();

  if (u.isMember("tg_chat")) {
    if (u["tg_chat"].isString()) {
      outDto.user.tgChat = u["tg_chat"].asString();
    } else if (u["tg_chat"].isIntegral()) {
      outDto.user.tgChat = std::to_string(u["tg_chat"].asInt64());
    }
  }

  if (root.isMember("event_info") && root["event_info"].isObject()) {
    const auto& info = root["event_info"];
    outDto.eventInfo.actualSize = info.get("actual_size", "").asString();
    outDto.eventInfo.maxSize = info.get("max_size", "").asString();
  }

  LOG_INFO << "[NotificationService] Распарсено событие: " << outDto.eventId;
  return true;
}

std::string NotificationService::formatTelegramMessage(
    const NotificationDto& dto) const {
  std::ostringstream msg;
  msg << "🔔 <b>Уведомление Cloud Storage</b>\n\n"
      << "📌 <b>Событие:</b> " << dto.eventType << "\n"
      << "🆔 <b>Event ID:</b> <code>" << dto.eventId << "</code>\n";

  if (!dto.eventInfo.actualSize.empty() || !dto.eventInfo.maxSize.empty()) {
    msg << "💾 <b>Хранилище:</b> " << dto.eventInfo.actualSize << " из "
        << dto.eventInfo.maxSize << "\n";
  }
  if (!dto.timestamp.empty()) {
    msg << "⏰ <b>Время:</b> " << dto.timestamp << "\n";
  }

  if (dto.eventType == "user_registered") {
    msg << "\n🎉 Добро пожаловать в Cloud Storage!";
  } else {
    msg << "\nПожалуйста, освободите место или смените тариф!";
  }
  return msg.str();
}

static double parseStorageToMegabytes(const std::string& str) {
  try {
    double val = 0.0;
    std::string unit;
    std::stringstream ss(str);
    if (ss >> val) {
      ss >> unit;
      if (unit.empty()) {
        for (size_t i = 0; i < str.size(); ++i) {
          if (std::isalpha(static_cast<unsigned char>(str[i]))) {
            unit = str.substr(i);
            break;
          }
        }
      }
      for (auto& c : unit) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
      }
      if (unit.find("tb") != std::string::npos)
        return val * 1024.0 * 1024.0;
      if (unit.find("gb") != std::string::npos)
        return val * 1024.0;
      if (unit.find("mb") != std::string::npos)
        return val;
      if (unit.find("kb") != std::string::npos)
        return val / 1024.0;
      return val;
    }
  } catch (...) {
  }
  return 0.0;
}

std::string NotificationService::formatHtmlEmail(
    const NotificationDto& dto) const {
  std::ifstream file(templatePath_);
  if (!file.is_open()) {
    file.open("notification-service/" + templatePath_);
  }
  if (!file.is_open()) {
    file.open("../" + templatePath_);
  }
  if (!file.is_open()) {
    file.open("../notification-service/" + templatePath_);
  }

  std::string html;
  if (file.is_open()) {
    std::stringstream ss;
    ss << file.rdbuf();
    html = ss.str();
  } else {
    html =
        "<!DOCTYPE html><html><body><h2>Cloud Storage Notification</h2>"
        "<p>{{EVENT_TYPE}}</p>"
        "<p>User: {{USER_ID}}</p>"
        "<p>Storage: <b>{{ACTUAL_SIZE}}</b> / {{MAX_SIZE}}</p>"
        "<p>Event ID: {{EVENT_ID}}</p>"
        "<p>Time: {{TIMESTAMP}}</p>"
        "</body></html>";
  }

  double actualMb = parseStorageToMegabytes(dto.eventInfo.actualSize);
  double maxMb = parseStorageToMegabytes(dto.eventInfo.maxSize);
  double usagePercent = 95.00;
  if (maxMb > 0.0 && !dto.eventInfo.actualSize.empty() && actualMb >= 0.0) {
    usagePercent = (actualMb / maxMb) * 100.0;
    if (usagePercent > 100.0) {
      usagePercent = 100.0;
    }
    if (usagePercent < 0.0) {
      usagePercent = 0.0;
    }
  }

  std::ostringstream pctStream;
  pctStream << std::fixed << std::setprecision(2) << usagePercent;
  std::string percentStr = pctStream.str();

  auto replaceAll = [&](const std::string& from, const std::string& to) {
    size_t pos = 0;
    while ((pos = html.find(from, pos)) != std::string::npos) {
      html.replace(pos, from.length(), to);
      pos += to.length();
    }
  };

  std::string targetUrl = botUrl_;
  if (targetUrl.empty()) {
    targetUrl = "https://t.me/hsse_cloud_storage_bot";
  }
  if (targetUrl.find("?start=") == std::string::npos) {
    std::string startParam =
        !dto.eventId.empty() ? dto.eventId : "storage_manage";
    targetUrl += "?start=" + startParam;
  }

  replaceAll("{{EVENT_TYPE}}", dto.eventType);
  replaceAll("{{EVENT_ID}}", dto.eventId);
  replaceAll("{{USER_ID}}", dto.user.userId);
  replaceAll("{{ACTUAL_SIZE}}", dto.eventInfo.actualSize);
  replaceAll("{{MAX_SIZE}}", dto.eventInfo.maxSize);
  replaceAll("{{TIMESTAMP}}", dto.timestamp);
  replaceAll("{{USAGE_PERCENT}}", percentStr);
  replaceAll("{{DASHBOARD_URL}}", targetUrl);

  return html;
}

bool NotificationService::processNotification(const NotificationDto& dto) {
  bool tgOk = true;
  if (!dto.user.tgChat.empty()) {
    tgOk = tgClient_->sendMessage(dto.user.tgChat, formatTelegramMessage(dto));
  }

  bool emailOk = true;
  if (!dto.user.email.empty()) {
    std::string subject = "[Cloud Storage] Уведомление: " + dto.eventType;
    emailOk =
        smtpClient_->sendEmail(dto.user.email, subject, formatHtmlEmail(dto));
  }

  if (repository_) {
    repository_->save(dto, tgOk, emailOk);
  }

  return tgOk && emailOk;
}
