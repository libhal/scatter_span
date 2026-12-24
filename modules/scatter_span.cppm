// Copyright 2026 Madeline Schneider and the libhal contributors
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//      http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

module;

#include <algorithm>
#include <array>
#include <concepts>
#include <cstddef>
#include <initializer_list>
#include <iterator>
#include <memory>
#include <span>
#include <type_traits>

#if defined(__has_cpp_attribute)
#if __has_cpp_attribute(clang::lifetimebound)
#define MEM_LIFETIMEBOUND clang::lifetimebound
#elif __has_cpp_attribute(msvc::lifetimebound)
#define MEM_LIFETIMEBOUND msvc::lifetimebound
#endif
#endif

#ifndef MEM_LIFETIMEBOUND
// TODO(gcc): no equivalent attribute as of GCC 15. When one ships, add:
// #elif __has_cpp_attribute(gnu::lifetime_bound)
// #    define MEM_LIFETIMEBOUND [[gnu::lifetime_bound]]
// above, before this fallback.
#define MEM_LIFETIMEBOUND
#endif

export module scatter_span;

namespace mem::detail {
template<typename T, size_t N>
struct scatter_array_storage
{
  std::array<std::span<T>, N> m_internal_arr;
};
};  // namespace mem::detail

namespace mem {

export template<typename T>
class scatter_span;

/**
 * @brief Forward iterator over the spans (chunks) of a scatter_span.
 *
 * @details Each dereference yields a @c std::span<T> for one contiguous chunk,
 * trimmed to the scatter_span's view. Get one from
 * @c scatter_span::span_begin() and @c scatter_span::span_end(), or loop over
 * @c scatter_span::spans().
 *
 * @tparam T Element type of the underlying spans.
 */
export template<typename T>
class scatter_span_chunk_iterator
{
public:
  using iterator_category = std::forward_iterator_tag;
  using value_type = std::span<T>;
  using difference_type = std::ptrdiff_t;
  using pointer = value_type*;
  using reference = value_type;

  /**
   * @brief Constructs an iterator that refers to no span.
   *
   * @details Only useful as a placeholder to assign a real iterator to later.
   * It may be compared with other default-constructed iterators.
   */
  constexpr scatter_span_chunk_iterator() = default;

  /**
   * @brief Returns the span at the current position.
   * @return The span, trimmed to the scatter_span's view.
   */
  constexpr value_type get() const
  {
    // NOTE: the code doesn't check of m_index @ size or beyond since its UB to
    // dereference an iterator represented by `end()` and beyond. If contracts
    // are available, then a contract assert checks for this.
#if defined(__cpp_contracts)
    contract_assert(m_index < m_scatter_span->m_spans.size());
#endif

    return m_scatter_span->trimmed_chunk(m_index);
  }

  /**
   * @brief Returns the span at the current position.
   * @return The span, trimmed to the scatter_span's view.
   */
  constexpr value_type operator*() const
  {
    return get();
  }

  /**
   * @brief Returns a proxy object that allows member access to the current
   * span.
   */
  constexpr auto operator->() const
  {
    struct arrow_operator_proxy
    {
      // Cached span to be pull an address from
      value_type m_span;

      constexpr explicit arrow_operator_proxy(value_type p_span) noexcept
        : m_span(p_span)
      {
      }

      constexpr value_type const* operator->() const
      {
        // NOTE: `operator->` returns a temporary, this object, which will
        // outlive the expression, allowing this to be valid.
        return &m_span;
      }
    };
    return arrow_operator_proxy(get());
  }

  /**
   * @brief Prefix increment. Advances to the next span and updates the cache.
   * @return Reference to @c *this after advancing.
   */
  constexpr scatter_span_chunk_iterator& operator++()
  {
    ++m_index;
    return *this;
  }

  /**
   * @brief Postfix increment. Returns a copy of the iterator before advancing.
   * @return Copy of @c *this prior to the increment.
   */
  constexpr scatter_span_chunk_iterator operator++(int)
  {
    auto tmp = *this;
    ++(*this);
    return tmp;
  }

  /**
   * @brief Prefix decrement. Retreats to the previous span and updates the
   * cache.
   * @return Reference to @c *this after retreating.
   */
  constexpr scatter_span_chunk_iterator& operator--()
  {
    --m_index;
    return *this;
  }

  /**
   * @brief Postfix decrement. Returns a copy of the iterator before retreating.
   * @return Copy of @c *this prior to the decrement.
   */
  constexpr scatter_span_chunk_iterator operator--(int)
  {
    auto tmp = *this;
    --(*this);
    return tmp;
  }

  /**
   * @brief Returns a new iterator advanced by @p p_delta spans.
   * @param p_delta Number of spans to advance.
   * @return New iterator pointing @p p_delta spans ahead.
   */
  constexpr scatter_span_chunk_iterator operator+(difference_type p_delta) const
  {
    auto tmp = *this;
    tmp.m_index += p_delta;
    return tmp;
  }

  /**
   * @brief Returns a new iterator retreated by @p p_delta spans.
   * @param p_delta Number of spans to retreat.
   * @return New iterator pointing @p p_delta spans behind.
   */
  constexpr scatter_span_chunk_iterator operator-(difference_type p_delta) const
  {
    auto tmp = *this;
    tmp.m_index -= p_delta;
    return tmp;
  }

  /**
   * @brief Returns the signed span distance between two iterators.
   * @param p_other The iterator to subtract.
   * @return Number of spans from @p p_other to @c *this.
   */
  constexpr difference_type operator-(
    scatter_span_chunk_iterator const& p_other) const
  {
    return m_index - p_other.m_index;
  }

  /**
   * @brief Commutative addition: advances @p it by @p n spans.
   * @param n   Number of spans to advance.
   * @param it  Iterator to advance.
   * @return New iterator pointing @p n spans ahead of @p it.
   */
  friend constexpr scatter_span_chunk_iterator operator+(
    difference_type p_delta,
    scatter_span_chunk_iterator const& p_iterator)
  {
    return p_iterator + p_delta;
  }

  /**
   * @brief Equality comparison by underlying pointer.
   * @param p_other Iterator to compare against.
   * @return @c true if both iterators point to the same span.
   */
  constexpr bool operator==(scatter_span_chunk_iterator const& p_other) const
  {
    return (m_scatter_span == p_other.m_scatter_span) and
           (m_index == p_other.m_index);
  }

  /**
   * @brief Inequality comparison by underlying pointer.
   * @param p_other Iterator to compare against.
   * @return @c true if the iterators point to different spans.
   */
  constexpr bool operator!=(scatter_span_chunk_iterator const& p_other) const
  {
    return not(*this == p_other);
  };

private:
  friend class scatter_span<T>;
  /**
   * @brief Constructs an iterator for @p p_ssp pointing at @p p_ptr.
   * @param p_ssp Parent scatter_span providing trim metadata.
   * @param p_ptr Pointer into @p p_ssp's internal span array.
   * @note The cache is primed immediately on construction.
   */
  constexpr explicit scatter_span_chunk_iterator(scatter_span<T> const* p_ssp,
                                                 size_t p_initial_index)
    : m_scatter_span(p_ssp)
    , m_index(p_initial_index)
  {
  }

  scatter_span<T> const* m_scatter_span = nullptr;
  size_t m_index = 0;
};

/**
 * @brief Forward iterator over the elements of a scatter_span, in order.
 *
 * @details Each dereference yields a reference to one element. Stepping within
 * a chunk moves a pointer. Stepping off the end of a chunk moves to the first
 * element of the next non-empty chunk, so empty chunks are skipped. Get one
 * from @c scatter_span::begin() and @c scatter_span::end().
 *
 * @tparam T Element type of the underlying spans.
 */
export template<typename T>
class scatter_span_iterator
{
public:
  using iterator_concept = std::forward_iterator_tag;
  using iterator_category = std::forward_iterator_tag;
  using value_type = std::remove_cv_t<T>;
  using difference_type = std::ptrdiff_t;
  using pointer = T*;
  using reference = T&;

  /**
   * @brief Constructs an iterator that refers to no element.
   *
   * @details Only useful as a placeholder to assign a real iterator to later.
   * It may be compared with other default-constructed iterators.
   */
  constexpr scatter_span_iterator() = default;

  /**
   * @brief Returns the element at the current position.
   * @return A reference to the element.
   */
  constexpr T& operator*() const
  {
    return *m_element;
  }

  /**
   * @brief Returns the address of the element at the current position.
   * @return A pointer to the element.
   */
  constexpr T* operator->() const
  {
    return m_element;
  }

  /**
   * @brief Prefix increment. Advances to the next element.
   * @return Reference to @c *this after advancing.
   */
  constexpr scatter_span_iterator& operator++()
  {
    ++m_element;
    if (m_element == m_chunk_end) {
      m_chunk++;
      enter_chunk();
    }
    return *this;
  }

  /**
   * @brief Postfix increment. Returns a copy of the iterator before advancing.
   * @return Copy of @c *this prior to the increment.
   */
  constexpr scatter_span_iterator operator++(int)
  {
    auto tmp = *this;
    ++(*this);
    return tmp;
  }

  /**
   * @brief Equality comparison.
   * @param p_other Iterator to compare against.
   * @return @c true if both iterators are at the same position in the same
   * scatter_span.
   */
  constexpr bool operator==(scatter_span_iterator const& p_other) const
  {
    // The chunk tells apart the same element reached through two chunks that
    // view the same memory.
    return (m_element == p_other.m_element) and (m_chunk == p_other.m_chunk);
  }

private:
  friend class scatter_span<T>;

  /// Tag for the constructor of the past-the-end iterator
  struct end_tag
  {};

  /**
   * @brief Constructs an iterator at the first element of a scatter_span.
   * @param p_ssp Parent scatter_span providing the chunks and trims.
   */
  constexpr explicit scatter_span_iterator(scatter_span<T> const* p_ssp)
    : m_scatter_span(p_ssp)
  {
    enter_chunk();
  }

  /**
   * @brief Constructs the past-the-end iterator of a scatter_span.
   * @param p_ssp Parent scatter_span providing the chunks and trims.
   */
  constexpr scatter_span_iterator(scatter_span<T> const* p_ssp, end_tag)
    : m_scatter_span(p_ssp)
    , m_chunk(p_ssp->m_spans.size())
  {
  }

  /// Point at the first element of the current chunk, or of the next
  /// non-empty chunk after it. Past the last chunk, become the past-the-end
  /// iterator.
  constexpr void enter_chunk()
  {
    auto const chunk_count = m_scatter_span->m_spans.size();
    for (; m_chunk < chunk_count; m_chunk++) {
      auto const chunk = m_scatter_span->trimmed_chunk(m_chunk);
      if (not chunk.empty()) {
        m_element = chunk.data();
        m_chunk_end = chunk.data() + chunk.size();
        return;
      }
    }
    m_element = nullptr;
    m_chunk_end = nullptr;
  }

  scatter_span<T> const* m_scatter_span = nullptr;
  size_t m_chunk = 0;
  T* m_element = nullptr;
  T* m_chunk_end = nullptr;
};

/**
 * @brief The spans (chunks) of a scatter_span, as a range.
 *
 * @details Returned by @c scatter_span::spans(), for range-based for loops and
 * range algorithms that work on whole spans. It refers to the scatter_span, so
 * the scatter_span must outlive it.
 *
 * @tparam T Element type of the underlying spans.
 */
export template<typename T>
class scatter_span_chunks
{
public:
  /**
   * @brief Returns an iterator to the first span.
   * @return The scatter_span's @c span_begin().
   */
  [[nodiscard]] constexpr scatter_span_chunk_iterator<T> begin() const
  {
    return m_scatter_span->span_begin();
  }

  /**
   * @brief Returns a past-the-end iterator.
   * @return The scatter_span's @c span_end().
   */
  [[nodiscard]] constexpr scatter_span_chunk_iterator<T> end() const
  {
    return m_scatter_span->span_end();
  }

private:
  friend class scatter_span<T>;

  constexpr explicit scatter_span_chunks(scatter_span<T> const* p_ssp)
    : m_scatter_span(p_ssp)
  {
  }

  scatter_span<T> const* m_scatter_span = nullptr;
};

/**
  @brief A concept for types that can be in some way, converted to a @c
  std::span<T>. Used primarily to denote container types.

  @tparam T - the underlying type for a given spanable container.
 */
export template<typename T>
concept spanable = requires(T& t) {
  { std::span(t) };
};

/**
 * @brief Non-owning immutable view over a collection of disjoint memory spans.
 *
 * @details Works similarly to @c std::span, but the viewed elements do not
 * need to be contiguous in memory. Each constituent chunk is a separate
 * @c std::span<T>. Iterating, with @c begin() and @c end() or a range-based
 * for loop, yields each element in order. To work on whole chunks instead,
 * which is faster for copies and transfers, use @c spans(), or
 * @c span_begin() and @c span_end().
 *
 * Prefer @c scatter_span for ad-hoc, call-site construction. Commonly used for
 * when forwarding discontiguous buffers to an API without a heap allocation or
 * memcpy. Prefer @c scatter_array when the span set is reused or must outlive
 * the call site.
 *
 * @par Example
 * @code
 * void send_packet(mem::scatter_span<std::byte> payload);
 *
 * static std::array<std::byte, 4 const> header = { ... };
 * std::array<std::byte, 8> body   = { ... };
 * std::array<std::byte, 2> crc    = { ... };
 *
 * // Three discontiguous buffers assembled into one logical packet inline,
 * // with no heap allocation or memcpy:
 * send_packet({ header, body, crc });
 * @endcode
 *
 * @tparam T Element type. Elements are always accessed as @c T const.
 */
export template<typename T>
class scatter_span
{
public:
  /**
   * @brief Constructs a scatter_span directly from a span-of-spans.
   *
   * @details Used by @c scatter_array to hand its internal storage to the base
   * class. Assumes full extents of the first and last chunks with no trimming.
   * An empty span-of-spans produces a zero-length scatter_span.
   *
   * @param p_spans View over the array of chunk spans.
   */
  constexpr scatter_span(std::span<std::span<T> const> p_spans
                         [[MEM_LIFETIMEBOUND]])
    : m_spans(p_spans)
    , m_final_len(p_spans.empty() ? 0 : p_spans.back().size())
  {
  }

  /**
   * @brief Constructs a scatter_span from a brace-enclosed list of spans.
   *
   * @details The first and last spans are recorded for trim purposes. An empty
   * initializer list produces a zero-length scatter_span.
   *
   * @param p_spans Initializer list of @c std::span<T> chunks, in logical
   *                order.
   */
  constexpr scatter_span(std::initializer_list<std::span<T>> p_spans
                         [[MEM_LIFETIMEBOUND]])
    : scatter_span(
        std::span<std::span<T> const>(p_spans.begin(), p_spans.end()))
  {
  }

  /**
   * @brief Constructs a scatter_span from a brace-enclosed list of elements.
   *
   * @details For short, fixed data at the call site, which then needs no array
   * of its own. Only for a constant @c T, since the elements can't be changed.
   *
   * @code
   * void send(mem::scatter_span<std::uint8_t const> payload);
   *
   * send({ 0x01, 0x80 });
   * @endcode
   *
   * @param p_elements The elements, viewed as one chunk.
   * @param p_chunk Leave this out. It holds the chunk's span, and lasts for as
   *                long as the list does: until the end of the full expression.
   */
  constexpr scatter_span(
    std::initializer_list<std::remove_const_t<T>> p_elements
    [[MEM_LIFETIMEBOUND]],
    std::span<T>&& p_chunk [[MEM_LIFETIMEBOUND]] = {})
    requires std::is_const_v<T>
  {
    p_chunk = std::span<T>(p_elements.begin(), p_elements.size());
    m_spans = std::span<std::span<T> const>(&p_chunk, 1);
    m_final_len = p_chunk.size();
  }

  /**
   * @brief Constructs a scatter_span that points at a single object.
   *
   * @details Doesn't copy the object, so a function can also write to it.
   *
   * @code
   * void receive(mem::scatter_span<std::uint8_t> buffer);
   *
   * std::uint8_t status = 0;
   * receive(status);
   * @endcode
   *
   * @param p_element The object. It must be a @c T exactly: other types aren't
   *                  converted, since that would point at a copy.
   * @param p_chunk Leave this out. It holds the chunk's span, and lasts until
   *                the end of the full expression.
   */
  template<typename U>
    requires std::same_as<std::remove_const_t<U>, std::remove_const_t<T>> and
             std::convertible_to<U*, T*>
  constexpr scatter_span(U& p_element [[MEM_LIFETIMEBOUND]],
                         std::span<T>&& p_chunk [[MEM_LIFETIMEBOUND]] = {})
  {
    p_chunk = std::span<T>(std::addressof(p_element), 1);
    m_spans = std::span<std::span<T> const>(&p_chunk, 1);
    m_final_len = 1;
  }

  /**
   * @brief Construct an empty scatter span
   *
   */
  constexpr scatter_span() = default;

  /**
   * @brief Returns an iterator to the first element.
   *
   * @details Iterating from @c begin() to @c end() visits every element of
   * every chunk, in order, skipping empty chunks. A range-based for loop over
   * a scatter_span does the same. To visit whole chunks, use @c spans().
   *
   * @return @c scatter_span_iterator<T> pointing at the first element.
   */
  [[nodiscard]] constexpr scatter_span_iterator<T> begin() const&
  {
    return scatter_span_iterator<T>(this);
  }

  /**
   * @brief Deleted overload preventing iteration over a temporary
   * @c scatter_array.
   *
   * @details @c scatter_array owns its span-array storage (@c m_internal_arr).
   * Calling @c begin() on an rvalue would produce an iterator that outlives the
   * @c scatter_array temporary destroying that storage, leaving the returned
   * iterator dangling into freed memory. This overload is deleted to force a
   * compile-time error at the call site instead of runtime undefined behavior.
   *
   * @par Example (rejected at compile time)
   * @code
   * // ERROR: use of deleted function
   * auto it = mem::scatter_array(a, b, c).begin();
   * @endcode
   *
   * @par Fix: bind to a named variable first
   * @code
   * auto ssa = mem::scatter_array(a, b, c);
   * auto it = ssa.begin();  // OK — ssa outlives `it`
   * @endcode
   */
  constexpr scatter_span_iterator<T> begin() const&& = delete;

  /**
   * @brief Returns a past-the-end iterator.
   * @return @c scatter_span_iterator<T> pointing one past the last element.
   */
  [[nodiscard]] constexpr scatter_span_iterator<T> end() const&
  {
    return scatter_span_iterator<T>(
      this, typename scatter_span_iterator<T>::end_tag{});
  }

  /**
   * @brief Deleted overload preventing end-iteration over a temporary
   * @c scatter_array.
   *
   * @details Mirrors @c begin() const&& = delete for the same reason: an
   * end-iterator produced from an rvalue @c scatter_array would reference
   * storage (@c m_internal_arr) that no longer exists once the temporary is
   * destroyed at the end of the full-expression.
   *
   * @par Example (rejected at compile time)
   * @code
   * // ERROR: use of deleted function
   * auto it = mem::scatter_array(a, b, c).end();
   * @endcode
   *
   * @par Fix: bind to a named variable first
   * @code
   * auto ssa = mem::scatter_array(a, b, c);
   * auto it = ssa.end();  // OK — ssa outlives `it`
   * @endcode
   */
  constexpr scatter_span_iterator<T> end() const&& = delete;

  /**
   * @brief Returns an iterator to the first chunk.
   * @return @c scatter_span_chunk_iterator<T> pointing at the first chunk,
   * trimmed to this view.
   */
  [[nodiscard]] constexpr scatter_span_chunk_iterator<T> span_begin() const&
  {
    return scatter_span_chunk_iterator<T>(this, 0);
  }

  /**
   * @brief Deleted overload preventing chunk iteration over a temporary
   * @c scatter_array, for the same reason as @c begin() const&&.
   */
  constexpr scatter_span_chunk_iterator<T> span_begin() const&& = delete;

  /**
   * @brief Returns a past-the-end chunk iterator.
   * @return @c scatter_span_chunk_iterator<T> pointing one past the last chunk.
   */
  [[nodiscard]] constexpr scatter_span_chunk_iterator<T> span_end() const&
  {
    return scatter_span_chunk_iterator<T>(this, m_spans.size());
  }

  /**
   * @brief Deleted overload preventing chunk iteration over a temporary
   * @c scatter_array, for the same reason as @c begin() const&&.
   */
  constexpr scatter_span_chunk_iterator<T> span_end() const&& = delete;

  /**
   * @brief Returns the chunks of this scatter_span as a range.
   *
   * @details Each chunk is a @c std::span<T>, trimmed to this view. Empty
   * chunks are included. Working a chunk at a time is faster than an element
   * at a time for copies and transfers.
   *
   * @par Example
   * @code
   * std::array<int, 3> a = { 1, 2, 3 };
   * std::array<int, 2> b = { 4, 5 };
   * mem::scatter_array<int, 2> ssa(a, b);
   *
   * for (std::span<int> chunk : ssa.spans()) {
   *   // { 1, 2, 3 }, then { 4, 5 }
   * }
   * @endcode
   *
   * @return A range from @c span_begin() to @c span_end(). It refers to this
   * scatter_span, which must outlive it.
   */
  [[nodiscard]] constexpr scatter_span_chunks<T> spans() const&
  {
    return scatter_span_chunks<T>(this);
  }

  /**
   * @brief Deleted overload preventing chunk iteration over a temporary
   * @c scatter_array, for the same reason as @c begin() const&&.
   */
  constexpr scatter_span_chunks<T> spans() const&& = delete;

  /**
   * @brief Arguments for @c sub_scatter_span().
   * Offset - Logical element index to start from.
   * Count - Number of elements to include. (Defaults to all remaining)
   */
  struct sub_scatter_span_args
  {
    size_t offset = 0;
    size_t count = std::dynamic_extent;
  };

  /**
   * @brief Returns a sub-view of this scatter_span starting at a logical
   * element offset.
   *
   * @details Analogous to @c std::span::subspan. No data is copied; the
   * returned @c scatter_span references the same underlying memory with
   * adjusted trim values. If @p p_args.offset is at or beyond the total
   * length, an empty @c scatter_span is returned. If @p p_args.count exceeds
   * the remaining elements it is clamped to the available length.
   *
   * @par Example
   * @code
   * std::array<int, 3> a = { 1, 2, 3 };
   * std::array<int, 2> b = { 4, 5 };
   * std::array<int, 4> c = { 6, 7, 8, 9 };
   * mem::scatter_array<int, 3> ssa(a, b, c);  // length 9
   *
   * // Logical elements [2, 7) → { 3, 4, 5, 6, 7 }
   * auto sub = ssa.sub_scatter_span({ .offset = 2, .count = 5 });
   * @endcode
   *
   * @param p_args Offset and count describing the desired sub-range.
   * @return A new @c scatter_span<T> covering the requested elements.
   */
  constexpr scatter_span<T> sub_scatter_span(sub_scatter_span_args p_args) &
  {
    auto const len = length();
    if (p_args.offset >= len) {
      return {};
    }
    auto const count = std::min(p_args.count, len - p_args.offset);
    if (count == 0) {
      return {};
    }

    // The result is the elements from `first_element` to `last_element`, by
    // their index in this view. Walk the chunks in order, counting the
    // elements in the chunks before the current one, and stop at the chunk
    // each end falls in: the first chunk that ends after it. An empty chunk
    // ends where it begins, so the walk never stops on one.
    size_t const first_element = p_args.offset;
    size_t const last_element = (p_args.offset + count) - 1;

    size_t chunk = 0;
    size_t elements_before = 0;
    while ((elements_before + trimmed_chunk(chunk).size()) <= first_element) {
      elements_before += trimmed_chunk(chunk).size();
      chunk++;
    }
    size_t const first = chunk;
    size_t const first_index = first_element - elements_before;

    // The last element is at or after the first, so keep walking from here.
    while ((elements_before + trimmed_chunk(chunk).size()) <= last_element) {
      elements_before += trimmed_chunk(chunk).size();
      chunk++;
    }
    size_t const last = chunk;
    size_t const last_index = last_element - elements_before;

    // Positions in this view's first chunk are shifted by its start.
    size_t const raw_start =
      (first == 0) ? (first_index + m_start_pos) : first_index;
    // A single-chunk result's final length counts from its start, as the
    // iterator applies it after the start.
    size_t const final_len = (first == last) ? count : (last_index + 1);
    return scatter_span<T>({ .start_pos = raw_start, .final_len = final_len },
                           m_spans.subspan(first, (last - first) + 1));
  }

  /**
   * @brief Deleted overload preventing sub-view creation from a temporary
   * @c scatter_array.
   *
   * @details @c sub_scatter_span() returns a @c scatter_span<T> that views
   * @c scatter_array's internally owned span array. If called on an rvalue,
   * the returned @c scatter_span would reference storage destroyed at the end
   * of the full-expression that created the temporary @c scatter_array,
   * leaving the result dangling. This overload is deleted so misuse fails to
   * compile rather than producing a sub-view that reads freed memory.
   *
   * @par Example (rejected at compile time)
   * @code
   * // ERROR: use of deleted function
   * auto sub = mem::scatter_array(a, b, c).sub_scatter_span({ .count = 5 });
   * @endcode
   *
   * @par Fix: bind to a named variable first
   * @code
   * auto ssa = mem::scatter_array(a, b, c);
   * auto sub = ssa.sub_scatter_span({ .count = 5 });  // OK — ssa outlives sub
   * @endcode
   *
   * @note This restriction applies only to @c scatter_array, which owns its
   * span storage. @c scatter_span itself is safe to construct and use as a
   * temporary, since the data it views lives in the caller's expression, not
   * in the @c scatter_span object.
   */
  constexpr scatter_span<T> sub_scatter_span(sub_scatter_span_args p_args) && =
    delete;

  /**
   * @brief Returns the total number of logical elements across all chunks.
   *
   * @return Total element count.
   */
  [[nodiscard]] size_t length() const
  {
    if (m_spans.size() <= 1) {
      return m_final_len;
    }

    size_t res = m_spans[0].size() - m_start_pos;

    auto const second_to_last_element = m_spans.size() - 2;
    for (auto const& s : m_spans.subspan(1, second_to_last_element)) {
      res += s.size();
    }

    return res + m_final_len;
  }

  /**
   * @brief Returns whether the view has no elements.
   *
   * @details Equivalent to `length() == 0`, but stops at the first chunk with
   * elements instead of counting every chunk. It takes constant time unless
   * the view starts with empty chunks, which it walks past.
   *
   * @return True if no chunk has an element in the view.
   */
  [[nodiscard]] constexpr bool empty() const
  {
    if (m_spans.size() <= 1) {
      return m_final_len == 0;
    }

    if (m_spans[0].size() > m_start_pos) {
      return false;
    }

    auto const second_to_last_element = m_spans.size() - 2;
    for (auto const& s : m_spans.subspan(1, second_to_last_element)) {
      if (not s.empty()) {
        return false;
      }
    }

    return m_final_len == 0;
  }

  friend class scatter_span_chunk_iterator<T>;
  friend class scatter_span_iterator<T>;

protected:
  /**
   * @brief Trim metadata produced by @c sub_scatter_span().
   */
  struct position_data
  {
    size_t start_pos =
      0;  ///< Index into the first chunk to begin reading from.
    size_t final_len = 0;  ///< Number of elements to read from the last chunk.
  };

  /**
   * @brief Constructs a trimmed scatter_span with explicit position metadata.
   *
   * @details Used internally by @c sub_scatter_span() to produce a sub-view
   * without copying data.
   *
   * @param p_pos   Trim parameters for the first and last chunks.
   * @param p_spans The subset of chunk spans to reference.
   */
  constexpr scatter_span(position_data p_pos,
                         std::span<std::span<T> const> p_spans)
    : m_spans(p_spans)
    , m_start_pos(p_pos.start_pos)
    , m_final_len(p_pos.final_len)
  {
  }

  std::span<std::span<T> const> m_spans{};
  size_t m_start_pos = 0;
  size_t m_final_len = 0;

private:
  /// The chunk at `p_index` as the iterator presents it, trimmed by this
  /// view's start and final length. In a single-chunk view, the final length
  /// counts from the start, since it is applied after it.
  [[nodiscard]] constexpr std::span<T> trimmed_chunk(size_t p_index) const
  {
    auto chunk = m_spans[p_index];
    if (p_index == 0) {
      chunk = chunk.subspan(m_start_pos);
    }
    if (p_index == (m_spans.size() - 1)) {
      chunk = chunk.first(m_final_len);
    }
    return chunk;
  }
};

/**
 * @brief Owning scatter span. Stores the chunk span array internally and
 * exposes the full @c scatter_span interface.
 *
 * @details Unlike @c scatter_span, @c scatter_array owns the @c std::span
 * descriptors (not the underlying data). This makes it safe to store as a
 * member or return from a function without dangling. The number of chunks @p N
 * is fixed at compile time; the backing arrays themselves remain external and
 * must outlive the @c scatter_array.
 *
 * Prefer @c scatter_array when the same set of chunks is iterated or
 * sub-spanned multiple times across a lifetime (e.g. a reusable packet
 * descriptor). Prefer @c scatter_span for single-use, call-site construction.
 *
 * @par Example
 * @code
 * std::array<int, 3> first  = { 1, 2, 3 };
 * std::array<int, 2> second = { 4, 5 };
 * std::array<int, 4> third  = { 6, 7, 8, 9 };
 *
 * // N deduced as 3 via CTAD
 * mem::scatter_array ssa(first, second, third);
 *
 * // Reuse: take different sub-views without re-specifying chunks each time
 * auto head = ssa.sub_scatter_span({ .count = 5 });       // { 1,2,3,4,5 }
 * auto tail = ssa.sub_scatter_span({ .offset = 5 });      // { 6,7,8,9 }
 * auto mid  = ssa.sub_scatter_span({ .offset = 2, .count = 5 }); // { 3,4,5,6,7
 * }
 * @endcode
 *
 * @tparam T Element type.
 * @tparam N Number of chunk spans stored internally.
 */
export template<typename T, size_t N>
class scatter_array
  : private detail::scatter_array_storage<T, N>
  , public scatter_span<T>
{
public:
  /**
   * @brief Constructs a scatter_array from any number of spanable containers.
   *
   * @details Each argument is converted to @c std::span<T const> and stored in
   * the internal array. The base @c scatter_span is then initialized to view
   * that array. @p N must equal @c sizeof...(p_spans).
   *
   * @tparam Spans Pack of spanable container types (e.g. @c std::array,
   *               @c std::vector).
   * @param p_spans Containers whose spans form the logical sequence.
   */
  template<spanable... Spans>
  constexpr scatter_array(Spans&&... p_spans)
    : detail::scatter_array_storage<T, N>{
      .m_internal_arr = { std::span<T>(p_spans)... },
    }
    , scatter_span<T>(std::span<std::span<T> const>(this->m_internal_arr))
  {
  }
};

/**
 * @brief Deduction guide for @c scatter_array.
 *
 * @details Deduces @c T from the value type of the first argument and @c N
 * from the total argument count. All arguments must have the same element type.
 */
export template<spanable First, spanable... Spans>
  requires(
    std::same_as<
      typename decltype(std::span(std::declval<First&>()))::value_type,
      typename decltype(std::span(std::declval<Spans&>()))::value_type> &&
    ...)
scatter_array(First& p_first, Spans&&... p_spans) -> scatter_array<
  typename std::remove_reference_t<decltype(p_first)>::value_type,
  sizeof...(p_spans) + 1>;
/**
 * @brief Walk two scatter spans side by side, one contiguous run at a time
 *
 * @details Calls @p p_function with the longest pair of spans, one from each
 * scatter span, that starts at the same logical position and is contiguous
 * in both. Each run ends at whichever chunk boundary comes first, so every
 * element of both scatter spans is passed exactly once, in order. Empty
 * chunks are skipped.
 *
 * While both scatter spans have elements left, the two spans of a run are
 * the same size. Once one of them runs out, its span is empty and the run is
 * the rest of the other's current chunk. Use this for transfers that move
 * two buffers in lockstep, such as a full duplex bus where one side may be
 * shorter than the other.
 *
 * @par Example
 * @code
 * std::array<int, 2> a = { 1, 2 };
 * std::array<int, 3> b = { 3, 4, 5 };
 * std::array<int, 4> c = { 6, 7, 8, 9 };
 * std::array<int, 1> d = { 10 };
 * std::array<int, 1> e = { 11 };
 *
 * // Runs: ({1, 2}, {6, 7}), ({3, 4}, {8, 9}), ({5}, {10}), ({}, {11})
 * mem::for_each_run(mem::scatter_span<int>{ a, b },
 *                   mem::scatter_span<int>{ c, d, e },
 *                   [](std::span<int> p_first, std::span<int> p_second) {
 *                     // ...
 *                   });
 * @endcode
 *
 * @tparam T - element type of the first scatter span
 * @tparam U - element type of the second scatter span
 * @tparam Function - callable as @c void(std::span<T>, std::span<U>)
 * @param p_first - the first scatter span
 * @param p_second - the second scatter span
 * @param p_function - called once per run, with the first scatter span's
 * part of the run, then the second's
 */
export template<typename T, typename U, typename Function>
  requires std::invocable<Function&, std::span<T>, std::span<U>>
constexpr void for_each_run(scatter_span<T> p_first,
                            scatter_span<U> p_second,
                            Function&& p_function)
{
  auto first_chunks = p_first.span_begin();
  auto const first_end = p_first.span_end();
  auto second_chunks = p_second.span_begin();
  auto const second_end = p_second.span_end();
  std::span<T> first_chunk{};
  std::span<U> second_chunk{};

  while (true) {
    while (first_chunk.empty() and (first_chunks != first_end)) {
      first_chunk = *first_chunks++;
    }
    while (second_chunk.empty() and (second_chunks != second_end)) {
      second_chunk = *second_chunks++;
    }
    if (first_chunk.empty() and second_chunk.empty()) {
      return;
    }

    auto run = std::max(first_chunk.size(), second_chunk.size());
    if (not first_chunk.empty() and not second_chunk.empty()) {
      run = std::min(first_chunk.size(), second_chunk.size());
    }
    auto const first_run = first_chunk.first(std::min(run, first_chunk.size()));
    auto const second_run =
      second_chunk.first(std::min(run, second_chunk.size()));
    p_function(first_run, second_run);
    first_chunk = first_chunk.subspan(first_run.size());
    second_chunk = second_chunk.subspan(second_run.size());
  }
}
}  // namespace mem
