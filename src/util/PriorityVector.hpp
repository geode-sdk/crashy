#pragma once
#include <vector>
#include <algorithm>

namespace crashy {

/// Takes a typename D that has a priority() virtual function which returns `int`.
/// Contains the elements in an order always sorted by priority.
/// Order is undefined if `priority` can change at any time.
template <typename D>
class PriorityVector {
public:
    using iterator = typename std::vector<D*>::iterator;

    PriorityVector() = default;

    void insert(D* item) {
        auto it = upper_bound(item->priority());
        m_items.insert(it, item);
    }

    auto begin(this auto&& self) {
        return self.m_items.begin();
    }

    auto end(this auto&& self) {
        return self.m_items.end();
    }

    bool empty() const {
        return m_items.empty();
    }

    size_t size() const {
        return m_items.size();
    }

private:
    std::vector<D*> m_items;

    auto lower_bound(int priority) {
        return std::lower_bound(m_items.begin(), m_items.end(), priority, [](D* a, int b) {
            return a->priority() < b;
        });
    }

    auto upper_bound(int priority) {
        return std::upper_bound(m_items.begin(), m_items.end(), priority, [](int a, D* b) {
            return a < b->priority();
        });
    }
};

}