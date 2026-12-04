#pragma once
#include <atomic>

namespace bbxplug {

template <typename T, size_t SIZE> class concurrent_queue {
  private:
    T *data;
    std::atomic_size_t write_ptr;
    std::atomic_size_t read_ptr;

    static constexpr size_t MASK = SIZE - 1;

  public:
    static_assert(SIZE != 0 && (SIZE & (SIZE - 1)) == 0,
                  "event_queue size is not a power of two!");

    concurrent_queue() : data(new T[SIZE]) {
        write_ptr.store(0);
        read_ptr.store(0);
    }

    concurrent_queue(concurrent_queue &) = delete;
    concurrent_queue operator=(concurrent_queue &) = delete;
    ~concurrent_queue() noexcept { delete[] data; }

    bool enqueue(const T &item) noexcept {
        size_t read = read_ptr.load(std::memory_order_relaxed);
        size_t write = write_ptr.load(std::memory_order_relaxed);

        if (((write + 1) & MASK) == read) return false;

        data[write] = item;
        write = (write + 1) & MASK;
        write_ptr.store(write, std::memory_order_release);

        return true;
    }

    bool dequeue(T &item) noexcept {
        size_t read = read_ptr.load(std::memory_order_relaxed);
        size_t write = write_ptr.load(std::memory_order_acquire);
        if (read == write) return false;

        item = data[read];
        read = (read + 1) & MASK;
        read_ptr.store(read, std::memory_order_relaxed);

        return true;
    }

    size_t items_queued() const noexcept {
        size_t read = read_ptr.load(std::memory_order_relaxed);
        size_t write = write_ptr.load(std::memory_order_relaxed);

        if (write >= read) {
            return write - read;
        } else {
            return SIZE - read + write;
        }
    }
};

} // namespace bbxplug