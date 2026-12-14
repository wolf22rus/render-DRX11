//
// Created by peter on 25.06.2020.
//
#pragma once
#include <cstdint>
#include <cstdio>
namespace rh::rw::engine
{
class MemoryReader
{
  private:
    uint64_t offset   = 0;
    void *   memory   = nullptr;
    uint64_t capacity = 0; // 0 = без проверки
    bool     overflow = false;

  public:
    MemoryReader( void *_memory, uint64_t _capacity = 0 )
        : memory( _memory ), capacity( _capacity )
    {
    }

    bool Overflowed() const { return overflow; }

    void Skip( uint64_t p )
    {
        if ( capacity != 0 && offset + p > capacity )
        {
            overflow = true;
            return;
        }
        offset += p;
    }

    template <typename T> [[nodiscard]] T *Read()
    {
        if ( capacity != 0 && offset + sizeof( T ) > capacity )
        {
            // FIX: раньше читали мусор за границей буфера -> vector too long
            overflow = true;
            static T s_zero{};
            return &s_zero;
        }
        T *start = static_cast<T *>(
            static_cast<void *>( static_cast<char *>( memory ) + offset ) );
        offset += sizeof( T );
        return start;
    }

    template <typename T> [[nodiscard]] T *Read( uint64_t count )
    {
        const uint64_t bytes = sizeof( T ) * count;
        if ( capacity != 0 && ( offset + bytes > capacity ) )
        {
            // FIX: count пришёл из повреждённых данных -> не разыменовываем
            std::fprintf( stderr,
                          "[MemoryReader] overflow: offset=%llu bytes=%llu "
                          "cap=%llu\n",
                          static_cast<unsigned long long>( offset ),
                          static_cast<unsigned long long>( bytes ),
                          static_cast<unsigned long long>( capacity ) );
            overflow = true;
            static T s_zero{};
            return &s_zero;
        }
        T *start = static_cast<T *>(
            static_cast<void *>( static_cast<char *>( memory ) + offset ) );
        offset += bytes;
        return start;
    }

    [[nodiscard]] uint64_t Pos() { return offset; }
    [[nodiscard]] void *   CurrentAddress()
    {
        return static_cast<void *>( static_cast<char *>( memory ) + offset );
    }
};
} // namespace rh::rw::engine
