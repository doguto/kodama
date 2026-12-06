#pragma once
#include <atomic>
#include <memory>
#include <string>
#include <utility>

#include "kodama/blackboard/blackboard.hpp"

namespace kodama {

// ブラックボードは tick スレッド専用なので、他スレッドからの変更は post させて tick スレッドで適用する。
// 送る側は CAS で連結リストの先頭に積み、tick スレッドは exchange でリストごと取る。受け手が1つでリストを丸ごと取るので ABA は起きない
class Inbox {
 public:
  Inbox() = default;
  Inbox(const Inbox&) = delete;
  Inbox& operator=(const Inbox&) = delete;
  ~Inbox();

  // スレッドセーフ
  template <typename T>
  void post(std::string key, T value) {
    Entry* entry = new Message<T>(std::move(key), std::move(value));
    entry->next = head_.load(std::memory_order_relaxed);
    // 失敗すると entry->next に今の先頭が入るので、そのままやり直せる
    while (!head_.compare_exchange_weak(entry->next, entry, std::memory_order_release, std::memory_order_relaxed)) {
    }
  }

  // hpp: 毎 tick 呼ばれる。空のときは atomic を1回読むだけにする
  void drain(Blackboard& blackboard) {
    if (head_.load(std::memory_order_relaxed) == nullptr) return;

    // 積まれた順の逆になっているので、並べ直してから適用する
    Entry* ordered = nullptr;
    for (Entry* entry = head_.exchange(nullptr, std::memory_order_acquire); entry != nullptr;) {
      Entry* next = entry->next;
      entry->next = ordered;
      ordered = entry;
      entry = next;
    }

    while (ordered != nullptr) {
      const std::unique_ptr<Entry> entry(ordered);
      ordered = entry->next;
      try {
        entry->apply(blackboard);
      } catch (...) {
        // 型が合わないなどで適用できなかったら、残りは捨てて tick の外へ伝える
        while (ordered != nullptr) delete std::exchange(ordered, ordered->next);
        throw;
      }
    }
  }

 private:
  struct Entry {
    Entry* next = nullptr;

    virtual void apply(Blackboard& blackboard) = 0;
    virtual ~Entry() = default;
  };

  template <typename T>
  struct Message final : Entry {
    Message(std::string key, T value) : key(std::move(key)), value(std::move(value)) {}

    void apply(Blackboard& blackboard) override { blackboard.set<T>(key, std::move(value)); }

    std::string key;
    T value;
  };

  std::atomic<Entry*> head_{nullptr};
};

}  // namespace kodama
