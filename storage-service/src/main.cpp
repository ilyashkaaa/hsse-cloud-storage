#include <cstdlib>
#include <fstream>
#include <memory>
#include <string>

#include <drogon/drogon.h>
#include <trantor/utils/Logger.h>

#include "client/s3_client.h"
#include "controller/drive_controller.h"
#include "controller/storage_controller.h"
#include "repository/pg_client.h"
#include "repository/storage_repository.h"
#include "service/storage_service.h"

static void loadEnvFile(const std::string& path = ".env") {
  std::ifstream f(path);
  if (!f.is_open()) {
    f.open("../" + path);
  }
  if (!f.is_open()) {
    f.open("storage-service/" + path);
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
    setenv(key.c_str(), val.c_str(), 0);
  }
}

int main() {
  trantor::Logger::setLogLevel(trantor::Logger::kInfo);

  loadEnvFile();

  std::string host = "0.0.0.0";
  uint16_t port = 8082;
  S3Config s3Cfg;

  std::ifstream cfgFile("config.json");
  if (!cfgFile.is_open()) {
    cfgFile.open("storage-service/config.json");
  }
  if (!cfgFile.is_open()) {
    cfgFile.open("../config.json");
  }
  if (!cfgFile.is_open()) {
    cfgFile.open("../storage-service/config.json");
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
      if (root.isMember("s3")) {
        s3Cfg.endpoint = root["s3"].get("endpoint", s3Cfg.endpoint).asString();
        s3Cfg.accessKey =
            root["s3"].get("access_key", s3Cfg.accessKey).asString();
        s3Cfg.secretKey =
            root["s3"].get("secret_key", s3Cfg.secretKey).asString();
        s3Cfg.region = root["s3"].get("region", s3Cfg.region).asString();
        s3Cfg.bucket = root["s3"].get("bucket", s3Cfg.bucket).asString();
      }
    }
  }

  if (const char* h = std::getenv("STORAGE_SERVER_HOST"))
    host = h;
  else if (const char* h = std::getenv("SERVER_HOST"))
    host = h;

  if (const char* p = std::getenv("STORAGE_SERVER_PORT"))
    port = static_cast<uint16_t>(std::atoi(p));
  else if (const char* p = std::getenv("SERVER_PORT"))
    port = static_cast<uint16_t>(std::atoi(p));

  if (const char* ep = std::getenv("S3_ENDPOINT"))
    s3Cfg.endpoint = ep;
  if (const char* ak = std::getenv("S3_ACCESS_KEY"))
    s3Cfg.accessKey = ak;
  if (const char* sk = std::getenv("S3_SECRET_KEY"))
    s3Cfg.secretKey = sk;
  if (const char* b = std::getenv("S3_BUCKET"))
    s3Cfg.bucket = b;

  LOG_INFO << "[StorageService] Слушаем " << host << ":" << port;
  LOG_INFO << "[StorageService] RustFS S3 endpoint: " << s3Cfg.endpoint
           << ", bucket: " << s3Cfg.bucket;

  auto s3Client = std::make_shared<S3Client>(s3Cfg);
  auto repository = std::make_shared<InMemoryStorageRepository>();
  auto service = std::make_shared<StorageService>(s3Client, repository);
  auto pgClient = std::make_shared<PgClient>(PgClient::connInfoFromEnv());
  pgClient->ensureSchema();

  std::string coreUrl = "http://core:8080";
  if (const char* v = std::getenv("CORE_URL")) coreUrl = v;
  std::string notificationUrl = "http://notification-service:8081/api/v1/notification";
  if (const char* v = std::getenv("NOTIFICATION_URL")) notificationUrl = v;

  StorageController::setService(service);
  DriveController::configure(s3Client, pgClient, coreUrl, notificationUrl);

  auto applyCors = [](const drogon::HttpRequestPtr& req,
                      const drogon::HttpResponsePtr& resp) {
    std::string origin = req->getHeader("origin");
    resp->addHeader("Access-Control-Allow-Origin", origin.empty() ? "*" : origin);
    resp->addHeader("Vary", "Origin");
    resp->addHeader("Access-Control-Allow-Methods",
                    "GET, POST, PUT, DELETE, OPTIONS");
    resp->addHeader("Access-Control-Allow-Headers",
                    "Content-Type, Authorization, Range");
    resp->addHeader("Access-Control-Expose-Headers",
                    "Content-Disposition, Content-Range, Accept-Ranges, Content-Length");
    resp->addHeader("Access-Control-Allow-Private-Network", "true");
  };

  drogon::app().registerPreRoutingAdvice(
      [applyCors](const drogon::HttpRequestPtr& req,
                  drogon::AdviceCallback&& acb,
                  drogon::AdviceChainCallback&& accb) {
        if (req->method() == drogon::Options) {
          auto resp = drogon::HttpResponse::newHttpResponse();
          resp->setStatusCode(drogon::k204NoContent);
          applyCors(req, resp);
          acb(resp);
          return;
        }
        accb();
      });

  drogon::app().registerPostHandlingAdvice(
      [applyCors](const drogon::HttpRequestPtr& req,
                  const drogon::HttpResponsePtr& resp) {
        applyCors(req, resp);
      });

  drogon::app()
      .setClientMaxBodySize(64ULL * 1024 * 1024)
      .setClientMaxMemoryBodySize(64ULL * 1024 * 1024)
      .addListener(host, port)
      .run();

  return 0;
}
