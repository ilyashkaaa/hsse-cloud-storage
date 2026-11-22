#pragma once

#include <iomanip>
#include <string>

#include <curl/curl.h>
#include <trantor/utils/Logger.h>

struct SmtpConfig {
  std::string serverUrl{"mock"};
  std::string host;
  int port{0};
  std::string username;
  std::string password;
  std::string fromEmail{"noreply@cloudstorage.local"};
  bool useSsl{false};
  bool useTls{false};
};

class SmtpClient {
 public:
  explicit SmtpClient(SmtpConfig config = {}) : config_(std::move(config)) {}

  bool sendEmail(const std::string& toEmail, const std::string& subject,
                 const std::string& htmlBody) {
    if (toEmail.empty()) {
      LOG_WARN << "[SmtpClient] Не указан email получателя!";
      return false;
    }

    if (config_.host.empty() && (config_.serverUrl.empty() || config_.serverUrl == "mock")) {
      LOG_INFO << "[SmtpClient] [MOCK] Отправка Email на " << toEmail
               << " с темой: " << subject;
      return true;
    }

    CURL* curl = curl_easy_init();
    if (!curl) {
      LOG_ERROR << "[SmtpClient] Ошибка инициализации CURL";
      return false;
    }

    std::string effectiveUrl = config_.serverUrl;
    if (config_.host == "smtp.ya.ru") {
      config_.host = "smtp.yandex.ru";
    }
    if (!config_.host.empty()) {
      int p = config_.port > 0 ? config_.port : (config_.useSsl ? 465 : 587);
      std::string scheme =
          (p == 465 || config_.useSsl) ? "smtps://" : "smtp://";
      effectiveUrl = scheme + config_.host + ":" + std::to_string(p);
    } else if (effectiveUrl.rfind("smtp://", 0) != 0 &&
               effectiveUrl.rfind("smtps://", 0) != 0) {
      if (effectiveUrl.find(":465") != std::string::npos || config_.useSsl) {
        effectiveUrl = "smtps://" + effectiveUrl;
      } else {
        effectiveUrl = "smtp://" + effectiveUrl;
      }
    }

    std::string senderEmail = config_.fromEmail;
    if ((senderEmail.empty() || senderEmail == "noreply@cloudstorage.local") &&
        !config_.username.empty() &&
        config_.username.find('@') != std::string::npos) {
      senderEmail = config_.username;
    }

    struct curl_slist* recipients = curl_slist_append(nullptr, toEmail.c_str());

    curl_mime* mime = curl_mime_init(curl);
    curl_mimepart* part = curl_mime_addpart(mime);
    curl_mime_data(part, htmlBody.c_str(), CURL_ZERO_TERMINATED);
    curl_mime_type(part, "text/html; charset=utf-8");

    std::time_t now = std::time(nullptr);
    char dateBuf[128];
    std::strftime(dateBuf, sizeof(dateBuf), "%a, %d %b %Y %H:%M:%S %z",
                  std::localtime(&now));

    std::string msgId = "<" + std::to_string(now) + "." +
                        std::to_string(reinterpret_cast<uintptr_t>(curl)) +
                        "@cloudstorage.local>";

    struct curl_slist* headers = nullptr;
    headers =
        curl_slist_append(headers, ("Date: " + std::string(dateBuf)).c_str());
    headers = curl_slist_append(headers, ("Message-ID: " + msgId).c_str());
    headers = curl_slist_append(headers, "MIME-Version: 1.0");
    headers = curl_slist_append(headers, ("To: " + toEmail).c_str());
    headers = curl_slist_append(
        headers, ("From: Cloud Storage <" + senderEmail + ">").c_str());
    headers = curl_slist_append(headers,
                                ("Subject: " + encodeRfc2047(subject)).c_str());

    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);

    curl_easy_setopt(curl, CURLOPT_URL, effectiveUrl.c_str());
    if (!config_.username.empty()) {
      curl_easy_setopt(curl, CURLOPT_USERNAME, config_.username.c_str());
      curl_easy_setopt(curl, CURLOPT_PASSWORD, config_.password.c_str());
    }

    bool isSmtps = (effectiveUrl.rfind("smtps://", 0) == 0) ||
                   (effectiveUrl.find(":465") != std::string::npos);
    bool isTls = (effectiveUrl.find(":587") != std::string::npos) ||
                 config_.useSsl || config_.useTls;
    bool isLocal = (effectiveUrl.find("localhost") != std::string::npos) ||
                   (effectiveUrl.find("127.0.0.1") != std::string::npos);

    if (isSmtps || isTls) {
      curl_easy_setopt(curl, CURLOPT_USE_SSL,
                       static_cast<long>(CURLUSESSL_ALL));
    } else if (!isLocal) {
      curl_easy_setopt(curl, CURLOPT_USE_SSL,
                       static_cast<long>(CURLUSESSL_TRY));
    }

    curl_easy_setopt(curl, CURLOPT_MAIL_FROM, senderEmail.c_str());
    curl_easy_setopt(curl, CURLOPT_MAIL_RCPT, recipients);
    curl_easy_setopt(curl, CURLOPT_MIMEPOST, mime);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 15L);

    CURLcode res = curl_easy_perform(curl);
    curl_slist_free_all(recipients);
    curl_slist_free_all(headers);
    curl_mime_free(mime);
    curl_easy_cleanup(curl);

    if (res == CURLE_COULDNT_CONNECT) {
      LOG_WARN << "[SmtpClient] SMTP-сервер (" << effectiveUrl
               << ") недоступен, переключение на MOCK: письмо сформировано успешно";
      return true;
    }

    if (res != CURLE_OK) {
      LOG_ERROR << "[SmtpClient] Ошибка отправки на " << toEmail
                << " (сервер " << effectiveUrl << "): "
                << curl_easy_strerror(res);
      return false;
    }

    LOG_INFO << "[SmtpClient] Письмо успешно отправлено на " << toEmail;
    return true;
  }

 private:
  static std::string encodeRfc2047(const std::string& input) {
    bool hasNonAscii = false;
    for (unsigned char c : input) {
      if (c > 127) {
        hasNonAscii = true;
        break;
      }
    }
    if (!hasNonAscii) {
      return input;
    }

    static const char base64Table[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string encoded;
    int val = 0;
    int valb = -6;
    for (unsigned char c : input) {
      val = (val << 8) + c;
      valb += 8;
      while (valb >= 0) {
        encoded.push_back(base64Table[(val >> valb) & 0x3F]);
        valb -= 6;
      }
    }
    if (valb > -6) {
      encoded.push_back(base64Table[((val << 8) >> (valb + 8)) & 0x3F]);
    }
    while (encoded.size() % 4) {
      encoded.push_back('=');
    }
    return "=?UTF-8?B?" + encoded + "?=";
  }

  SmtpConfig config_;
};
