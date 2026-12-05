#pragma once

#include <cstdlib>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include <libpq-fe.h>
#include <trantor/utils/Logger.h>

struct PgResult {
  PGresult* res{nullptr};
  explicit PgResult(PGresult* r = nullptr) : res(r) {}
  ~PgResult() {
    if (res) PQclear(res);
  }
  PgResult(const PgResult&) = delete;
  PgResult& operator=(const PgResult&) = delete;
  PgResult(PgResult&& other) noexcept : res(other.res) { other.res = nullptr; }

  bool ok() const {
    if (!res) return false;
    auto st = PQresultStatus(res);
    return st == PGRES_TUPLES_OK || st == PGRES_COMMAND_OK;
  }
  int rows() const { return res ? PQntuples(res) : 0; }
  std::string str(int row, int col) const {
    if (!res || PQgetisnull(res, row, col)) return "";
    return PQgetvalue(res, row, col);
  }
  bool isNull(int row, int col) const {
    return !res || PQgetisnull(res, row, col);
  }
  long long num(int row, int col) const {
    if (isNull(row, col)) return 0;
    return std::stoll(str(row, col));
  }
  int affected() const {
    if (!res) return 0;
    const char* s = PQcmdTuples(res);
    return (s && *s) ? std::atoi(s) : 0;
  }
  std::string error() const {
    return res ? PQresultErrorMessage(res) : "null PGresult";
  }
};

class PgClient {
 public:
  PgClient(std::string connInfo) : connInfo_(std::move(connInfo)) {}
  ~PgClient() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (conn_) PQfinish(conn_);
  }

  static std::string connInfoFromEnv() {
    auto env = [](const char* k, const char* def) -> std::string {
      const char* v = std::getenv(k);
      return (v && *v) ? v : def;
    };
    return "host=" + env("DB_HOST", "127.0.0.1") +
           " port=" + env("DB_PORT", "5432") +
           " dbname=" + env("DB_NAME", "cloud_storage") +
           " user=" + env("DB_USER", "cloud") +
           " password=" + env("DB_PASSWORD", "cloud_password");
  }

  PgResult query(const std::string& sql,
                 const std::vector<std::optional<std::string>>& params = {}) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!ensureConnected()) {
      return PgResult(nullptr);
    }
    std::vector<const char*> ptrs;
    ptrs.reserve(params.size());
    for (const auto& p : params) {
      ptrs.push_back(p.has_value() ? p->c_str() : nullptr);
    }
    PGresult* r = PQexecParams(conn_, sql.c_str(), static_cast<int>(ptrs.size()),
                               nullptr, ptrs.empty() ? nullptr : ptrs.data(),
                               nullptr, nullptr, 0);
    if (!r || PQstatus(conn_) != CONNECTION_OK) {
      if (r) PQclear(r);
      PQreset(conn_);
      r = PQexecParams(conn_, sql.c_str(), static_cast<int>(ptrs.size()),
                       nullptr, ptrs.empty() ? nullptr : ptrs.data(), nullptr,
                       nullptr, 0);
    }
    PgResult out(r);
    if (!out.ok()) {
      LOG_ERROR << "[PgClient] SQL error: " << out.error();
    }
    return out;
  }

  bool ensureSchema() {
    const char* ddl = R"SQL(
      ALTER TABLE storage_metadata
        ADD COLUMN IF NOT EXISTS content_type VARCHAR(255) NOT NULL DEFAULT 'application/octet-stream';

      CREATE TABLE IF NOT EXISTS folders (
        id         UUID         PRIMARY KEY,
        user_id    UUID         NOT NULL REFERENCES users (id) ON DELETE CASCADE,
        parent_id  UUID         REFERENCES folders (id) ON DELETE CASCADE,
        name       VARCHAR(255) NOT NULL,
        created_at TIMESTAMPTZ  NOT NULL DEFAULT now(),
        deleted_at TIMESTAMPTZ
      );
      CREATE INDEX IF NOT EXISTS idx_folders_user_parent ON folders (user_id, parent_id);

      ALTER TABLE storage_metadata
        ADD COLUMN IF NOT EXISTS folder_id UUID REFERENCES folders (id) ON DELETE SET NULL;
      CREATE INDEX IF NOT EXISTS idx_storage_metadata_user_folder ON storage_metadata (user_id, folder_id);

      CREATE TABLE IF NOT EXISTS sessions (
        token      VARCHAR(128) PRIMARY KEY,
        user_id    UUID         NOT NULL REFERENCES users (id) ON DELETE CASCADE,
        created_at TIMESTAMPTZ  NOT NULL DEFAULT now(),
        expires_at TIMESTAMPTZ  NOT NULL
      );
      CREATE INDEX IF NOT EXISTS idx_sessions_user_id ON sessions (user_id);

      CREATE TABLE IF NOT EXISTS storage_stats (
        user_id        UUID        PRIMARY KEY REFERENCES users (id) ON DELETE CASCADE,
        used_bytes     BIGINT      NOT NULL DEFAULT 0,
        file_count     INT         NOT NULL DEFAULT 0,
        last_synced_at TIMESTAMPTZ NOT NULL DEFAULT now()
      );

      INSERT INTO tariff (id, name, max_data, price, count_user)
      VALUES
        ('00000000-0000-0000-0000-000000000001', 'Free',     5368709120,    0,   1),
        ('00000000-0000-0000-0000-000000000002', 'Pro',      107374182400,  299, 5),
        ('00000000-0000-0000-0000-000000000003', 'Business', 1099511627776, 799, 20)
      ON CONFLICT (id) DO UPDATE SET
        name = EXCLUDED.name,
        max_data = EXCLUDED.max_data,
        price = EXCLUDED.price,
        count_user = EXCLUDED.count_user;
    )SQL";
    std::lock_guard<std::mutex> lock(mutex_);
    if (!ensureConnected()) return false;
    PgResult r(PQexec(conn_, ddl));
    if (!r.ok()) {
      LOG_ERROR << "[PgClient] Ошибка ensureSchema: " << r.error();
      return false;
    }
    LOG_INFO << "[PgClient] Схема PostgreSQL и тарифы готовы";
    return true;
  }

 private:
  bool ensureConnected() {
    if (conn_ && PQstatus(conn_) == CONNECTION_OK) return true;
    if (conn_) PQfinish(conn_);
    conn_ = PQconnectdb(connInfo_.c_str());
    if (PQstatus(conn_) != CONNECTION_OK) {
      LOG_ERROR << "[PgClient] Не удалось подключиться к PostgreSQL: "
                << PQerrorMessage(conn_);
      PQfinish(conn_);
      conn_ = nullptr;
      return false;
    }
    return true;
  }

  std::string connInfo_;
  PGconn* conn_{nullptr};
  std::mutex mutex_;
};
