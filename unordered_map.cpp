#include <functional>
#include <initializer_list>
#include <memory>
#include <stdexcept>
#include <utility>
#include <vector>
#include <iostream>
#include <algorithm>
#include <ranges>
#include <iterator>

template <class Key, class Value, class Hash = std::hash<Key>,
          class KeyEqual = std::equal_to<Key>,
          class Allocator = std::allocator<std::pair<const Key, Value>>>
class unordered_map {
  struct node {
    std::pair<const Key, Value> data;
    node *next_;
    node *prev_;

    node(const Key &key, const Value &value)
        : data(std::make_pair(key, value)), next_(nullptr), prev_(nullptr) {}
  };

  using value_type = std::pair<const Key, Value>;
  using traits = std::allocator_traits<Allocator>;
  using size_type = typename traits::size_type;
  using node_allocator_type = typename traits::template rebind_alloc<node>;
  using bucket_allocator_type = typename traits::template rebind_alloc<node *>;

  size_type bucket_count_;
  Hash hash_;
  KeyEqual key_equal_;
  Allocator alloc_;
  node_allocator_type node_alloc_;
  bucket_allocator_type bucket_alloc_;
  node **buckets_;

  void clear_and_deallocate() {
    if (buckets_) {
      for (size_type i = 0; i < bucket_count_; ++i) {
        node *curr = buckets_[i];
        while (curr) {
          node *next = curr->next_;
          std::allocator_traits<node_allocator_type>::destroy(node_alloc_, curr);
          node_alloc_.deallocate(curr, 1);
          curr = next;
        }
      }
      bucket_alloc_.deallocate(buckets_, bucket_count_);
      buckets_ = nullptr;
      bucket_count_ = 0;
    }
  }

  node *find_node(const Key &key) const {
    if (!buckets_ || bucket_count_ == 0) return nullptr;
    auto idx = static_cast<size_type>(hash_(key) % bucket_count_);
    node *curr = buckets_[idx];
    while (curr) {
      if (key_equal_(curr->data.first, key))
        return curr;
      curr = curr->next_;
    }
    return nullptr;
  }

public:
  // ================= Iterator Implementation =================
  class iterator {
    unordered_map *map_;
    size_type bucket_idx_;
    node *current_;
  public:
    using iterator_category = std::forward_iterator_tag;
    using difference_type   = std::ptrdiff_t;
    using value_type        = std::pair<const Key, Value>;
    using pointer           = value_type*;
    using reference         = value_type&;

    iterator(unordered_map *map = nullptr, size_type idx = 0, node *ptr = nullptr)
      : map_(map), bucket_idx_(idx), current_(ptr) {}

    reference operator*() const { return current_->data; }
    pointer operator->() const { return &current_->data; }

    iterator& operator++() {
      if (!current_) return *this;
      current_ = current_->next_;
      while (!current_ && ++bucket_idx_ < map_->bucket_count_) {
        current_ = map_->buckets_[bucket_idx_];
      }
      return *this;
    }

    iterator operator++(int) {
      iterator tmp = *this;
      ++(*this);
      return tmp;
    }

    friend bool operator==(const iterator &a, const iterator &b) {
      return a.current_ == b.current_ && a.bucket_idx_ == b.bucket_idx_ && a.map_ == b.map_;
    }
    friend bool operator!=(const iterator &a, const iterator &b) {
      return !(a == b);
    }
  };

  class const_iterator {
    const unordered_map *map_;
    size_type bucket_idx_;
    const node *current_;
  public:
    using iterator_category = std::forward_iterator_tag;
    using difference_type   = std::ptrdiff_t;
    using value_type        = const std::pair<const Key, Value>;
    using pointer           = const value_type*;
    using reference         = const value_type&;

    const_iterator(const unordered_map *map = nullptr, size_type idx = 0, const node *ptr = nullptr)
      : map_(map), bucket_idx_(idx), current_(ptr) {}

    reference operator*() const { return current_->data; }
    pointer operator->() const { return &current_->data; }

    const_iterator& operator++() {
      if (!current_) return *this;
      current_ = current_->next_;
      while (!current_ && ++bucket_idx_ < map_->bucket_count_) {
        current_ = map_->buckets_[bucket_idx_];
      }
      return *this;
    }

    const_iterator operator++(int) {
      const_iterator tmp = *this;
      ++(*this);
      return tmp;
    }

    friend bool operator==(const const_iterator &a, const const_iterator &b) {
      return a.current_ == b.current_ && a.bucket_idx_ == b.bucket_idx_ && a.map_ == b.map_;
    }
    friend bool operator!=(const const_iterator &a, const const_iterator &b) {
      return !(a == b);
    }
  };

  using reference = Value &;
  using const_reference = const Value &;

  explicit unordered_map(size_type bucket_count, const Hash &hash = Hash{},
                         const KeyEqual &key_equal = KeyEqual{},
                         const Allocator &alloc = Allocator{})
      : bucket_count_(bucket_count), hash_(hash), key_equal_(key_equal),
        alloc_(alloc), node_alloc_(alloc), bucket_alloc_(alloc),
        buckets_(nullptr) {
    if (bucket_count_ == 0)
      throw std::invalid_argument("Bucket count must be > 0");

    buckets_ = bucket_alloc_.allocate(bucket_count_);
    for (size_type i = 0; i < bucket_count_; ++i)
      buckets_[i] = nullptr;
  }

  unordered_map(const unordered_map &other)
      : bucket_count_(other.bucket_count_), hash_(other.hash_),
        key_equal_(other.key_equal_), alloc_(other.alloc_),
        node_alloc_(other.node_alloc_), bucket_alloc_(other.bucket_alloc_),
        buckets_(nullptr) {
    if (bucket_count_ == 0) {
      buckets_ = nullptr;
      return;
    }
    buckets_ = bucket_alloc_.allocate(bucket_count_);
    for (size_type i = 0; i < bucket_count_; ++i)
      buckets_[i] = nullptr;

    for (size_type i = 0; i < other.bucket_count_; ++i) {
      node *src = other.buckets_[i];
      node *prev_new = nullptr;
      while (src) {
        node *n = node_alloc_.allocate(1);
        std::allocator_traits<node_allocator_type>::construct(node_alloc_, n, src->data.first, src->data.second);
        n->next_ = nullptr;
        n->prev_ = prev_new;
        if (prev_new)
          prev_new->next_ = n;
        else
          buckets_[i] = n;
        prev_new = n;
        src = src->next_;
      }
    }
  }

  unordered_map(unordered_map &&other) noexcept
      : bucket_count_(other.bucket_count_), hash_(std::move(other.hash_)),
        key_equal_(std::move(other.key_equal_)), alloc_(std::move(other.alloc_)),
        node_alloc_(std::move(other.node_alloc_)),
        bucket_alloc_(std::move(other.bucket_alloc_)), buckets_(other.buckets_) {
    other.bucket_count_ = 0;
    other.buckets_ = nullptr;
  }

  unordered_map &operator=(const unordered_map &other) {
    if (this != &other) {
      clear_and_deallocate();
      bucket_count_ = other.bucket_count_;
      hash_ = other.hash_;
      key_equal_ = other.key_equal_;
      alloc_ = other.alloc_;
      node_alloc_ = other.node_alloc_;
      bucket_alloc_ = other.bucket_alloc_;
      if (bucket_count_ == 0) {
        buckets_ = nullptr;
        return *this;
      }
      buckets_ = bucket_alloc_.allocate(bucket_count_);
      for (size_type i = 0; i < bucket_count_; ++i)
        buckets_[i] = nullptr;
      for (size_type i = 0; i < other.bucket_count_; ++i) {
        node *src = other.buckets_[i];
        node *prev_new = nullptr;
        while (src) {
          node *n = node_alloc_.allocate(1);
          std::allocator_traits<node_allocator_type>::construct(node_alloc_, n, src->data.first, src->data.second);
          n->next_ = nullptr;
          n->prev_ = prev_new;
          if (prev_new)
            prev_new->next_ = n;
          else
            buckets_[i] = n;
          prev_new = n;
          src = src->next_;
        }
      }
    }
    return *this;
  }

  unordered_map &operator=(unordered_map &&other) noexcept {
    if (this != &other) {
      clear_and_deallocate();
      bucket_count_ = other.bucket_count_;
      hash_ = std::move(other.hash_);
      key_equal_ = std::move(other.key_equal_);
      alloc_ = std::move(other.alloc_);
      node_alloc_ = std::move(other.node_alloc_);
      bucket_alloc_ = std::move(other.bucket_alloc_);
      buckets_ = other.buckets_;
      other.bucket_count_ = 0;
      other.buckets_ = nullptr;
    }
    return *this;
  }

  std::pair<iterator, bool> insert(const value_type &value) {
    const Key &key = value.first;
    auto idx = static_cast<size_type>(hash_(key) % bucket_count_);
    node *curr = buckets_[idx];
    while (curr) {
      if (key_equal_(curr->data.first, key))
        return { iterator(this, idx, curr), false };
      curr = curr->next_;
    }
    node *n = node_alloc_.allocate(1);
    std::allocator_traits<node_allocator_type>::construct(node_alloc_, n, key, value.second);
    n->next_ = buckets_[idx];
    n->prev_ = nullptr;
    if (buckets_[idx])
      buckets_[idx]->prev_ = n;
    buckets_[idx] = n;
    return { iterator(this, idx, n), true };
  }

  Value &operator[](const Key &key) {
    node *n = find_node(key);
    if (n) return n->data.second;
    auto p = insert({key, Value{}});
    return p.first->second;
  }

  iterator begin() {
    for (size_type i = 0; i < bucket_count_; ++i) {
      if (buckets_[i]) return iterator(this, i, buckets_[i]);
    }
    return end();
  }
  iterator end() { return iterator(this, bucket_count_, nullptr); }

  const_iterator begin() const {
    for (size_type i = 0; i < bucket_count_; ++i) {
      if (buckets_[i]) return const_iterator(this, i, buckets_[i]);
    }
    return end();
  }
  const_iterator end() const { return const_iterator(this, bucket_count_, nullptr); }

  ~unordered_map() { clear_and_deallocate(); }
};