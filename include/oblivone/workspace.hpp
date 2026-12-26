#ifndef OBLIVONE_WORKSPACE_HPP
#define OBLIVONE_WORKSPACE_HPP

#include <cstddef>
#include <cstdint>
#include <memory>

namespace oblivone {
namespace detail {
struct workspace_access;

template<class T>
struct scratch_array {
    std::unique_ptr<T[]> ptr;
    std::size_t count = 0;

    T* acquire(std::size_t n) {
        if (n && (!ptr || n > count)) {
            // No live input depends on the previous scratch contents.
            ptr.reset();
            ptr.reset(new T[n]);
            count = n;
        }
        return ptr.get();
    }
};
}  // namespace detail

// Optional reusable storage for successive calls. Use a separate workspace
// for each concurrent or nested invocation. Capacity is measured in elements.
template<class T>
class workspace {
public:
    void reserve(std::size_t n) { elements_.acquire(n); }
    std::size_t capacity() const noexcept { return elements_.ptr ? elements_.count : 0; }
    void release() noexcept {
        indices_ = {};
        elements_ = {};
    }

private:
    friend struct detail::workspace_access;
    detail::scratch_array<T> elements_;
    detail::scratch_array<std::uint16_t> indices_;
};

namespace detail {
struct workspace_access {
    template<class T>
    static T* elements(workspace<T>& work, std::size_t n) {
        return work.elements_.acquire(n);
    }

    template<class T>
    static std::uint16_t* indices(workspace<T>& work, std::size_t n) {
        return work.indices_.acquire(n);
    }
};
}  // namespace detail
}  // namespace oblivone

#endif  // OBLIVONE_WORKSPACE_HPP
