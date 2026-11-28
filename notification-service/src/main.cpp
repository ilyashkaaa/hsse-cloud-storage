#include <cstdlib>
#include <fstream>
#include <string>

#include <drogon/drogon.h>

#include "client/smtp_client.h"
#include "client/tg_client.h"
#include "controller/notification_controller.h"
#include "repository/notification_repository.h"
#include "service/notification_service.h"

static void loadEnvFile(const std::string& path = ".env") {
  std::ifstream f(path);
  if (!f.is_open()) {
    f.open("notification-service/" + path);
  }
  if (!f.is_open()) {
    f.open("../" + path);
  }
  if (!f.is_open()) {
    f.open("../notification-service/" + path);
  }
  if (!f.is_open()) {
    return;
  }
  std::string line;
  while (std::getline(f, line)) {
    if (line.empty() || line[0] == '#') {
      continue;
    }
    auto eq = line.find('=');
    if (eq == std::string::npos) {
      continue;
    }
    std::string key = line.substr(0, eq);
    std::string val = line.substr(eq + 1);
    while (!key.empty() && (key.back() == ' ' || key.back() == '\r')) {
      key.pop_back();
    }
    while (!val.empty() && (val.back() == ' ' || val.back() == '\r')) {
      val.pop_back();
    }
    if (val.size() >= 2 && val.front() == '"' && val.back() == '"') {
      val = val.substr(1, val.size() - 2);
    }
    setenv(key.c_str(), val.c_str(), 1);
  }
}

int main() {
  trantor::Logger::setLogLevel(trantor::Logger::kInfo);

  loadEnvFile();

  std::string host = "0.0.0.0";
  uint16_t port = 8081;
  std::string tgToken = "mock";
  std::string botUrl = "https://t.me/hsse_cloud_storage_bot";
  SmtpConfig smtpCfg;

  std::ifstream cfgFile("config.json");
  if (!cfgFile.is_open()) {
    cfgFile.open("notification-service/config.json");
  }
  if (!cfgFile.is_open()) {
    cfgFile.open("../config.json");
  }
  if (!cfgFile.is_open()) {
    cfgFile.open("../notification-service/config.json");
  }

  if (cfgFile.is_open()) {
    Json::Value root;
    Json::CharReaderBuilder b;
    std::string err;
    if (Json::parseFromStream(b, cfgFile, &root, &err)) {
      if (root.isMember("server")) {
        host = root["server"].get("host", host).asString();
        port = static_cast<uint16_t>(root["server"].get("port", port).asUInt());
      }
      if (root.isMember("telegram")) {
        if (root["telegram"].isMember("token")) {
          tgToken = root["telegram"]["token"].asString();
        } else if (root["telegram"].isMember("bot_token")) {
          tgToken = root["telegram"]["bot_token"].asString();
        }
        if (root["telegram"].isMember("bot_url")) {
          botUrl = root["telegram"]["bot_url"].asString();
        } else if (root["telegram"].isMember("bot_username")) {
          botUrl =
              "https://t.me/" + root["telegram"]["bot_username"].asString();
        }
      }
      if (root.isMember("smtp")) {
        smtpCfg.serverUrl = root["smtp"].get("server_url", "mock").asString();
        smtpCfg.host = root["smtp"].get("host", "").asString();
        smtpCfg.port = root["smtp"].get("port", 0).asInt();
        smtpCfg.username = root["smtp"].get("username", "").asString();
        smtpCfg.password = root["smtp"].get("password", "").asString();
        smtpCfg.fromEmail = root["smtp"]
                                .get("from_email", "noreply@cloudstorage.local")
                                .asString();
        smtpCfg.useSsl = root["smtp"].get("use_ssl", false).asBool();
      }
    }
  }

  if (const char* h = std::getenv("SERVER_HOST")) {
    host = h;
  }
  if (const char* p = std::getenv("SERVER_PORT")) {
    port = static_cast<uint16_t>(std::stoi(p));
  }
  if (const char* t = std::getenv("TG_BOT_TOKEN")) {
    tgToken = t;
  }
  if (const char* u = std::getenv("BOT_URL")) {
    botUrl = u;
  } else if (const char* b = std::getenv("TG_BOT_USERNAME")) {
    botUrl = "https://t.me/" + std::string(b);
  }
  if (const char* s = std::getenv("SMTP_SERVER_URL")) {
    smtpCfg.serverUrl = s;
  }
  if (const char* h = std::getenv("SMTP_HOST")) {
    smtpCfg.host = h;
  }
  if (const char* p = std::getenv("SMTP_PORT")) {
    smtpCfg.port = std::stoi(p);
  }
  if (const char* u = std::getenv("SMTP_USERNAME")) {
    smtpCfg.username = u;
  } else if (const char* u2 = std::getenv("SMTP_USER")) {
    smtpCfg.username = u2;
  }
  if (const char* pwd = std::getenv("SMTP_PASSWORD")) {
    smtpCfg.password = pwd;
  } else if (const char* pwd2 = std::getenv("SMTP_PASS")) {
    smtpCfg.password = pwd2;
  }
  if (const char* f = std::getenv("SMTP_FROM_EMAIL")) {
    smtpCfg.fromEmail = f;
  } else if (const char* f2 = std::getenv("SMTP_FROM")) {
    smtpCfg.fromEmail = f2;
  }
  if (const char* ssl = std::getenv("SMTP_USE_SSL")) {
    std::string s(ssl);
    smtpCfg.useSsl = (s == "1" || s == "true" || s == "TRUE");
  }

  auto tgClient = std::make_shared<TgClient>(tgToken);
  auto smtpClient = std::make_shared<SmtpClient>(smtpCfg);
  auto repository = std::make_shared<InMemoryNotificationRepository>();
  auto service = std::make_shared<NotificationService>(
      tgClient, smtpClient, repository, "templates/email_template.html",
      botUrl);

  NotificationController::setService(service);

  if (tgToken.empty() || tgToken == "mock") {
    LOG_WARN << "[NotificationService] ⚠️ TG_BOT_TOKEN не задан (режим MOCK). Уведомления в Telegram не отправляются в реальную сеть.";
  } else {
    LOG_INFO << "[NotificationService] ✅ Telegram Bot подключен (токен настроен, длина=" << tgToken.size() << ").";
    tgClient->startPollingAsync();
  }

  if (smtpCfg.serverUrl == "mock" && smtpCfg.host.empty()) {
    LOG_WARN << "[NotificationService] ⚠️ SMTP не настроен (режим MOCK). Email не отправляются в реальную сеть.";
  } else {
    LOG_INFO << "[NotificationService] ✅ SMTP настроен на: "
             << (!smtpCfg.host.empty() ? smtpCfg.host : smtpCfg.serverUrl);
  }

  LOG_INFO << "Запуск NotificationService на http://" << host << ":" << port;

  drogon::app()
      .addListener(host, port)
      .setUploadPath("/tmp")
      .setThreadNum(2)
      .run();

  return 0;
}
