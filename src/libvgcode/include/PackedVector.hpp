#ifndef VGCODE_PACKEDVECTOR_HPP
#define VGCODE_PACKEDVECTOR_HPP

#include <cstddef>
#include <cstdint>
#include <iterator>
#include <utility>
#include <vector>

namespace libvgcode {

//
// List of records, some fields of which seldom change from one record to the next. Those fields are stored once for
// each run of records that share them, so a long list takes about half the memory of a vector of records.
// Records are appended whole and read by value.
//
// Fields splits a record:
//     struct Own                                       the fields kept for every record
//     struct Shared                                    the other ones, comparable with ==
//     static Own own(const Record&);
//     static Shared shared(const Record&);
//     static Record record(const Own&, const Shared&);
//
template<class Record, class Fields>
class PackedVector
{
public:
    using Own    = typename Fields::Own;
    using Shared = typename Fields::Shared;

    class const_iterator
    {
    public:
        // Holds the record that operator-> gives access to
        struct Pointer
        {
            Record record;
            const Record* operator->() const { return &record; }
        };

        using iterator_category = std::random_access_iterator_tag;
        using value_type        = Record;
        using difference_type   = std::ptrdiff_t;
        using pointer           = Pointer;
        using reference         = Record;

        const_iterator() = default;
        const_iterator(const PackedVector* list, size_t id) : m_list(list), m_id(id) {}

        Record operator*() const { return (*m_list)[m_id]; }
        Pointer operator->() const { return { (*m_list)[m_id] }; }
        Record operator[](difference_type n) const { return (*m_list)[m_id + n]; }

        const_iterator& operator++() { ++m_id; return *this; }
        const_iterator& operator--() { --m_id; return *this; }
        const_iterator operator++(int) { const_iterator ret = *this; ++m_id; return ret; }
        const_iterator operator--(int) { const_iterator ret = *this; --m_id; return ret; }
        const_iterator& operator+=(difference_type n) { m_id += n; return *this; }
        const_iterator& operator-=(difference_type n) { m_id -= n; return *this; }
        const_iterator operator+(difference_type n) const { return { m_list, m_id + n }; }
        const_iterator operator-(difference_type n) const { return { m_list, m_id - n }; }
        difference_type operator-(const const_iterator& other) const
        {
            return static_cast<difference_type>(m_id) - static_cast<difference_type>(other.m_id);
        }

        bool operator==(const const_iterator& other) const { return m_id == other.m_id; }
        bool operator!=(const const_iterator& other) const { return m_id != other.m_id; }
        bool operator<(const const_iterator& other) const { return m_id < other.m_id; }
        bool operator>(const const_iterator& other) const { return m_id > other.m_id; }
        bool operator<=(const const_iterator& other) const { return m_id <= other.m_id; }
        bool operator>=(const const_iterator& other) const { return m_id >= other.m_id; }

    private:
        const PackedVector* m_list{ nullptr };
        size_t m_id{ 0 };
    };

    size_t size() const { return m_items.size(); }
    bool empty() const { return m_items.empty(); }
    void reserve(size_t count) { m_items.reserve(count); }
    void shrink_to_fit()
    {
        m_items.shrink_to_fit();
        m_shared.shrink_to_fit();
    }
    // Frees the memory as well
    void clear()
    {
        std::vector<Item>().swap(m_items);
        std::vector<Shared>().swap(m_shared);
    }

    void push_back(const Record& record)
    {
        Shared shared = Fields::shared(record);
        if (m_shared.empty() || !(m_shared.back() == shared))
            m_shared.push_back(std::move(shared));
        m_items.push_back({ Fields::own(record), static_cast<uint32_t>(m_shared.size() - 1) });
    }

    Record operator[](size_t id) const
    {
        const Item& item = m_items[id];
        return Fields::record(item.own, m_shared[item.shared_id]);
    }

    // The fields of one record, without building all of it
    const Own& own(size_t id) const { return m_items[id].own; }
    const Shared& shared(size_t id) const { return m_shared[m_items[id].shared_id]; }

    const_iterator begin() const { return { this, 0 }; }
    const_iterator end() const { return { this, m_items.size() }; }

    // Calls fn on the shared fields of every run of records
    template<class Fn> void update_shared(Fn fn)
    {
        for (Shared& shared : m_shared)
            fn(shared);
    }

    size_t size_in_bytes() const { return m_items.capacity() * sizeof(Item) + m_shared.capacity() * sizeof(Shared); }

private:
    struct Item
    {
        Own own;
        uint32_t shared_id;
    };

    std::vector<Item> m_items;
    std::vector<Shared> m_shared;
};

} // namespace libvgcode

#endif // VGCODE_PACKEDVECTOR_HPP
