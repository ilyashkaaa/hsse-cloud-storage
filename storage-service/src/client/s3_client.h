#pragma once

#include <algorithm>
#include <cctype>
#include <ctime>
#include <iomanip>
#include <mutex>
#include <sstream>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include <curl/curl.h>
#include <drogon/utils/Utilities.h>
#include <openssl/evp.h>
#include <openssl/hmac.h>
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
    if (isMockMode()) return putMock(key, data, contentType, outEntry);
    ensureBucket();

    std::string path = "/" + config_.bucket + "/" + urlEncode(key, true);
    long code = 0;
    std::string body, ct, etag;
    CURLcode res = perform("PUT", path, "", data, contentType, "", body, ct, etag, code);
    if (res == CURLE_COULDNT_CONNECT) return putMock(key, data, contentType, outEntry);
    if (res != CURLE_OK || code < 200 || code >= 300) {
      LOG_ERROR << "[S3Client] PUT " << path << " HTTP " << code;
      return false;
    }

    outEntry.bucket = config_.bucket;
    outEntry.key = key;
    outEntry.contentType = contentType;
    outEntry.size = data.size();
    outEntry.etag = etag.empty() ? "\"s3-etag\"" : etag;
    return true;
  }

  virtual bool getObject(const std::string& key, std::string& outData,
                         std::string& outContentType) {
    long code = 0;
    return getObjectRange(key, "", outData, outContentType, code);
  }

  virtual bool getObjectRange(const std::string& key, const std::string& rangeHeader,
                              std::string& outData, std::string& outContentType,
                              long& outHttpCode) {
    if (isMockMode()) {
      outHttpCode = 200;
      return getMock(key, outData, outContentType);
    }

    std::string path = "/" + config_.bucket + "/" + urlEncode(key, true);
    std::string ct, etag;
    outData.clear();
    outHttpCode = 0;
    CURLcode res = perform("GET", path, "", "", "", rangeHeader, outData, ct, etag, outHttpCode);
    if (res == CURLE_COULDNT_CONNECT && getMock(key, outData, outContentType)) {
      outHttpCode = 200;
      return true;
    }
    if (res != CURLE_OK || (outHttpCode != 200 && outHttpCode != 206)) return false;
    outContentType = ct.empty() ? "application/octet-stream" : ct;
    return true;
  }

  virtual bool deleteObject(const std::string& key) {
    if (isMockMode()) {
      std::lock_guard<std::mutex> lock(mutex_);
      mockStorage_.erase(key);
      return true;
    }
    std::string path = "/" + config_.bucket + "/" + urlEncode(key, true);
    long code = 0;
    std::string body, ct, etag;
    CURLcode res = perform("DELETE", path, "", "", "", "", body, ct, etag, code);
    if (res == CURLE_COULDNT_CONNECT) {
      std::lock_guard<std::mutex> lock(mutex_);
      mockStorage_.erase(key);
      return true;
    }
    return res == CURLE_OK && (code == 200 || code == 204);
  }

  bool createMultipartUpload(const std::string& key, const std::string& contentType,
                             std::string& outUploadId) {
    ensureBucket();
    std::string path = "/" + config_.bucket + "/" + urlEncode(key, true);
    long code = 0;
    std::string body, ct, etag;
    CURLcode res = perform("POST", path, "uploads=", "", contentType, "", body, ct, etag, code);
    if (res != CURLE_OK || code < 200 || code >= 300) return false;
    auto a = body.find("<UploadId>"), b = body.find("</UploadId>");
    if (a == std::string::npos || b == std::string::npos || b <= a + 10) return false;
    outUploadId = body.substr(a + 10, b - (a + 10));
    return true;
  }

  bool uploadPart(const std::string& key, const std::string& uploadId, int partNum,
                  const std::string& data, std::string& outEtag) {
    std::string path = "/" + config_.bucket + "/" + urlEncode(key, true);
    std::string query =
        "partNumber=" + std::to_string(partNum) + "&uploadId=" + urlEncode(uploadId, false);
    long code = 0;
    std::string body, ct;
    CURLcode res = perform("PUT", path, query, data, "", "", body, ct, outEtag, code);
    return res == CURLE_OK && code >= 200 && code < 300 && !outEtag.empty();
  }

  bool completeMultipartUpload(const std::string& key, const std::string& uploadId,
                               std::vector<std::pair<int, std::string>> parts) {
    std::sort(parts.begin(), parts.end(),
              [](const auto& x, const auto& y) { return x.first < y.first; });
    std::ostringstream xml;
    xml << "<CompleteMultipartUpload>";
    for (const auto& [num, etag] : parts) {
      xml << "<Part><PartNumber>" << num << "</PartNumber><ETag>" << etag << "</ETag></Part>";
    }
    xml << "</CompleteMultipartUpload>";

    std::string path = "/" + config_.bucket + "/" + urlEncode(key, true);
    long code = 0;
    std::string body, ct, etag;
    CURLcode res = perform("POST", path, "uploadId=" + urlEncode(uploadId, false), xml.str(),
                           "application/xml", "", body, ct, etag, code);
    return res == CURLE_OK && code >= 200 && code < 300;
  }

  const S3Config& getConfig() const { return config_; }

 private:
  bool isMockMode() const { return config_.endpoint.empty() || config_.endpoint == "mock"; }

  bool putMock(const std::string& key, const std::string& data,
               const std::string& ct, FileEntry& out) {
    std::lock_guard<std::mutex> lock(mutex_);
    mockStorage_[key] = {data, ct};
    out = {config_.bucket, key, ct, data.size(), "\"mock-etag\""};
    return true;
  }

  bool getMock(const std::string& key, std::string& data, std::string& ct) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = mockStorage_.find(key);
    if (it == mockStorage_.end()) return false;
    data = it->second.first;
    ct = it->second.second;
    return true;
  }

  void ensureBucket() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (bucketReady_) return;
    std::string bp = "/" + config_.bucket;
    long code = 0;
    std::string body, ct, etag;
    if (perform("HEAD", bp, "", "", "", "", body, ct, etag, code) == CURLE_OK &&
        code >= 200 && code < 300) {
      bucketReady_ = true;
      return;
    }
    if (perform("PUT", bp, "", "", "", "", body, ct, etag, code) == CURLE_OK &&
        ((code >= 200 && code < 300) || code == 409)) {
      bucketReady_ = true;
    }
  }

  CURLcode perform(const std::string& method, const std::string& path,
                   const std::string& query, const std::string& body,
                   const std::string& contentType, const std::string& range,
                   std::string& outBody, std::string& outCt,
                   std::string& outEtag, long& outCode) {
    CURL* curl = curl_easy_init();
    if (!curl) return CURLE_FAILED_INIT;

    auto hostPos = config_.endpoint.find("://");
    std::string host = (hostPos == std::string::npos) ? config_.endpoint
                                                      : config_.endpoint.substr(hostPos + 3);
    if (auto s = host.find('/'); s != std::string::npos) host.resize(s);

    std::string payloadHash = sha256Hex(body);
    std::time_t now = std::time(nullptr);
    std::tm utc{};
    gmtime_r(&now, &utc);
    char amzDate[32], dateStamp[16];
    std::strftime(amzDate, sizeof(amzDate), "%Y%m%dT%H%M%SZ", &utc);
    std::strftime(dateStamp, sizeof(dateStamp), "%Y%m%d", &utc);

    std::string hdrs = "host:" + host + "\nx-amz-content-sha256:" + payloadHash +
                       "\nx-amz-date:" + amzDate + "\n";
    std::string signedHdrs = "host;x-amz-content-sha256;x-amz-date";
    std::string canonical = method + "\n" + path + "\n" + query + "\n" + hdrs + "\n" +
                            signedHdrs + "\n" + payloadHash;
    std::string scope = std::string(dateStamp) + "/" + config_.region + "/s3/aws4_request";
    std::string sts = "AWS4-HMAC-SHA256\n" + std::string(amzDate) + "\n" + scope + "\n" +
                      sha256Hex(canonical);
    std::string kSign = hmac(hmac(hmac(hmac("AWS4" + config_.secretKey, dateStamp), config_.region), "s3"), "aws4_request");
    std::string auth = "AWS4-HMAC-SHA256 Credential=" + config_.accessKey + "/" + scope +
                       ", SignedHeaders=" + signedHdrs + ", Signature=" + toHex(hmac(kSign, sts));

    struct curl_slist* hlist = nullptr;
    hlist = curl_slist_append(hlist, ("x-amz-content-sha256: " + payloadHash).c_str());
    hlist = curl_slist_append(hlist, ("x-amz-date: " + std::string(amzDate)).c_str());
    hlist = curl_slist_append(hlist, ("Authorization: " + auth).c_str());
    if (!contentType.empty()) hlist = curl_slist_append(hlist, ("Content-Type: " + contentType).c_str());
    if (!range.empty()) hlist = curl_slist_append(hlist, ("Range: " + range).c_str());

    std::string url = config_.endpoint + path + (query.empty() ? "" : "?" + query);
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, hlist);

    if (method == "HEAD") curl_easy_setopt(curl, CURLOPT_NOBODY, 1L);
    else if (method == "DELETE") curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, "DELETE");
    else if (method == "PUT" || method == "POST") {
      curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, method.c_str());
      curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body.data());
      curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE_LARGE, static_cast<curl_off_t>(body.size()));
    }

    auto writeCb = +[](void* p, size_t s, size_t n, void* u) -> size_t {
      static_cast<std::string*>(u)->append(static_cast<char*>(p), s * n);
      return s * n;
    };
    auto hdrCb = +[](char* b, size_t s, size_t n, void* u) -> size_t {
      std::string line(b, s * n);
      if (line.size() > 5 && (line.rfind("ETag:", 0) == 0 || line.rfind("etag:", 0) == 0)) {
        auto v = line.substr(5);
        auto a = v.find_first_not_of(" \t\r\n");
        if (a != std::string::npos) {
          auto b = v.find_last_not_of(" \t\r\n");
          *static_cast<std::string*>(u) = v.substr(a, b - a + 1);
        }
      }
      return s * n;
    };
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, writeCb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &outBody);
    curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, hdrCb);
    curl_easy_setopt(curl, CURLOPT_HEADERDATA, &outEtag);

    CURLcode res = curl_easy_perform(curl);
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &outCode);
    char* ctPtr = nullptr;
    curl_easy_getinfo(curl, CURLINFO_CONTENT_TYPE, &ctPtr);
    outCt = ctPtr ? ctPtr : "";

    curl_slist_free_all(hlist);
    curl_easy_cleanup(curl);
    return res;
  }

  static std::string urlEncode(const std::string& s, bool keepSlash) {
    std::ostringstream o;
    for (unsigned char c : s) {
      if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~' || (keepSlash && c == '/'))
        o << static_cast<char>(c);
      else
        o << '%' << std::uppercase << std::hex << std::setw(2) << std::setfill('0') << int(c)
          << std::nouppercase << std::dec;
    }
    return o.str();
  }

  static std::string sha256Hex(const std::string& d) {
    std::string h = drogon::utils::getSha256(d);
    for (char& c : h) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return h;
  }

  static std::string hmac(const std::string& k, const std::string& d) {
    unsigned char out[EVP_MAX_MD_SIZE];
    unsigned int len = 0;
    HMAC(EVP_sha256(), k.data(), int(k.size()),
         reinterpret_cast<const unsigned char*>(d.data()), d.size(), out, &len);
    return std::string(reinterpret_cast<const char*>(out), len);
  }

  static std::string toHex(const std::string& b) {
    std::ostringstream o;
    for (unsigned char c : b) o << std::hex << std::setw(2) << std::setfill('0') << int(c);
    return o.str();
  }

  S3Config config_;
  bool bucketReady_{false};
  std::mutex mutex_;
  std::unordered_map<std::string, std::pair<std::string, std::string>> mockStorage_;
};
