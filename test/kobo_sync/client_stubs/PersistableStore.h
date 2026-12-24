#pragma once

template <typename T>
class PersistableStore {
 protected:
  PersistableStore() = default;
  ~PersistableStore() = default;

  void requestResave() {}

 public:
  PersistableStore(const PersistableStore&) = delete;
  PersistableStore& operator=(const PersistableStore&) = delete;

  static T& getInstance() {
    static T instance;
    return instance;
  }

  bool saveToFile() const { return true; }
  bool loadFromFile() { return false; }
};
