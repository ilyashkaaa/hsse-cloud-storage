#include "notification_repository.h"

void InMemoryNotificationRepository::save(const NotificationDto& dto,
                                          bool tgSent, bool emailSent) {
  std::lock_guard<std::mutex> lock(mutex_);
  records_.push_back({dto, tgSent, emailSent});
}

std::vector<NotificationRecord> InMemoryNotificationRepository::getAll() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return records_;
}

size_t InMemoryNotificationRepository::count() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return records_.size();
}

std::optional<NotificationRecord> InMemoryNotificationRepository::findByEventId(
    const std::string& eventId) const {
  std::lock_guard<std::mutex> lock(mutex_);
  for (const auto& rec : records_) {
    if (rec.dto.eventId == eventId) {
      return rec;
    }
  }
  return std::nullopt;
}
