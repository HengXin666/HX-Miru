// LRU map bounded by the summed byte cost of its values; not thread safe, callers lock
#pragma once

#include <QHash>

#include <list>
#include <utility>

namespace mitemite {

template <typename Key, typename Value>
class ByteLruCache
{
public:
    explicit ByteLruCache(qint64 maxBytes) : m_max(maxBytes) {}

    // Inserts or replaces; evicts least recently used entries until the total fits. A value larger than
    // the whole budget is not kept
    void insert(const Key &key, Value value, qint64 cost)
    {
        remove(key);
        if (cost > m_max)
            return;
        m_order.emplace_front(key, Entry{std::move(value), cost});
        m_map.insert(key, m_order.begin());
        m_bytes += cost;
        trim();
    }

    // Marks the entry most recently used; nullptr when absent
    const Value *find(const Key &key)
    {
        auto it = m_map.find(key);
        if (it == m_map.end())
            return nullptr;
        m_order.splice(m_order.begin(), m_order, it.value());
        return &it.value()->second.value;
    }

    // Looks without touching the order
    const Value *peek(const Key &key) const
    {
        auto it = m_map.constFind(key);
        return it == m_map.constEnd() ? nullptr : &it.value()->second.value;
    }

    bool contains(const Key &key) const { return m_map.contains(key); }

    void remove(const Key &key)
    {
        auto it = m_map.find(key);
        if (it == m_map.end())
            return;
        m_bytes -= it.value()->second.cost;
        m_order.erase(it.value());
        m_map.erase(it);
    }

    void clear()
    {
        m_map.clear();
        m_order.clear();
        m_bytes = 0;
    }

    void setMaxBytes(qint64 maxBytes)
    {
        m_max = maxBytes;
        trim();
    }

    qint64 maxBytes() const { return m_max; }
    qint64 bytes() const { return m_bytes; }
    qsizetype size() const { return m_map.size(); }

private:
    struct Entry
    {
        Value value;
        qint64 cost = 0;
    };
    using Order = std::list<std::pair<Key, Entry>>;

    void trim()
    {
        while (m_bytes > m_max && !m_order.empty()) {
            auto &last = m_order.back();
            m_bytes -= last.second.cost;
            m_map.remove(last.first);
            m_order.pop_back();
        }
    }

    qint64 m_max = 0;
    qint64 m_bytes = 0;
    Order m_order;
    QHash<Key, typename Order::iterator> m_map;
};

} // namespace mitemite
