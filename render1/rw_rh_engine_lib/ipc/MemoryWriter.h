//
// Created by peter on 25.06.2020.
//
#pragma once
#include <Engine/Common/ArrayProxy.h>
#include <Windows.h>
#include <cstdint>
namespace rh::rw::engine
{
class MemoryWriter
{
  private:
    uint64_t offset = 0;
    void *   memory = nullptr;
    uint64_t capacity = 0;   // 0 = без проверки

  public:
    MemoryWriter( void *_memory, uint64_t _capacity = 0 )
        : memory( _memory ), capacity( _capacity )
    {
    }

    bool Overflow( uint64_t bytes ) const
    {
        return capacity != 0 && ( offset + bytes ) > capacity;
    }

    void Skip( uint64_t p ) { offset += p; }
    void SeekFromCurrent( int64_t p ) { offset += p; }

    template <typename T> void Write( T *data )
    {
        if ( Overflow( sizeof( T ) ) )
            return;
        CopyMemory( static_cast<char *>( memory ) + offset, data, sizeof( T ) );
        offset += sizeof( T );
    }
    template <typename T> void Write( T *data, uint64_t count )
    {
        const uint64_t bytes = sizeof( T ) * count;
        if ( Overflow( bytes ) )
            return;
        CopyMemory( static_cast<char *>( memory ) + offset, data, bytes );
        offset += bytes;
    }
    template <typename T> void Write( const rh::engine::ArrayProxy<T> &data )
    {
        const uint64_t bytes = sizeof( T ) * data.Size();
        if ( Overflow( bytes ) )
            return;
        CopyMemory( static_cast<char *>( memory ) + offset, data.Data(), bytes );
        offset += bytes;
    }
    template <typename T> T &Current()
    {
        return *reinterpret_cast<T *>(
            ( static_cast<char *>( memory ) + offset ) );
    }

    template <typename T> T *CurrentPtr()
    {
        return reinterpret_cast<T *>(
            ( static_cast<char *>( memory ) + offset ) );
    }
    uint64_t Pos() { return offset; }
};
} // namespace rh::rw::engine