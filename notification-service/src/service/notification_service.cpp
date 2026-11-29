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

namespace {

struct EventTheme {
  const char* emoji;
  const char* badge;
  const char* title;
  const char* subtitle;
  const char* accent;
  const char* badgeBg;
  const char* ctaLabel;
};

EventTheme resolveTheme(std::string eventType) {
  for (auto& c : eventType) {
    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  }
  if (eventType == "user_registered") {
    return {"👋",
            "НОВЫЙ АККАУНТ",
            "Добро пожаловать в HSSE Диск",
            "Аккаунт создан. Загружайте файлы, смотрите видео и слушайте музыку прямо в браузере.",
            "#0061FF",
            "#EEF4FF",
            "Открыть HSSE Диск →"};
  }
  if (eventType == "tariff_changed") {
    return {"✅",
            "ТАРИФ ОБНОВЛЁН",
            "Тариф успешно изменён",
            "Новый лимит хранилища и размер файла уже активны в вашем аккаунте.",
            "#059669",
            "#ECFDF5",
            "Перейти к файлам →"};
  }
  if (eventType == "storage_warning") {
    return {"⚠️",
            "ВНИМАНИЕ",
            "Хранилище почти заполнено",
            "Свободное место подходит к концу. Освободите память или перейдите на более вместительный тариф.",
            "#D97706",
            "#FFFBEB",
            "Управлять в Telegram-боте →"};
  }
  if (eventType == "storage_full") {
    return {"🚨",
            "ЛИМИТ ИСЧЕРПАН",
            "Недостаточно места на Диске",
            "Загрузка отклонена: превышена квота тарифа. Удалите лишние файлы или смените тариф.",
            "#DC2626",
            "#FFF1F2",
            "Увеличить тариф →"};
  }
  return {"🔔",
          "УВЕДОМЛЕНИЕ",
          "Событие облачного хранилища",
          "Автоматическое уведомление о состоянии вашего облачного диска.",
          "#2563EB",
          "#EFF6FF",
          "Открыть HSSE Диск →"};
}

double parseStorageToMegabytes(const std::string& str) {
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
      if (unit.find("tb") != std::string::npos) return val * 1024.0 * 1024.0;
      if (unit.find("gb") != std::string::npos) return val * 1024.0;
      if (unit.find("mb") != std::string::npos) return val;
      if (unit.find("kb") != std::string::npos) return val / 1024.0;
      return val;
    }
  } catch (...) {
  }
  return 0.0;
}

double computeUsagePercent(const NotificationDto& dto) {
  double maxMb = parseStorageToMegabytes(dto.eventInfo.maxSize);
  double actualMb = parseStorageToMegabytes(dto.eventInfo.actualSize);
  if (maxMb > 0.0 && !dto.eventInfo.actualSize.empty() && actualMb >= 0.0) {
    double pct = (actualMb / maxMb) * 100.0;
    if (pct > 100.0) pct = 100.0;
    if (pct < 0.0) pct = 0.0;
    return pct;
  }
  return 0.0;
}

std::string buildTextProgressBar(double pct) {
  int filled = static_cast<int>((pct + 5.0) / 10.0);
  if (filled < 0) filled = 0;
  if (filled > 10) filled = 10;
  std::string bar = "[";
  for (int i = 0; i < 10; ++i) {
    bar += (i < filled) ? "█" : "░";
  }
  bar += "] ";
  std::ostringstream oss;
  oss << bar << std::fixed << std::setprecision(1) << pct << "%";
  return oss.str();
}

}  // namespace

std::string NotificationService::formatTelegramMessage(
    const NotificationDto& dto) const {
  EventTheme theme = resolveTheme(dto.eventType);
  double pct = computeUsagePercent(dto);

  std::ostringstream msg;
  msg << theme.emoji << " <b>HSSE Диск · " << theme.title << "</b>\n"
      << "<i>" << theme.subtitle << "</i>\n\n";

  if (!dto.eventInfo.actualSize.empty() || !dto.eventInfo.maxSize.empty()) {
    msg << "💾 <b>Хранилище:</b> " << dto.eventInfo.actualSize << " из "
        << dto.eventInfo.maxSize << "\n"
        << "<code>" << buildTextProgressBar(pct) << "</code>\n\n";
  }

  msg << "<blockquote>"
      << "📌 <b>Событие:</b> <code>" << dto.eventType << "</code>\n"
      << "🆔 <b>ID:</b> <code>" << dto.eventId << "</code>";
  if (!dto.timestamp.empty()) {
    msg << "\n⏰ <b>Время:</b> " << dto.timestamp;
  }
  msg << "</blockquote>";
  return msg.str();
}

std::string NotificationService::formatHtmlEmail(
    const NotificationDto& dto) const {
  std::ifstream file(templatePath_);
  if (!file.is_open()) file.open("notification-service/" + templatePath_);
  if (!file.is_open()) file.open("../" + templatePath_);
  if (!file.is_open()) file.open("../notification-service/" + templatePath_);

  std::string html;
  if (file.is_open()) {
    std::stringstream ss;
    ss << file.rdbuf();
    html = ss.str();
  } else {
    html =
        "<!DOCTYPE html><html><body><h2>{{TITLE}}</h2>"
        "<p>{{SUBTITLE}}</p>"
        "<p>User: {{USER_ID}}</p>"
        "<p>Storage: <b>{{ACTUAL_SIZE}}</b> / {{MAX_SIZE}}</p>"
        "<p>Event: {{EVENT_TYPE}} ({{EVENT_ID}})</p>"
        "<p>Time: {{TIMESTAMP}}</p>"
        "</body></html>";
  }

  EventTheme theme = resolveTheme(dto.eventType);
  double usagePercent = computeUsagePercent(dto);

  std::ostringstream pctStream;
  pctStream << std::fixed << std::setprecision(1) << usagePercent;
  std::string percentStr = pctStream.str();

  int barWidth = static_cast<int>(usagePercent);
  if (usagePercent > 0.0 && barWidth < 2) barWidth = 2;

  std::string targetUrl = botUrl_.empty() ? "https://t.me/hsse_cloud_storage_bot" : botUrl_;
  if (targetUrl.find("?start=") == std::string::npos) {
    targetUrl += "?start=" + (!dto.eventId.empty() ? dto.eventId : "storage_manage");
  }

  auto replaceAll = [&](const std::string& from, const std::string& to) {
    size_t pos = 0;
    while ((pos = html.find(from, pos)) != std::string::npos) {
      html.replace(pos, from.length(), to);
      pos += to.length();
    }
  };

  replaceAll("{{ACCENT_COLOR}}", theme.accent);
  replaceAll("{{BADGE_BG}}", theme.badgeBg);
  replaceAll("{{BADGE_TEXT}}", theme.badge);
  replaceAll("{{TITLE}}", theme.title);
  replaceAll("{{SUBTITLE}}", theme.subtitle);
  replaceAll("{{CTA_LABEL}}", theme.ctaLabel);
  replaceAll("{{CTA_URL}}", targetUrl);
  replaceAll("{{DASHBOARD_URL}}", targetUrl);
  replaceAll("{{PROGRESS_PCT}}", std::to_string(barWidth));
  replaceAll("{{EVENT_TYPE}}", dto.eventType);
  replaceAll("{{EVENT_ID}}", dto.eventId);
  replaceAll("{{USER_ID}}", dto.user.userId);
  replaceAll("{{ACTUAL_SIZE}}", dto.eventInfo.actualSize);
  replaceAll("{{MAX_SIZE}}", dto.eventInfo.maxSize);
  replaceAll("{{TIMESTAMP}}", dto.timestamp);
  replaceAll("{{USAGE_PERCENT}}", percentStr);

  return html;
}

bool NotificationService::processNotification(const NotificationDto& dto) {
  bool tgOk = true;
  if (!dto.user.tgChat.empty()) {
    tgOk = tgClient_->sendMessage(dto.user.tgChat, formatTelegramMessage(dto));
  }

  bool emailOk = true;
  if (!dto.user.email.empty()) {
    EventTheme theme = resolveTheme(dto.eventType);
    std::string subject = std::string("[HSSE Диск] ") + theme.title;
    emailOk = smtpClient_->sendEmail(dto.user.email, subject, formatHtmlEmail(dto));
  }

  if (repository_) {
    repository_->save(dto, tgOk, emailOk);
  }

  return tgOk && emailOk;
}
