#pragma once

#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "../model/notification_model.h"

struct NotificationRecord {
  NotificationDto dto;
  bool tgSent{false};
  bool emailSent{false};
};

class INotificationRepository {
 public:
  virtual ~INotificationRepository() = default;
  virtual void save(const NotificationDto& dto, bool tgSent,
                    bool emailSent) = 0;
  virtual std::vector<NotificationRecord> getAll() const = 0;
  virtual size_t count() const = 0;
  virtual std::optional<NotificationRecord> findByEventId(
      const std::string& eventId) const = 0;
};

class InMemoryNotificationRepository : public INotificationRepository {
 public:
  InMemoryNotificationRepository() = default;
  ~InMemoryNotificationRepository() override = default;

  void save(const NotificationDto& dto, bool tgSent, bool emailSent) override;
  std::vector<NotificationRecord> getAll() const override;
  size_t count() const override;
  std::optional<NotificationRecord> findByEventId(
      const std::string& eventId) const override;

 private:
  mutable std::mutex mutex_;
  std::vector<NotificationRecord> records_;
};
