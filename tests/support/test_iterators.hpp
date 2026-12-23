#ifndef QOIPP_TEST_ITERATORS_HPP
#define QOIPP_TEST_ITERATORS_HPP

#include <cstddef>
#include <cstdint>
#include <iterator>
#include <memory>
#include <vector>

namespace qoipp_test {

struct test_exception {
    int code;
};

// Shared operation counter for throwing iterator tests.
struct throwing_source {
    const std::uint8_t* data;
    std::size_t size;
    std::size_t ops;
    std::size_t throw_at;

    throwing_source(const std::uint8_t* d, std::size_t n, std::size_t at)
        : data(d), size(n), ops(0), throw_at(at) {}

    void tick() {
        const std::size_t index = ops++;
        if (index == throw_at) {
            throw test_exception{7};
        }
    }
};

// Input iterator with independent position and a shared operation counter.
class throwing_input_iterator {
public:
    using iterator_category = std::input_iterator_tag;
    using value_type = std::uint8_t;
    using difference_type = std::ptrdiff_t;
    using pointer = const std::uint8_t*;
    using reference = std::uint8_t;

    throwing_input_iterator() : src_(nullptr), pos_(0) {}
    throwing_input_iterator(throwing_source* src, std::size_t pos) : src_(src), pos_(pos) {}

    std::uint8_t operator*() const {
        src_->tick();
        return src_->data[pos_];
    }

    throwing_input_iterator& operator++() {
        src_->tick();
        ++pos_;
        return *this;
    }

    throwing_input_iterator operator++(int) {
        throwing_input_iterator copy = *this;
        ++(*this);
        return copy;
    }

    bool operator==(const throwing_input_iterator& other) const {
        if (!src_ || !other.src_) {
            return src_ == other.src_ && pos_ == other.pos_;
        }
        src_->tick();
        return pos_ == other.pos_;
    }

    bool operator!=(const throwing_input_iterator& other) const {
        if (!src_ || !other.src_) {
            return !(*this == other);
        }
        src_->tick();
        return pos_ != other.pos_;
    }

private:
    throwing_source* src_;
    std::size_t pos_;
};

// Random-access input iterator whose dereference participates in the shared
// operation counter. Comparisons and iterator arithmetic do not tick so tests
// can target a specific pixel read.
class throwing_random_access_iterator {
public:
    using iterator_category = std::random_access_iterator_tag;
    using value_type = std::uint8_t;
    using difference_type = std::ptrdiff_t;
    using pointer = const std::uint8_t*;
    using reference = std::uint8_t;

    throwing_random_access_iterator() : src_(nullptr), pos_(0) {}
    throwing_random_access_iterator(throwing_source* src, std::size_t pos) : src_(src), pos_(pos) {}

    std::uint8_t operator*() const {
        src_->tick();
        return src_->data[pos_];
    }

    throwing_random_access_iterator& operator++() { ++pos_; return *this; }
    throwing_random_access_iterator operator++(int) {
        throwing_random_access_iterator copy = *this;
        ++pos_;
        return copy;
    }
    throwing_random_access_iterator& operator--() { --pos_; return *this; }
    throwing_random_access_iterator operator--(int) {
        throwing_random_access_iterator copy = *this;
        --pos_;
        return copy;
    }
    throwing_random_access_iterator& operator+=(difference_type n) {
        pos_ = static_cast<std::size_t>(static_cast<difference_type>(pos_) + n);
        return *this;
    }
    throwing_random_access_iterator& operator-=(difference_type n) {
        return *this += -n;
    }
    throwing_random_access_iterator operator+(difference_type n) const {
        throwing_random_access_iterator copy = *this;
        copy += n;
        return copy;
    }
    throwing_random_access_iterator operator-(difference_type n) const {
        throwing_random_access_iterator copy = *this;
        copy -= n;
        return copy;
    }
    difference_type operator-(const throwing_random_access_iterator& other) const {
        return static_cast<difference_type>(pos_) - static_cast<difference_type>(other.pos_);
    }
    std::uint8_t operator[](difference_type n) const {
        return src_->data[static_cast<std::size_t>(static_cast<difference_type>(pos_) + n)];
    }
    bool operator==(const throwing_random_access_iterator& other) const {
        return src_ == other.src_ && pos_ == other.pos_;
    }
    bool operator!=(const throwing_random_access_iterator& other) const { return !(*this == other); }
    bool operator<(const throwing_random_access_iterator& other) const { return pos_ < other.pos_; }
    bool operator<=(const throwing_random_access_iterator& other) const { return pos_ <= other.pos_; }
    bool operator>(const throwing_random_access_iterator& other) const { return pos_ > other.pos_; }
    bool operator>=(const throwing_random_access_iterator& other) const { return pos_ >= other.pos_; }

private:
    throwing_source* src_;
    std::size_t pos_;
};

// Shared copy counter for tests that make an iterator copy fail after append
// has entered its public entry point.
struct copy_throw_state {
    const std::uint8_t* data;
    std::size_t size;
    std::size_t copies;
    std::size_t throw_on_copy;

    copy_throw_state(const std::uint8_t* d, std::size_t n, std::size_t at)
        : data(d), size(n), copies(0), throw_on_copy(at) {}

    void tick_copy() {
        const std::size_t index = copies++;
        if (index == throw_on_copy) {
            throw test_exception{11};
        }
    }
};

// Input iterator that throws when copied. Moves do not tick, so passing an
// rvalue to append lets tests target copies made inside the call.
class throwing_copy_iterator {
public:
    using iterator_category = std::input_iterator_tag;
    using value_type = std::uint8_t;
    using difference_type = std::ptrdiff_t;
    using pointer = const std::uint8_t*;
    using reference = std::uint8_t;

    throwing_copy_iterator() : src_(nullptr), pos_(0) {}
    throwing_copy_iterator(copy_throw_state* src, std::size_t pos) : src_(src), pos_(pos) {}
    throwing_copy_iterator(const throwing_copy_iterator& other) : src_(other.src_), pos_(other.pos_) {
        if (src_ != nullptr) src_->tick_copy();
    }
    throwing_copy_iterator(throwing_copy_iterator&& other) noexcept
        : src_(other.src_), pos_(other.pos_) {
        other.src_ = nullptr;
        other.pos_ = 0;
    }
    throwing_copy_iterator& operator=(const throwing_copy_iterator& other) {
        if (this != &other) {
            src_ = other.src_;
            pos_ = other.pos_;
            if (src_ != nullptr) src_->tick_copy();
        }
        return *this;
    }
    throwing_copy_iterator& operator=(throwing_copy_iterator&& other) noexcept {
        if (this != &other) {
            src_ = other.src_;
            pos_ = other.pos_;
            other.src_ = nullptr;
            other.pos_ = 0;
        }
        return *this;
    }

    std::uint8_t operator*() const { return src_->data[pos_]; }
    throwing_copy_iterator& operator++() { ++pos_; return *this; }
    throwing_copy_iterator operator++(int) {
        throwing_copy_iterator copy(*this);
        ++pos_;
        return copy;
    }
    bool operator==(const throwing_copy_iterator& other) const {
        return src_ == other.src_ && pos_ == other.pos_;
    }
    bool operator!=(const throwing_copy_iterator& other) const { return !(*this == other); }

private:
    copy_throw_state* src_;
    std::size_t pos_;
};

// Output iterator with a shared operation counter; increments and writes tick.
struct shared_output_state {
    std::uint8_t* data;
    std::size_t capacity;
    std::size_t position;

    shared_output_state(std::uint8_t* buffer, std::size_t cap)
        : data(buffer), capacity(cap), position(0) {}
};

class throwing_output_iterator {
public:
    using iterator_category = std::output_iterator_tag;
    using value_type = void;
    using difference_type = void;
    using pointer = void;
    using reference = void;

    struct proxy {
        throwing_output_iterator* owner;
        proxy& operator=(std::uint8_t value) {
            owner->src_->tick();
            shared_output_state& state = *owner->state_;
            if (state.position < state.capacity) {
                state.data[state.position] = value;
            }
            ++state.position;
            return *this;
        }
    };

    throwing_output_iterator() : src_(nullptr), state_() {}
    throwing_output_iterator(throwing_source* src, std::uint8_t* data, std::size_t capacity)
        : src_(src), state_(std::make_shared<shared_output_state>(data, capacity)) {}

    proxy operator*() { return proxy{this}; }
    throwing_output_iterator& operator++() {
        src_->tick();
        return *this;
    }
    throwing_output_iterator& operator++(int) {
        src_->tick();
        return *this;
    }

    std::size_t position() const { return state_ ? state_->position : 0; }

private:
    throwing_source* src_;
    std::shared_ptr<shared_output_state> state_;
};

// Single-pass input iterator whose copies share the read position, like a stream.
// Any std::distance call on a copy advances the original range.
struct single_pass_source;

class single_pass_iterator {
public:
    using iterator_category = std::input_iterator_tag;
    using value_type = std::uint8_t;
    using difference_type = std::ptrdiff_t;
    using pointer = const std::uint8_t*;
    using reference = std::uint8_t;

    single_pass_iterator() : src_(nullptr), end_(true) {}
    single_pass_iterator(single_pass_source* src, bool end) : src_(src), end_(end) {}

    std::uint8_t operator*() const;
    single_pass_iterator& operator++();
    single_pass_iterator operator++(int);
    bool operator==(const single_pass_iterator& other) const;
    bool operator!=(const single_pass_iterator& other) const { return !(*this == other); }

private:
    single_pass_source* src_;
    bool end_;
};

struct single_pass_source {
    const std::uint8_t* data;
    std::size_t size;
    std::size_t pos;

    single_pass_source(const std::uint8_t* d, std::size_t n) : data(d), size(n), pos(0) {}
    single_pass_source(const std::vector<std::uint8_t>& bytes)
        : data(bytes.empty() ? nullptr : bytes.data()), size(bytes.size()), pos(0) {}

    single_pass_iterator begin() { return single_pass_iterator(this, false); }
    single_pass_iterator end() { return single_pass_iterator(this, true); }
};

inline std::uint8_t single_pass_iterator::operator*() const {
    return src_->data[src_->pos];
}

inline single_pass_iterator& single_pass_iterator::operator++() {
    ++src_->pos;
    return *this;
}

inline single_pass_iterator single_pass_iterator::operator++(int) {
    single_pass_iterator copy = *this;
    ++(*this);
    return copy;
}

inline bool single_pass_iterator::operator==(const single_pass_iterator& other) const {
    if (end_ && other.end_) {
        return true;
    }
    if (end_) {
        return other.src_ == nullptr || other.src_->pos >= other.src_->size;
    }
    if (other.end_) {
        return src_ == nullptr || src_->pos >= src_->size;
    }
    return src_ == other.src_ && src_->pos == other.src_->pos;
}

// Fixed-capacity output iterator carrying a byte value_type and an observable position.
class fixed_output_iterator {
public:
    using iterator_category = std::output_iterator_tag;
    using value_type = std::uint8_t;
    using difference_type = std::ptrdiff_t;
    using pointer = std::uint8_t*;
    using reference = std::uint8_t&;

    fixed_output_iterator() : state_(std::make_shared<shared_output_state>(nullptr, 0)) {}
    fixed_output_iterator(std::uint8_t* data, std::size_t capacity)
        : state_(std::make_shared<shared_output_state>(data, capacity)) {}

    fixed_output_iterator& operator*() { return *this; }
    fixed_output_iterator& operator=(std::uint8_t value) {
        if (state_->position < state_->capacity) {
            state_->data[state_->position] = value;
        }
        ++state_->position;
        return *this;
    }
    fixed_output_iterator& operator++() { return *this; }
    fixed_output_iterator& operator++(int) { return *this; }

    std::size_t position() const { return state_->position; }

private:
    std::shared_ptr<shared_output_state> state_;
};

} // namespace qoipp_test

#endif
