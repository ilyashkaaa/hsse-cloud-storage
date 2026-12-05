#include "drive_controller.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <iomanip>
#include <optional>
#include <sstream>
#include <thread>
#include <unordered_map>

#include <curl/curl.h>
#include <drogon/utils/Utilities.h>
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>

namespace {

constexpr long long kFreeMaxFileSize = 1LL * 1024 * 1024 * 1024;  // 1 GiB
constexpr long long kPaidMaxFileSize = 5LL * 1024 * 1024 * 1024;  // 5 GiB
constexpr long long kPartSize = 10LL * 1024 * 1024;               // 10 MiB
constexpr long long kStreamWindow = 8LL * 1024 * 1024;            // 8 MiB

struct AuthUser {
  std::string id, username, email, phone, telegram, tariffId, tariffName, createdAt;
  long long maxData{0};
  int price{0}, countUser{1};
};

drogon::HttpResponsePtr jsonResp(drogon::HttpStatusCode code, const Json::Value& body) {
  auto r = drogon::HttpResponse::newHttpJsonResponse(body);
  r->setStatusCode(code);
  return r;
}

drogon::HttpResponsePtr errResp(drogon::HttpStatusCode code, const std::string& msg) {
  Json::Value b;
  b["message"] = msg;
  return jsonResp(code, b);
}

std::string trim(std::string s) {
  auto a = s.find_first_not_of(" \t\r\n");
  if (a == std::string::npos) return "";
  return s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}

std::string lowerTrim(std::string s) {
  s = trim(std::move(s));
  for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

std::string formatBytes(long long bytes) {
  if (bytes < 1024) return std::to_string(bytes) + " B";
  static const char* kU[] = {"KB", "MB", "GB", "TB"};
  double v = bytes / 1024.0;
  int i = 0;
  while (v >= 1024.0 && i < 3) {
    v /= 1024.0;
    ++i;
  }
  std::ostringstream o;
  o << std::fixed << std::setprecision(1) << v << " " << kU[i];
  return o.str();
}

std::string resolveMime(const std::string& explicitCt, const std::string& name) {
  if (!explicitCt.empty() && explicitCt != "application/octet-stream") return explicitCt;
  static const std::unordered_map<std::string, std::string> kExt = {
      {".png", "image/png"},   {".jpg", "image/jpeg"},     {".jpeg", "image/jpeg"},
      {".gif", "image/gif"},   {".webp", "image/webp"},    {".svg", "image/svg+xml"},
      {".mp4", "video/mp4"},   {".webm", "video/webm"},    {".mov", "video/quicktime"},
      {".mkv", "video/x-matroska"}, {".mp3", "audio/mpeg"}, {".wav", "audio/wav"},
      {".ogg", "audio/ogg"},   {".m4a", "audio/mp4"},      {".flac", "audio/flac"},
      {".pdf", "application/pdf"}, {".txt", "text/plain"}, {".json", "application/json"},
  };
  auto l = lowerTrim(name);
  auto dot = l.rfind('.');
  if (dot != std::string::npos) {
    if (auto it = kExt.find(l.substr(dot)); it != kExt.end()) return it->second;
  }
  return "application/octet-stream";
}

std::string randHex(size_t bytes) {
  std::vector<unsigned char> b(bytes);
  RAND_bytes(b.data(), int(b.size()));
  static const char* h = "0123456789abcdef";
  std::string out;
  out.reserve(bytes * 2);
  for (unsigned char x : b) {
    out.push_back(h[x >> 4]);
    out.push_back(h[x & 15]);
  }
  return out;
}

std::string newUuid() {
  unsigned char b[16];
  RAND_bytes(b, 16);
  b[6] = (b[6] & 0x0f) | 0x40;
  b[8] = (b[8] & 0x3f) | 0x80;
  std::ostringstream o;
  o << std::hex << std::setfill('0');
  for (int i = 0; i < 16; ++i) {
    if (i == 4 || i == 6 || i == 8 || i == 10) o << '-';
    o << std::setw(2) << int(b[i]);
  }
  return o.str();
}

bool isValidUuid(const std::string& s) {
  if (s.size() != 36) return false;
  for (size_t i = 0; i < 36; ++i) {
    if (i == 8 || i == 13 || i == 18 || i == 23) {
      if (s[i] != '-') return false;
    } else if (!std::isxdigit(static_cast<unsigned char>(s[i]))) {
      return false;
    }
  }
  return true;
}

bool isValidFolderName(const std::string& name) {
  return !name.empty() && name.size() <= 255 && name != "." && name != ".." &&
         name.find('/') == std::string::npos && name.find('\\') == std::string::npos;
}

bool ensureFolderOwned(PgClient& pg, const std::string& uid, const std::string& fid,
                       const DriveController::Cb& cb) {
  if (!isValidUuid(fid)) {
    cb(errResp(drogon::k400BadRequest, "Некорректный идентификатор папки"));
    return false;
  }
  PgResult r = pg.query(
      "SELECT 1 FROM folders WHERE id = $1::uuid AND user_id = $2::uuid AND deleted_at IS NULL",
      {fid, uid});
  if (!r.ok() || r.rows() == 0) {
    cb(errResp(drogon::k404NotFound, "Папка не найдена"));
    return false;
  }
  return true;
}

Json::Value folderJson(const std::string& id, const std::string& uid, const std::string& parentId,
                       const std::string& name, const std::string& createdAt) {
  Json::Value v;
  v["id"] = id;
  v["userId"] = uid;
  v["parentId"] = parentId.empty() ? Json::nullValue : Json::Value(parentId);
  v["name"] = name;
  v["createdAt"] = createdAt;
  return v;
}

bool verifyPbkdf2(const std::string& password, const std::string& stored) {
  std::vector<std::string> parts;
  std::stringstream ss(stored);
  for (std::string item; std::getline(ss, item, '$');) parts.push_back(item);
  if (parts.size() != 4 || parts[0] != "pbkdf2") return false;
  int iter = std::atoi(parts[1].c_str());
  std::string salt = drogon::utils::base64Decode(parts[2]);
  std::string expect = drogon::utils::base64Decode(parts[3]);
  if (iter <= 0 || salt.empty() || expect.empty()) return false;

  std::vector<unsigned char> actual(expect.size());
  if (PKCS5_PBKDF2_HMAC(password.data(), int(password.size()),
                        reinterpret_cast<const unsigned char*>(salt.data()), int(salt.size()),
                        iter, EVP_sha256(), int(actual.size()), actual.data()) != 1) {
    return false;
  }
  return CRYPTO_memcmp(actual.data(), expect.data(), expect.size()) == 0;
}

bool postJson(const std::string& url, const Json::Value& body, long& code, std::string& out) {
  CURL* curl = curl_easy_init();
  if (!curl) return false;
  Json::StreamWriterBuilder w;
  w["indentation"] = "";
  std::string s = Json::writeString(w, body);

  struct curl_slist* h = curl_slist_append(nullptr, "Content-Type: application/json");
  curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
  curl_easy_setopt(curl, CURLOPT_HTTPHEADER, h);
  curl_easy_setopt(curl, CURLOPT_POSTFIELDS, s.data());
  curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, long(s.size()));
  curl_easy_setopt(curl, CURLOPT_TIMEOUT, 5L);
  auto writeCb = +[](void* p, size_t sz, size_t n, void* u) -> size_t {
    static_cast<std::string*>(u)->append(static_cast<char*>(p), sz * n);
    return sz * n;
  };
  out.clear();
  curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, writeCb);
  curl_easy_setopt(curl, CURLOPT_WRITEDATA, &out);
  CURLcode res = curl_easy_perform(curl);
  curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &code);
  curl_slist_free_all(h);
  curl_easy_cleanup(curl);
  return res == CURLE_OK;
}

std::string getToken(const drogon::HttpRequestPtr& req) {
  std::string auth = req->getHeader("authorization");
  if (auth.size() > 7 && lowerTrim(auth.substr(0, 6)) == "bearer") return trim(auth.substr(7));
  return trim(req->getParameter("token"));
}

std::optional<AuthUser> loadUser(PgClient& pg, const std::string& where, const std::string& arg) {
  PgResult r = pg.query(
      "SELECT u.id::text, u.username, u.email, COALESCE(u.phone_number, ''), "
      "COALESCE(u.telegram_username, ''), u.tariff_id::text, t.name, t.max_data, "
      "t.price, t.count_user, u.created_at::text "
      "FROM users u JOIN tariff t ON t.id = u.tariff_id " + where,
      {arg});
  if (!r.ok() || r.rows() == 0) return std::nullopt;
  return AuthUser{r.str(0, 0), r.str(0, 1), r.str(0, 2), r.str(0, 3), r.str(0, 4),
                  r.str(0, 5), r.str(0, 6), r.str(0, 10), r.num(0, 7),
                  int(r.num(0, 8)), int(r.num(0, 9))};
}

std::optional<AuthUser> requireUser(PgClient& pg, const drogon::HttpRequestPtr& req,
                                    const DriveController::Cb& cb) {
  std::string tok = getToken(req);
  if (!tok.empty()) {
    if (auto u = loadUser(pg, "JOIN sessions s ON s.user_id = u.id WHERE s.token = $1 AND s.expires_at > now()", tok)) {
      return u;
    }
  }
  cb(errResp(drogon::k401Unauthorized, "Требуется авторизация"));
  return std::nullopt;
}

Json::Value userJson(const AuthUser& u) {
  Json::Value v;
  v["id"] = u.id;
  v["username"] = u.username;
  v["email"] = u.email;
  v["phoneNumber"] = u.phone.empty() ? Json::nullValue : Json::Value(u.phone);
  v["telegramUsername"] = u.telegram.empty() ? Json::nullValue : Json::Value(u.telegram);
  v["tariffId"] = u.tariffId;
  v["tariffName"] = u.tariffName;
  v["tariffPrice"] = u.price;
  v["maxData"] = Json::Int64(u.maxData);
  v["countUser"] = u.countUser;
  v["createdAt"] = u.createdAt;
  return v;
}

std::pair<long long, int> userUsage(PgClient& pg, const std::string& uid) {
  PgResult r = pg.query(
      "SELECT COALESCE(SUM(size_byte), 0), COUNT(*) FROM storage_metadata "
      "WHERE user_id = $1::uuid AND deleted_at IS NULL",
      {uid});
  return (r.ok() && r.rows() > 0) ? std::pair{r.num(0, 0), int(r.num(0, 1))} : std::pair{0LL, 0};
}

Json::Value statsJson(PgClient& pg, const AuthUser& u) {
  auto [used, cnt] = userUsage(pg, u.id);
  double pct = u.maxData > 0 ? std::min(100.0, std::round((used * 10000.0) / u.maxData) / 100.0) : 0.0;
  long long maxFile = (u.price > 0) ? kPaidMaxFileSize : kFreeMaxFileSize;
  Json::Value s;
  s["tariffName"] = u.tariffName;
  s["usedBytes"] = Json::Int64(used);
  s["maxBytes"] = Json::Int64(u.maxData);
  s["maxFileBytes"] = Json::Int64(maxFile);
  s["maxFileFormatted"] = formatBytes(maxFile);
  s["usedFormatted"] = formatBytes(used);
  s["maxFormatted"] = formatBytes(u.maxData);
  s["usagePercent"] = pct;
  s["fileCount"] = cnt;
  return s;
}

void notifyQuotaAsync(const std::string& url, const AuthUser& u, const std::string& type, long long bytes) {
  std::time_t now = std::time(nullptr);
  std::tm utc{};
  gmtime_r(&now, &utc);
  char ts[32];
  std::strftime(ts, sizeof(ts), "%Y-%m-%dT%H:%M:%SZ", &utc);

  Json::Value ev;
  ev["eventId"] = "evt_" + newUuid();
  ev["eventType"] = type;
  ev["timestamp"] = ts;
  ev["user"]["userId"] = u.id;
  ev["user"]["email"] = u.email;
  ev["user"]["tg_chat"] = u.telegram;
  ev["event_info"]["actual_size"] = formatBytes(bytes);
  ev["event_info"]["max_size"] = formatBytes(u.maxData);
  std::thread([url, ev]() {
    long c = 0;
    std::string b;
    (void)postJson(url, ev, c, b);
  }).detach();
}

Json::Value issueAuthResponse(PgClient& pg, const AuthUser& u) {
  std::string tok = randHex(32);
  PgResult sr = pg.query(
      "INSERT INTO sessions (token, user_id, created_at, expires_at) "
      "VALUES ($1, $2::uuid, now(), now() + interval '7 days') RETURNING expires_at::text",
      {tok, u.id});
  Json::Value out;
  out["token"] = tok;
  out["expiresAt"] = (sr.ok() && sr.rows() > 0) ? sr.str(0, 0) : "";
  out["user"] = userJson(u);
  return out;
}

Json::Value saveFileRow(PgClient& pg, const AuthUser& u, const std::string& id,
                        const std::string& name, const std::string& ct,
                        const std::string& bucket, const std::string& key,
                        long long size, const std::string& folderId,
                        const std::string& notifUrl, long long usedBefore) {
  std::optional<std::string> optFolder =
      folderId.empty() ? std::nullopt : std::optional<std::string>(folderId);
  PgResult r = pg.query(
      "INSERT INTO storage_metadata (id, user_id, folder_id, file_name, content_type, bucket, object_key, status, size_byte) "
      "VALUES ($1::uuid, $2::uuid, $3::uuid, $4, $5, $6, $7, 'uploaded', $8) RETURNING created_at::text",
      {id, u.id, optFolder, name, ct, bucket, key, std::to_string(size)});
  pg.query(
      "INSERT INTO storage_stats (user_id, used_bytes, file_count, last_synced_at) VALUES ($1::uuid, $2, 1, now()) "
      "ON CONFLICT (user_id) DO UPDATE SET used_bytes = storage_stats.used_bytes + EXCLUDED.used_bytes, "
      "file_count = storage_stats.file_count + 1, last_synced_at = now()",
      {u.id, std::to_string(size)});
  if (u.maxData > 0 && usedBefore + size >= static_cast<long long>(u.maxData * 0.80)) {
    notifyQuotaAsync(notifUrl, u, "storage_warning", usedBefore + size);
  }
  Json::Value f;
  f["id"] = id;
  f["userId"] = u.id;
  f["folderId"] = folderId.empty() ? Json::nullValue : Json::Value(folderId);
  f["fileName"] = name;
  f["contentType"] = ct;
  f["bucket"] = bucket;
  f["objectKey"] = key;
  f["status"] = "uploaded";
  f["sizeByte"] = Json::Int64(size);
  f["createdAt"] = (r.ok() && r.rows() > 0) ? r.str(0, 0) : "";
  return f;
}

bool checkQuota(const AuthUser& u, long long used, long long incoming,
                const std::string& notifUrl, const DriveController::Cb& cb) {
  long long maxFile = (u.price > 0) ? kPaidMaxFileSize : kFreeMaxFileSize;
  if (incoming <= 0 || incoming > maxFile) {
    cb(errResp(drogon::k413RequestEntityTooLarge,
               u.price > 0
                   ? "Максимальный размер файла на тарифе — 5 ГБ"
                   : "На бесплатном тарифе максимальный размер файла — 1 ГБ (на платном до 5 ГБ)"));
    return false;
  }
  if (used + incoming > u.maxData) {
    notifyQuotaAsync(notifUrl, u, "storage_full", used + incoming);
    cb(errResp(drogon::k413RequestEntityTooLarge, "Превышена квота тарифа " + u.tariffName));
    return false;
  }
  return true;
}

}  // namespace

void DriveController::getTariffs(const drogon::HttpRequestPtr&, Cb&& cb) {
  PgResult res = pg_->query("SELECT id::text, name, max_data, price, count_user FROM tariff ORDER BY price ASC");
  Json::Value arr(Json::arrayValue);
  for (int i = 0; i < res.rows(); ++i) {
    int price = int(res.num(i, 3));
    long long maxFile = (price > 0) ? kPaidMaxFileSize : kFreeMaxFileSize;
    Json::Value t;
    t["id"] = res.str(i, 0);
    t["name"] = res.str(i, 1);
    t["maxData"] = Json::Int64(res.num(i, 2));
    t["maxFormatted"] = formatBytes(res.num(i, 2));
    t["maxFileBytes"] = Json::Int64(maxFile);
    t["maxFileFormatted"] = formatBytes(maxFile);
    t["price"] = price;
    t["countUser"] = int(res.num(i, 4));
    arr.append(t);
  }
  cb(jsonResp(drogon::k200OK, arr));
}

void DriveController::registerUser(const drogon::HttpRequestPtr& req, Cb&& cb) {
  auto json = req->getJsonObject();
  if (!json) return cb(errResp(drogon::k400BadRequest, "Ожидался JSON"));

  long code = 0;
  std::string body;
  if (!postJson(coreUrl_ + "/api/v1/users", *json, code, body)) {
    return cb(errResp(drogon::k502BadGateway, "Сервис регистрации (Core) недоступен"));
  }
  Json::Value parsed;
  Json::CharReaderBuilder rb;
  std::string err;
  std::istringstream ss(body);
  if (!Json::parseFromStream(rb, ss, &parsed, &err)) {
    return cb(errResp(drogon::k502BadGateway, "Некорректный ответ Core"));
  }
  if (code < 200 || code >= 300) {
    return cb(jsonResp(static_cast<drogon::HttpStatusCode>(code), parsed));
  }
  auto u = loadUser(*pg_, "WHERE u.id = $1::uuid", parsed.get("id", "").asString());
  if (!u) return cb(errResp(drogon::k500InternalServerError, "Пользователь не найден"));
  cb(jsonResp(drogon::k201Created, issueAuthResponse(*pg_, *u)));
}

void DriveController::login(const drogon::HttpRequestPtr& req, Cb&& cb) {
  auto json = req->getJsonObject();
  if (!json) return cb(errResp(drogon::k400BadRequest, "Ожидался JSON"));
  std::string email = lowerTrim(json->get("email", "").asString());
  std::string pwd = json->get("password", "").asString();
  PgResult r = pg_->query("SELECT id::text, password_hash FROM users WHERE email = $1", {email});
  if (!r.ok() || r.rows() == 0 || !verifyPbkdf2(pwd, r.str(0, 1))) {
    return cb(errResp(drogon::k401Unauthorized, "Неверный email или пароль"));
  }
  auto u = loadUser(*pg_, "WHERE u.id = $1::uuid", r.str(0, 0));
  if (!u) return cb(errResp(drogon::k401Unauthorized, "Пользователь не найден"));
  cb(jsonResp(drogon::k200OK, issueAuthResponse(*pg_, *u)));
}

void DriveController::logout(const drogon::HttpRequestPtr& req, Cb&& cb) {
  if (auto tok = getToken(req); !tok.empty()) {
    pg_->query("DELETE FROM sessions WHERE token = $1", {tok});
  }
  Json::Value ok;
  ok["status"] = "logged_out";
  cb(jsonResp(drogon::k200OK, ok));
}

void DriveController::me(const drogon::HttpRequestPtr& req, Cb&& cb) {
  if (auto u = requireUser(*pg_, req, cb)) cb(jsonResp(drogon::k200OK, userJson(*u)));
}

void DriveController::updateProfile(const drogon::HttpRequestPtr& req, Cb&& cb) {
  auto u = requireUser(*pg_, req, cb);
  if (!u) return;
  auto json = req->getJsonObject();
  if (!json) return cb(errResp(drogon::k400BadRequest, "Ожидался JSON"));

  std::string username = trim(json->get("username", u->username).asString());
  if (username.size() < 3 || username.size() > 50) {
    return cb(errResp(drogon::k400BadRequest, "Имя должно быть от 3 до 50 символов"));
  }
  std::string tg = trim(json->get("telegramUsername", "").asString());
  if (!tg.empty() && tg[0] == '@') tg.erase(0, 1);

  pg_->query("UPDATE users SET username = $1, telegram_username = $2 WHERE id = $3::uuid",
             {username, tg.empty() ? std::nullopt : std::optional(tg), u->id});
  auto updated = loadUser(*pg_, "WHERE u.id = $1::uuid", u->id);
  cb(jsonResp(drogon::k200OK, userJson(updated.value_or(*u))));
}

void DriveController::changeTariff(const drogon::HttpRequestPtr& req, Cb&& cb) {
  auto u = requireUser(*pg_, req, cb);
  if (!u) return;
  auto json = req->getJsonObject();
  std::string tid = json ? trim(json->get("tariffId", "").asString()) : "";
  PgResult tr = pg_->query("SELECT max_data FROM tariff WHERE id = $1::uuid", {tid});
  if (!tr.ok() || tr.rows() == 0) return cb(errResp(drogon::k404NotFound, "Тариф не найден"));

  auto [used, _] = userUsage(*pg_, u->id);
  if (used > tr.num(0, 0)) {
    return cb(errResp(drogon::k400BadRequest,
                      "Занято " + formatBytes(used) + ", это больше лимита выбранного тарифа"));
  }
  pg_->query("UPDATE users SET tariff_id = $1::uuid WHERE id = $2::uuid", {tid, u->id});
  auto refreshed = loadUser(*pg_, "WHERE u.id = $1::uuid", u->id).value_or(*u);
  notifyQuotaAsync(notificationUrl_, refreshed, "tariff_changed", used);
  Json::Value out;
  out["user"] = userJson(refreshed);
  out["stats"] = statsJson(*pg_, refreshed);
  cb(jsonResp(drogon::k200OK, out));
}

void DriveController::getStats(const drogon::HttpRequestPtr& req, Cb&& cb) {
  if (auto u = requireUser(*pg_, req, cb)) cb(jsonResp(drogon::k200OK, statsJson(*pg_, *u)));
}

void DriveController::listFolders(const drogon::HttpRequestPtr& req, Cb&& cb) {
  auto u = requireUser(*pg_, req, cb);
  if (!u) return;
  PgResult r = pg_->query(
      "SELECT id::text, COALESCE(parent_id::text, ''), name, created_at::text "
      "FROM folders WHERE user_id = $1::uuid AND deleted_at IS NULL "
      "ORDER BY LOWER(name) ASC, created_at ASC",
      {u->id});
  Json::Value arr(Json::arrayValue);
  for (int i = 0; i < r.rows(); ++i) {
    arr.append(folderJson(r.str(i, 0), u->id, r.str(i, 1), r.str(i, 2), r.str(i, 3)));
  }
  cb(jsonResp(drogon::k200OK, arr));
}

void DriveController::createFolder(const drogon::HttpRequestPtr& req, Cb&& cb) {
  auto u = requireUser(*pg_, req, cb);
  if (!u) return;
  auto json = req->getJsonObject();
  if (!json) return cb(errResp(drogon::k400BadRequest, "Ожидался JSON"));

  std::string name = trim(json->get("name", "").asString());
  if (!isValidFolderName(name)) {
    return cb(errResp(drogon::k400BadRequest, "Некорректное имя папки"));
  }
  std::string parentId = json->isMember("parentId") && !json->get("parentId", Json::nullValue).isNull()
                             ? trim(json->get("parentId", "").asString())
                             : "";
  if (!parentId.empty() && !ensureFolderOwned(*pg_, u->id, parentId, cb)) return;

  std::optional<std::string> optParent =
      parentId.empty() ? std::nullopt : std::optional<std::string>(parentId);
  PgResult dup = pg_->query(
      "SELECT 1 FROM folders WHERE user_id = $1::uuid AND deleted_at IS NULL "
      "AND parent_id IS NOT DISTINCT FROM $2::uuid AND LOWER(name) = LOWER($3) LIMIT 1",
      {u->id, optParent, name});
  if (dup.ok() && dup.rows() > 0) {
    return cb(errResp(drogon::k409Conflict, "Папка с таким именем уже существует"));
  }

  std::string id = newUuid();
  PgResult ins = pg_->query(
      "INSERT INTO folders (id, user_id, parent_id, name) VALUES ($1::uuid, $2::uuid, $3::uuid, $4) "
      "RETURNING created_at::text",
      {id, u->id, optParent, name});
  if (!ins.ok() || ins.rows() == 0) {
    return cb(errResp(drogon::k500InternalServerError, "Не удалось создать папку"));
  }
  cb(jsonResp(drogon::k201Created, folderJson(id, u->id, parentId, name, ins.str(0, 0))));
}

void DriveController::updateFolder(const drogon::HttpRequestPtr& req, Cb&& cb, std::string folderId) {
  auto u = requireUser(*pg_, req, cb);
  if (!u) return;
  if (!isValidUuid(folderId)) return cb(errResp(drogon::k400BadRequest, "Некорректный ID папки"));

  PgResult cur = pg_->query(
      "SELECT COALESCE(parent_id::text, ''), name, created_at::text "
      "FROM folders WHERE id = $1::uuid AND user_id = $2::uuid AND deleted_at IS NULL",
      {folderId, u->id});
  if (!cur.ok() || cur.rows() == 0) return cb(errResp(drogon::k404NotFound, "Папка не найдена"));

  auto json = req->getJsonObject();
  if (!json) return cb(errResp(drogon::k400BadRequest, "Ожидался JSON"));

  std::string nextParent = cur.str(0, 0);
  if (json->isMember("parentId")) {
    nextParent = json->get("parentId", Json::nullValue).isNull()
                     ? ""
                     : trim(json->get("parentId", "").asString());
    if (!nextParent.empty()) {
      if (!ensureFolderOwned(*pg_, u->id, nextParent, cb)) return;
      PgResult cyc = pg_->query(
          "WITH RECURSIVE subtree AS ("
          "  SELECT id FROM folders WHERE id = $1::uuid AND user_id = $2::uuid AND deleted_at IS NULL "
          "  UNION ALL "
          "  SELECT f.id FROM folders f JOIN subtree s ON f.parent_id = s.id "
          "  WHERE f.user_id = $2::uuid AND f.deleted_at IS NULL"
          ") SELECT 1 FROM subtree WHERE id = $3::uuid LIMIT 1",
          {folderId, u->id, nextParent});
      if (cyc.ok() && cyc.rows() > 0) {
        return cb(errResp(drogon::k400BadRequest, "Нельзя переместить папку саму в себя или во вложенную"));
      }
    }
  }

  std::string nextName = json->isMember("name") ? trim(json->get("name", "").asString()) : cur.str(0, 1);
  if (!isValidFolderName(nextName)) {
    return cb(errResp(drogon::k400BadRequest, "Некорректное имя папки"));
  }

  std::optional<std::string> optParent =
      nextParent.empty() ? std::nullopt : std::optional<std::string>(nextParent);
  PgResult dup = pg_->query(
      "SELECT 1 FROM folders WHERE user_id = $1::uuid AND deleted_at IS NULL AND id <> $2::uuid "
      "AND parent_id IS NOT DISTINCT FROM $3::uuid AND LOWER(name) = LOWER($4) LIMIT 1",
      {u->id, folderId, optParent, nextName});
  if (dup.ok() && dup.rows() > 0) {
    return cb(errResp(drogon::k409Conflict, "Папка с таким именем уже существует"));
  }

  pg_->query(
      "UPDATE folders SET name = $1, parent_id = $2::uuid WHERE id = $3::uuid AND user_id = $4::uuid",
      {nextName, optParent, folderId, u->id});
  cb(jsonResp(drogon::k200OK, folderJson(folderId, u->id, nextParent, nextName, cur.str(0, 2))));
}

void DriveController::deleteFolder(const drogon::HttpRequestPtr& req, Cb&& cb, std::string folderId) {
  auto u = requireUser(*pg_, req, cb);
  if (!u) return;
  if (!ensureFolderOwned(*pg_, u->id, folderId, cb)) return;

  PgResult files = pg_->query(
      "WITH RECURSIVE subtree AS ("
      "  SELECT id FROM folders WHERE id = $1::uuid AND user_id = $2::uuid AND deleted_at IS NULL "
      "  UNION ALL "
      "  SELECT f.id FROM folders f JOIN subtree s ON f.parent_id = s.id "
      "  WHERE f.user_id = $2::uuid AND f.deleted_at IS NULL"
      ") "
      "SELECT m.object_key, m.size_byte FROM storage_metadata m "
      "WHERE m.user_id = $2::uuid AND m.deleted_at IS NULL AND m.folder_id IN (SELECT id FROM subtree)",
      {folderId, u->id});

  long long freedBytes = 0;
  int freedCount = 0;
  if (files.ok()) {
    for (int i = 0; i < files.rows(); ++i) {
      s3_->deleteObject(files.str(i, 0));
      freedBytes += files.num(i, 1);
      ++freedCount;
    }
  }

  pg_->query(
      "WITH RECURSIVE subtree AS ("
      "  SELECT id FROM folders WHERE id = $1::uuid AND user_id = $2::uuid AND deleted_at IS NULL "
      "  UNION ALL "
      "  SELECT f.id FROM folders f JOIN subtree s ON f.parent_id = s.id "
      "  WHERE f.user_id = $2::uuid AND f.deleted_at IS NULL"
      "), "
      "del_files AS ("
      "  UPDATE storage_metadata SET status = 'deleted', deleted_at = now() "
      "  WHERE user_id = $2::uuid AND deleted_at IS NULL AND folder_id IN (SELECT id FROM subtree)"
      ") "
      "UPDATE folders SET deleted_at = now() "
      "WHERE user_id = $2::uuid AND deleted_at IS NULL AND id IN (SELECT id FROM subtree)",
      {folderId, u->id});

  if (freedCount > 0 || freedBytes > 0) {
    pg_->query(
        "UPDATE storage_stats SET used_bytes = GREATEST(0, used_bytes - $1), "
        "file_count = GREATEST(0, file_count - $2), last_synced_at = now() WHERE user_id = $3::uuid",
        {std::to_string(freedBytes), std::to_string(freedCount), u->id});
  }

  Json::Value ok;
  ok["id"] = folderId;
  ok["status"] = "deleted";
  ok["deletedFiles"] = freedCount;
  cb(jsonResp(drogon::k200OK, ok));
}

void DriveController::listFiles(const drogon::HttpRequestPtr& req, Cb&& cb) {
  auto u = requireUser(*pg_, req, cb);
  if (!u) return;

  std::string folderFilter = trim(req->getParameter("folderId"));
  if (!folderFilter.empty() && folderFilter != "root" && !isValidUuid(folderFilter)) {
    return cb(errResp(drogon::k400BadRequest, "Некорректный ID папки"));
  }
  PgResult r = [&]() -> PgResult {
    if (folderFilter == "root") {
      return pg_->query(
          "SELECT id::text, COALESCE(folder_id::text, ''), file_name, content_type, bucket, object_key, size_byte, created_at::text "
          "FROM storage_metadata WHERE user_id = $1::uuid AND deleted_at IS NULL AND folder_id IS NULL ORDER BY created_at DESC",
          {u->id});
    }
    if (!folderFilter.empty()) {
      return pg_->query(
          "SELECT id::text, COALESCE(folder_id::text, ''), file_name, content_type, bucket, object_key, size_byte, created_at::text "
          "FROM storage_metadata WHERE user_id = $1::uuid AND deleted_at IS NULL AND folder_id = $2::uuid ORDER BY created_at DESC",
          {u->id, folderFilter});
    }
    return pg_->query(
        "SELECT id::text, COALESCE(folder_id::text, ''), file_name, content_type, bucket, object_key, size_byte, created_at::text "
        "FROM storage_metadata WHERE user_id = $1::uuid AND deleted_at IS NULL ORDER BY created_at DESC",
        {u->id});
  }();

  Json::Value arr(Json::arrayValue);
  for (int i = 0; i < r.rows(); ++i) {
    Json::Value f;
    f["id"] = r.str(i, 0);
    f["userId"] = u->id;
    std::string fid = r.str(i, 1);
    f["folderId"] = fid.empty() ? Json::nullValue : Json::Value(fid);
    f["fileName"] = r.str(i, 2);
    f["contentType"] = r.str(i, 3);
    f["bucket"] = r.str(i, 4);
    f["objectKey"] = r.str(i, 5);
    f["status"] = "uploaded";
    f["sizeByte"] = Json::Int64(r.num(i, 6));
    f["createdAt"] = r.str(i, 7);
    arr.append(f);
  }
  cb(jsonResp(drogon::k200OK, arr));
}

void DriveController::uploadSimple(const drogon::HttpRequestPtr& req, Cb&& cb) {
  auto u = requireUser(*pg_, req, cb);
  if (!u) return;
  std::string name = trim(req->getParameter("fileName"));
  if (name.empty() || name.size() > 255) {
    return cb(errResp(drogon::k400BadRequest, "Укажите fileName"));
  }
  std::string folderId = trim(req->getParameter("folderId"));
  if (!folderId.empty() && !ensureFolderOwned(*pg_, u->id, folderId, cb)) return;

  std::string ct = resolveMime(trim(req->getParameter("contentType")), name);
  std::string data(req->body().data(), req->body().size());

  auto [used, _] = userUsage(*pg_, u->id);
  if (!checkQuota(*u, used, long(data.size()), notificationUrl_, cb)) return;

  std::string id = newUuid(), key = u->id + "/" + id + "_" + name;
  FileEntry entry;
  if (!s3_->putObject(key, data, ct, entry)) {
    return cb(errResp(drogon::k502BadGateway, "Ошибка записи в S3"));
  }
  cb(jsonResp(drogon::k201Created,
              saveFileRow(*pg_, *u, id, name, ct, entry.bucket, key,
                          long(data.size()), folderId, notificationUrl_, used)));
}

void DriveController::initMultipart(const drogon::HttpRequestPtr& req, Cb&& cb) {
  auto u = requireUser(*pg_, req, cb);
  if (!u) return;
  auto json = req->getJsonObject();
  std::string name = json ? trim(json->get("fileName", "").asString()) : "";
  long long size = json ? json->get("sizeBytes", 0).asInt64() : 0;
  if (name.empty() || name.size() > 255) {
    return cb(errResp(drogon::k400BadRequest, "Некорректное имя файла"));
  }
  std::string folderId = (json && json->isMember("folderId") && !json->get("folderId", Json::nullValue).isNull())
                             ? trim(json->get("folderId", "").asString())
                             : "";
  if (!folderId.empty() && !ensureFolderOwned(*pg_, u->id, folderId, cb)) return;

  auto [used, _] = userUsage(*pg_, u->id);
  if (!checkQuota(*u, used, size, notificationUrl_, cb)) return;

  std::string id = newUuid();
  std::string ct = resolveMime(json->get("contentType", "").asString(), name);
  std::string key = u->id + "/" + id + "_" + name, uploadId;
  if (!s3_->createMultipartUpload(key, ct, uploadId)) {
    return cb(errResp(drogon::k502BadGateway, "Не удалось начать multipart в S3"));
  }

  {
    std::lock_guard<std::mutex> lock(uploadsMutex_);
    uploads_[id] = {u->id, id, name, ct, key, s3_->getConfig().bucket, uploadId, folderId, size, {}};
  }
  Json::Value out;
  out["fileId"] = id;
  out["uploadId"] = uploadId;
  out["partSize"] = Json::Int64(kPartSize);
  cb(jsonResp(drogon::k200OK, out));
}

void DriveController::uploadPart(const drogon::HttpRequestPtr& req, Cb&& cb, std::string fileId) {
  auto u = requireUser(*pg_, req, cb);
  if (!u) return;
  std::string uploadId = req->getParameter("uploadId");
  int partNum = std::atoi(req->getParameter("partNumber").c_str());

  std::string key;
  {
    std::lock_guard<std::mutex> lock(uploadsMutex_);
    auto it = uploads_.find(fileId);
    if (it == uploads_.end() || it->second.userId != u->id || it->second.uploadId != uploadId || partNum <= 0) {
      return cb(errResp(drogon::k404NotFound, "Сессия загрузки не найдена"));
    }
    key = it->second.objectKey;
  }

  std::string chunk(req->body().data(), req->body().size()), etag;
  if (!s3_->uploadPart(key, uploadId, partNum, chunk, etag)) {
    return cb(errResp(drogon::k502BadGateway, "Ошибка загрузки части в S3"));
  }
  {
    std::lock_guard<std::mutex> lock(uploadsMutex_);
    if (auto it = uploads_.find(fileId); it != uploads_.end()) {
      it->second.parts.emplace_back(partNum, etag);
    }
  }
  Json::Value ok;
  ok["partNumber"] = partNum;
  ok["etag"] = etag;
  cb(jsonResp(drogon::k200OK, ok));
}

void DriveController::completeMultipart(const drogon::HttpRequestPtr& req, Cb&& cb, std::string fileId) {
  auto u = requireUser(*pg_, req, cb);
  if (!u) return;

  MultipartSession sess;
  {
    std::lock_guard<std::mutex> lock(uploadsMutex_);
    auto it = uploads_.find(fileId);
    if (it == uploads_.end() || it->second.userId != u->id) {
      return cb(errResp(drogon::k404NotFound, "Сессия загрузки не найдена"));
    }
    sess = std::move(it->second);
    uploads_.erase(it);
  }
  if (!s3_->completeMultipartUpload(sess.objectKey, sess.uploadId, sess.parts)) {
    return cb(errResp(drogon::k502BadGateway, "Ошибка завершения multipart в S3"));
  }
  auto [used, _] = userUsage(*pg_, u->id);
  cb(jsonResp(drogon::k201Created,
              saveFileRow(*pg_, *u, sess.fileId, sess.fileName, sess.contentType,
                          sess.bucket, sess.objectKey, sess.sizeBytes, sess.folderId, notificationUrl_, used)));
}

void DriveController::downloadFile(const drogon::HttpRequestPtr& req, Cb&& cb, std::string fileId) {
  auto u = requireUser(*pg_, req, cb);
  if (!u) return;

  PgResult r = pg_->query(
      "SELECT user_id::text, file_name, content_type, object_key, size_byte "
      "FROM storage_metadata WHERE id = $1::uuid AND deleted_at IS NULL",
      {fileId});
  if (!r.ok() || r.rows() == 0) return cb(errResp(drogon::k404NotFound, "Файл не найден"));
  if (r.str(0, 0) != u->id) return cb(errResp(drogon::k403Forbidden, "Нет доступа"));

  std::string name = r.str(0, 1), ct = r.str(0, 2), key = r.str(0, 3);
  long long total = r.num(0, 4);
  std::string rng = req->getHeader("range");

  if (!rng.empty() && total > 0 && rng.rfind("bytes=", 0) == 0) {
    auto spec = rng.substr(6);
    if (auto c = spec.find(','); c != std::string::npos) spec.resize(c);
    auto d = spec.find('-');
    long long start = 0, end = total - 1;
    try {
      std::string a = trim(spec.substr(0, d)), b = (d != std::string::npos) ? trim(spec.substr(d + 1)) : "";
      start = a.empty() ? std::max(0LL, total - std::stoll(b)) : std::stoll(a);
      end = b.empty() ? std::min(total - 1, start + kStreamWindow - 1) : std::min(std::stoll(b), total - 1);
    } catch (...) {
      start = -1;
    }
    if (start < 0 || start > end || start >= total) {
      auto resp = drogon::HttpResponse::newHttpResponse();
      resp->setStatusCode(drogon::k416RequestedRangeNotSatisfiable);
      resp->addHeader("Content-Range", "bytes */" + std::to_string(total));
      return cb(resp);
    }
    std::string data, s3ct;
    long code = 0;
    if (!s3_->getObjectRange(key, "bytes=" + std::to_string(start) + "-" + std::to_string(end), data, s3ct, code)) {
      return cb(errResp(drogon::k502BadGateway, "Ошибка чтения из S3"));
    }
    auto resp = drogon::HttpResponse::newHttpResponse();
    resp->setStatusCode(drogon::k206PartialContent);
    resp->setContentTypeString(ct);
    resp->addHeader("Content-Disposition", "inline; filename=\"" + name + "\"");
    resp->addHeader("Accept-Ranges", "bytes");
    resp->addHeader("Content-Range", "bytes " + std::to_string(start) + "-" +
                                         std::to_string(start + long(data.size()) - 1) + "/" +
                                         std::to_string(total));
    resp->setBody(std::move(data));
    return cb(resp);
  }

  if (total >= 0 && total <= kStreamWindow) {
    std::string data, s3ct;
    if (total > 0 && !s3_->getObject(key, data, s3ct)) {
      return cb(errResp(drogon::k502BadGateway, "Ошибка чтения из S3"));
    }
    auto resp = drogon::HttpResponse::newHttpResponse();
    resp->setStatusCode(drogon::k200OK);
    resp->setContentTypeString(ct);
    resp->addHeader("Content-Disposition", "inline; filename=\"" + name + "\"");
    resp->addHeader("Accept-Ranges", "bytes");
    resp->setBody(std::move(data));
    return cb(resp);
  }

  auto s3 = s3_;
  auto stream = drogon::HttpResponse::newAsyncStreamResponse(
      [s3, key, total](drogon::ResponseStreamPtr st) {
        std::thread([s3, key, total, st = std::move(st)]() {
          for (long long off = 0; off < total;) {
            long long end = std::min(total - 1, off + 4LL * 1024 * 1024 - 1);
            std::string chunk, s3ct;
            long code = 0;
            if (!s3->getObjectRange(key, "bytes=" + std::to_string(off) + "-" + std::to_string(end),
                                    chunk, s3ct, code) ||
                chunk.empty() || !st->send(chunk)) {
              break;
            }
            off += long(chunk.size());
          }
          st->close();
        }).detach();
      });
  stream->setStatusCode(drogon::k200OK);
  stream->setContentTypeString(ct);
  stream->addHeader("Content-Disposition", "inline; filename=\"" + name + "\"");
  stream->addHeader("Accept-Ranges", "bytes");
  cb(stream);
}

void DriveController::updateFile(const drogon::HttpRequestPtr& req, Cb&& cb, std::string fileId) {
  auto u = requireUser(*pg_, req, cb);
  if (!u) return;
  if (!isValidUuid(fileId)) return cb(errResp(drogon::k400BadRequest, "Некорректный ID файла"));

  PgResult cur = pg_->query(
      "SELECT COALESCE(folder_id::text, ''), file_name, content_type, bucket, object_key, size_byte, created_at::text "
      "FROM storage_metadata WHERE id = $1::uuid AND user_id = $2::uuid AND deleted_at IS NULL",
      {fileId, u->id});
  if (!cur.ok() || cur.rows() == 0) return cb(errResp(drogon::k404NotFound, "Файл не найден"));

  auto json = req->getJsonObject();
  if (!json) return cb(errResp(drogon::k400BadRequest, "Ожидался JSON"));

  std::string nextFolder = cur.str(0, 0);
  if (json->isMember("folderId")) {
    nextFolder = json->get("folderId", Json::nullValue).isNull()
                     ? ""
                     : trim(json->get("folderId", "").asString());
    if (!nextFolder.empty() && !ensureFolderOwned(*pg_, u->id, nextFolder, cb)) return;
  }

  std::string nextName = json->isMember("fileName") ? trim(json->get("fileName", "").asString()) : cur.str(0, 1);
  if (!isValidFolderName(nextName)) {
    return cb(errResp(drogon::k400BadRequest, "Некорректное имя файла"));
  }

  std::optional<std::string> optFolder =
      nextFolder.empty() ? std::nullopt : std::optional<std::string>(nextFolder);
  pg_->query(
      "UPDATE storage_metadata SET folder_id = $1::uuid, file_name = $2, updated_at = now() "
      "WHERE id = $3::uuid AND user_id = $4::uuid",
      {optFolder, nextName, fileId, u->id});

  Json::Value f;
  f["id"] = fileId;
  f["userId"] = u->id;
  f["folderId"] = nextFolder.empty() ? Json::nullValue : Json::Value(nextFolder);
  f["fileName"] = nextName;
  f["contentType"] = cur.str(0, 2);
  f["bucket"] = cur.str(0, 3);
  f["objectKey"] = cur.str(0, 4);
  f["status"] = "uploaded";
  f["sizeByte"] = Json::Int64(cur.num(0, 5));
  f["createdAt"] = cur.str(0, 6);
  cb(jsonResp(drogon::k200OK, f));
}

void DriveController::deleteFile(const drogon::HttpRequestPtr& req, Cb&& cb, std::string fileId) {
  auto u = requireUser(*pg_, req, cb);
  if (!u) return;

  PgResult r = pg_->query(
      "SELECT user_id::text, object_key, size_byte FROM storage_metadata "
      "WHERE id = $1::uuid AND deleted_at IS NULL",
      {fileId});
  if (!r.ok() || r.rows() == 0) return cb(errResp(drogon::k404NotFound, "Файл не найден"));
  if (r.str(0, 0) != u->id) return cb(errResp(drogon::k403Forbidden, "Нет доступа"));

  s3_->deleteObject(r.str(0, 1));
  pg_->query("UPDATE storage_metadata SET status = 'deleted', deleted_at = now() WHERE id = $1::uuid", {fileId});
  pg_->query(
      "UPDATE storage_stats SET used_bytes = GREATEST(0, used_bytes - $1), "
      "file_count = GREATEST(0, file_count - 1), last_synced_at = now() WHERE user_id = $2::uuid",
      {std::to_string(r.num(0, 2)), u->id});
  Json::Value ok;
  ok["id"] = fileId;
  ok["status"] = "deleted";
  cb(jsonResp(drogon::k200OK, ok));
}
