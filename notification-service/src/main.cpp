
#include <functional>
#include <string>

#include <drogon/drogon.h>

#include "tg_module.h"

namespace {

using HttpCallback = std::function<void(const drogon::HttpResponsePtr&)>;

constexpr uint16_t kServerPort = 8080;

}

int main() {
  const char* token = std::getenv("TG_BOT_TOKEN");
  TgModule tg_module(token != nullptr ? token : "");
  tg_module.StartAsync();

  drogon::app().registerHandler(
      "/ping",
      [](const drogon::HttpRequestPtr& /*req*/, HttpCallback&& callback) {
        Json::Value response;
        response["status"] = "pong";
        callback(drogon::HttpResponse::newHttpJsonResponse(response));
      },
      {drogon::Get});

  drogon::app().registerHandler(
      "/notify",
      [&tg_module](const drogon::HttpRequestPtr& req, HttpCallback&& callback) {
        auto json = req->getJsonObject();
        int64_t chat_id = (*json)["chat_id"].asInt64();
        std::string text = (*json)["text"].asString();

        tg_module.SendMessage(chat_id, text);

        Json::Value response;
        response["ok"] = true;
        callback(drogon::HttpResponse::newHttpJsonResponse(response));
      },
      {drogon::Post});

  drogon::app().addListener("0.0.0.0", kServerPort).run();
  return 0;
}

/*
TESTS
1. curl -i http://localhost:8080/ping
2. /ping (tg-bot)
3. curl -X POST http://localhost:8080/notify \
     -H "Content-Type: application/json" \
     -d '{"chat_id": 1080462335, "text": "hello world"}'

*/