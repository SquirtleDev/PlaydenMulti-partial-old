// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <string>
#include <vector>
namespace playden::profiles {
enum class Store { kSteam, kEpic, kGog };
struct Slot { std::string id; std::string display_name; bool active=false; bool has_session=false; };
// Additive multi-account slots under <user_root>/profiles/. Active session files stay at
// upstream paths. Migration copies, never moves. No token export/share API exists.
class ProfileStore {
 public:
  explicit ProfileStore(std::string user_root): root_(std::move(user_root)) {}
  bool EnsureMigrated(Store store, const std::string& display_name, std::string* error);
  std::vector<Slot> List(Store store) const;
  std::string ActiveId(Store store) const;
  std::string AddEmpty(Store store, std::string* error);
  bool SnapshotActive(Store store, const std::string& slot_id, const std::string& display_name, std::string* error);
  bool SwitchTo(Store store, const std::string& slot_id, std::string* error);
  bool Remove(Store store, const std::string& slot_id, std::string* error);
 private:
  std::string root_;
};
const char* StoreName(Store store);
}  // namespace playden::profiles
