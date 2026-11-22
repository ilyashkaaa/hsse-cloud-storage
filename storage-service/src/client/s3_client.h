#pragma once

#include <string>
#include <unordered_map>
#include <utility>

#include <curl/curl.h>
#include <trantor/utils/Logger.h>

#include "../model/storage_model.h"

struct S3Config {
  std::string endpoint{"http://127.0.0.1:9000"};
  std::string accessKey{"rustfsadmin"};
  std::string secretKey{"rustfsadmin"};
  std::string region{"us-east-1"};
  std::string bucket{"hsse-cloud-storage"};
};

class S3Client {
 public:
  explicit S3Client(S3Config config = {}) : config_(std::move(config)) {}
  virtual ~S3Client() = default;

  virtual bool putObject(const std::string& key, const std::string& data,
                         const std::string& contentType, FileEntry& outEntry) {
    if (config_.endpoint.empty() || config_.endpoint == "mock") {
      mockStorage_[key] = {data, contentType};
      outEntry.bucket = config_.bucket;
      outEntry.key = key;
      outEntry.contentType = contentType;
      outEntry.size = data.size();
      outEntry.etag = "\"mock-etag\"";
      LOG_INFO << "[S3Client] [MOCK] PUT s3://" << config_.bucket << "/" << key
               << " (" << data.size() << " байт)";
      return true;
    }

    CURL* curl = curl_easy_init();
    if (!curl) {
      LOG_ERROR << "[S3Client] Ошибка инициализации CURL";
      return false;
    }

    std::string url = config_.endpoint + "/" + config_.bucket + "/" + key;
    std::string auth = config_.accessKey + ":" + config_.secretKey;

    struct curl_slist* headers = nullptr;
    if (!contentType.empty()) {
      headers =
          curl_slist_append(headers, ("Content-Type: " + contentType).c_str());
    }

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, "PUT");
    curl_easy_setopt(curl, CURLOPT_USERPWD, auth.c_str());
    curl_easy_setopt(curl, CURLOPT_AWS_SIGV4,
                     ("aws:amz:" + config_.region + ":s3").c_str());
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, data.data());
    curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE,
                     static_cast<long>(data.size()));

    CURLcode res = curl_easy_perform(curl);
    long httpCode = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &httpCode);

    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);

    if (res != CURLE_OK || httpCode < 200 || httpCode >= 300) {
      if (res == CURLE_COULDNT_CONNECT) {
        LOG_WARN << "[S3Client] S3 недоступен (" << config_.endpoint
                 << "). Используется in-memory MOCK хранилище.";
        mockStorage_[key] = {data, contentType};
        outEntry.bucket = config_.bucket;
        outEntry.key = key;
        outEntry.contentType = contentType;
        outEntry.size = data.size();
        outEntry.etag = "\"mock-etag\"";
        return true;
      }
      LOG_ERROR << "[S3Client] Ошибка загрузки в RustFS S3: " << url
                << " (HTTP " << httpCode << ")";
      return false;
    }

    outEntry.bucket = config_.bucket;
    outEntry.key = key;
    outEntry.contentType = contentType;
    outEntry.size = data.size();
    outEntry.etag = "\"s3-etag\"";
    LOG_INFO << "[S3Client] Успешно загружен объект в RustFS S3: " << key;
    return true;
  }

  virtual bool getObject(const std::string& key, std::string& outData,
                         std::string& outContentType) {
    if (config_.endpoint.empty() || config_.endpoint == "mock") {
      auto it = mockStorage_.find(key);
      if (it == mockStorage_.end()) {
        LOG_WARN << "[S3Client] [MOCK] Объект не найден: " << key;
        return false;
      }
      outData = it->second.first;
      outContentType = it->second.second;
      LOG_INFO << "[S3Client] [MOCK] GET s3://" << config_.bucket << "/" << key;
      return true;
    }

    CURL* curl = curl_easy_init();
    if (!curl)
      return false;

    std::string url = config_.endpoint + "/" + config_.bucket + "/" + key;
    std::string auth = config_.accessKey + ":" + config_.secretKey;

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_USERPWD, auth.c_str());
    curl_easy_setopt(curl, CURLOPT_AWS_SIGV4,
                     ("aws:amz:" + config_.region + ":s3").c_str());

    auto writeCb =
        +[](void* contents, size_t size, size_t nmemb, void* userp) -> size_t {
      auto* s = static_cast<std::string*>(userp);
      s->append(static_cast<char*>(contents), size * nmemb);
      return size * nmemb;
    };
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, writeCb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &outData);

    CURLcode res = curl_easy_perform(curl);
    long httpCode = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &httpCode);
    curl_easy_cleanup(curl);

    if (res != CURLE_OK || httpCode != 200) {
      if (res == CURLE_COULDNT_CONNECT) {
        auto it = mockStorage_.find(key);
        if (it != mockStorage_.end()) {
          outData = it->second.first;
          outContentType = it->second.second;
          return true;
        }
      }
      LOG_WARN << "[S3Client] Объект не найден в RustFS S3: " << url;
      return false;
    }

    outContentType = "image/png";
    return true;
  }

  virtual bool deleteObject(const std::string& key) {
    if (config_.endpoint.empty() || config_.endpoint == "mock") {
      mockStorage_.erase(key);
      LOG_INFO << "[S3Client] [MOCK] DELETE s3://" << config_.bucket << "/"
               << key;
      return true;
    }

    CURL* curl = curl_easy_init();
    if (!curl)
      return false;

    std::string url = config_.endpoint + "/" + config_.bucket + "/" + key;
    std::string auth = config_.accessKey + ":" + config_.secretKey;

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, "DELETE");
    curl_easy_setopt(curl, CURLOPT_USERPWD, auth.c_str());
    curl_easy_setopt(curl, CURLOPT_AWS_SIGV4,
                     ("aws:amz:" + config_.region + ":s3").c_str());

    CURLcode res = curl_easy_perform(curl);
    long httpCode = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &httpCode);
    curl_easy_cleanup(curl);

    if (res == CURLE_COULDNT_CONNECT) {
      mockStorage_.erase(key);
      return true;
    }

    return (res == CURLE_OK && (httpCode == 200 || httpCode == 204));
  }

  const S3Config& getConfig() const {
    return config_;
  }

 private:
  S3Config config_;
  std::unordered_map<std::string, std::pair<std::string, std::string>>
      mockStorage_;
};
