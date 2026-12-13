// SP-19 / M1 - fixed-size ring buffer (no heap). Used for
//   * the offline telemetry buffer (messages queued while MQTT is down)
//   * the PM2.5 history window fed to the forecaster
// When full, push() overwrites the oldest element and reports it.
#pragma once

#include <stddef.h>

namespace aq {

template <typename T, size_t N>
class RingBuffer {
 public:
  RingBuffer() : head_(0), count_(0), dropped_(0) {}

  // Returns false if an old element had to be overwritten.
  bool push(const T& v) {
    bool overwrote = (count_ == N);
    buf_[(head_ + count_) % N] = v;
    if (overwrote) {
      head_ = (head_ + 1) % N;
      ++dropped_;
    } else {
      ++count_;
    }
    return !overwrote;
  }

  bool pop(T& out) {
    if (count_ == 0) return false;
    out = buf_[head_];
    head_ = (head_ + 1) % N;
    --count_;
    return true;
  }

  bool peek(T& out) const {
    if (count_ == 0) return false;
    out = buf_[head_];
    return true;
  }

  // i = 0 is the oldest element.
  const T& at(size_t i) const { return buf_[(head_ + i) % N]; }
  const T& newest() const { return at(count_ - 1); }

  size_t size() const { return count_; }
  size_t capacity() const { return N; }
  bool empty() const { return count_ == 0; }
  bool full() const { return count_ == N; }
  unsigned long dropped() const { return dropped_; }
  void clear() { head_ = 0; count_ = 0; }

 private:
  T buf_[N];
  size_t head_;
  size_t count_;
  unsigned long dropped_;
};

}  // namespace aq
