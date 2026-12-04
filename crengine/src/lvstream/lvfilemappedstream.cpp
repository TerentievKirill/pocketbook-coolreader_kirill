/***************************************************************************
 *   CoolReader engine                                                     *
 *   Copyright (C) 2009-2011 Vadim Lopatin <coolreader.org@gmail.com>      *
 *   Copyright (C) 2011 Konstantin Potapov <pkbo@users.sourceforge.net>    *
 *   Copyright (C) 2018 EXL <exlmotodev@gmail.com>                         *
 *   Copyright (C) 2020,2021 Aleksey Chernov <valexlin@gmail.com>          *
 *                                                                         *
 *   This program is free software; you can redistribute it and/or         *
 *   modify it under the terms of the GNU General Public License           *
 *   as published by the Free Software Foundation; either version 2        *
 *   of the License, or (at your option) any later version.                *
 *                                                                         *
 *   This program is distributed in the hope that it will be useful,       *
 *   but WITHOUT ANY WARRANTY; without even the implied warranty of        *
 *   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the         *
 *   GNU General Public License for more details.                          *
 *                                                                         *
 *   You should have received a copy of the GNU General Public License     *
 *   along with this program; if not, write to the Free Software           *
 *   Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston,            *
 *   MA 02110-1301, USA.                                                   *
 ***************************************************************************/

#include "lvfilemappedstream.h"
#include "lvstreamutils.h"
#include "crlog.h"
#include <algorithm>
#include <limits>

#if !defined(__SYMBIAN32__) && defined(_WIN32)
extern "C" {
#include <windows.h>
}
#include <io.h>
#else
#include <sys/types.h>
#include <sys/stat.h>
#include <dirent.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <errno.h>
#endif

LVStreamBufferRef LVFileMappedStream::GetReadBuffer(lvpos_t pos, lvpos_t size)
{
    LVStreamBufferRef res;
    if ( (m_mode!=LVOM_APPEND && m_mode!=LVOM_READ) || pos > m_size || size > m_size - pos || size == 0 )
        return res;
    if (!m_map) {
        const lvpos_t savedPos = m_pos;
        res = LVStream::GetReadBuffer(pos, size);
        m_pos = savedPos;
        return res;
    }
    return LVStreamBufferRef ( new LVBuffer( this, m_map + pos, size, true ) );
}

LVStreamBufferRef LVFileMappedStream::GetWriteBuffer(lvpos_t pos, lvpos_t size)
{
    LVStreamBufferRef res;
    if ( !m_map )
        return res;
    if ( m_mode!=LVOM_APPEND || pos > m_size || size > m_size - pos || size == 0 )
        return res;
    return LVStreamBufferRef ( new LVBuffer( this, m_map + pos, size, false ) );
}

lverror_t LVFileMappedStream::Seek(lvoffset_t offset, lvseek_origin_t origin, lvpos_t* pNewPos)
{
    lvpos_t newpos;
    if (!LVSeekWithin(m_pos, m_size, offset, origin, newpos))
        return LVERR_FAIL;
    if ( pNewPos!=NULL )
        *pNewPos = newpos;
    m_pos = newpos;
    return LVERR_OK;
}

lverror_t LVFileMappedStream::Tell(lvpos_t* pPos)
{
    *pPos = m_pos;
    return LVERR_OK;
}

lvpos_t LVFileMappedStream::SetPos(lvpos_t p)
{
    if ( p<=m_size ) {
        m_pos = p;
        return m_pos;
    }
    return (lvpos_t)(~0);
}

lverror_t LVFileMappedStream::error()
{
#if defined(_WIN32)
    if ( m_hFile!=NULL ) {
        UnMap();
        if ( !CloseHandle(m_hFile) )
            CRLog::error("Error while closing file handle");
        m_hFile = NULL;
    }
#else
    if ( m_fd!= -1 ) {
        CRLog::trace("Closing mapped file %s", UnicodeToUtf8(GetName()).c_str() );
        UnMap();
        ::close(m_fd);
    }
    m_fd = -1;
#endif
    m_map = NULL;
    m_size = 0;
    m_pos = 0;
    m_mode = LVOM_ERROR;
    return LVERR_FAIL;
}

lverror_t LVFileMappedStream::Read(void* buf, lvsize_t count, lvsize_t* nBytesRead)
{
    if (nBytesRead)
        *nBytesRead = 0;
    // ZIP headers can have empty extra fields.
    if (!count)
        return LVERR_OK;
    if (m_pos >= m_size)
        return LVERR_FAIL;
    if (count > m_size - m_pos)
        count = m_size - m_pos;
    if (m_map) {
        memcpy(buf, m_map + m_pos, count);
    } else {
#ifdef __linux__
        // The archive keeps this stream after the initial mapping is released.
        // Positional reads keep fragment seeks independent of the descriptor.
        ssize_t bytes;
        do {
#if LVLONG_FILE_SUPPORT == 1
            bytes = pread64(m_fd, buf, count, m_pos);
#else
            bytes = pread(m_fd, buf, count, m_pos);
#endif
        } while (bytes < 0 && errno == EINTR);
        if (bytes <= 0)
            return LVERR_FAIL;
        count = static_cast<lvsize_t>(bytes);
#else
        return LVERR_FAIL;
#endif
    }
    m_pos += count;
    if (nBytesRead)
        *nBytesRead = count;
    return LVERR_OK;
}

bool LVFileMappedStream::readExact(void *buf, lvsize_t count)
{
    const lvpos_t position = m_pos;
    lvsize_t actual;
    if (count <= m_size - position && Read(buf, count, &actual) == LVERR_OK && actual == count)
        return true;
    m_pos = position;
    return false;
}

bool LVFileMappedStream::Read(lUInt8* buf)
{
    return readExact(buf, 1);
}

bool LVFileMappedStream::Read(lUInt16* buf)
{
    lUInt8 bytes[2];
    if (!readExact(bytes, sizeof(bytes)))
        return false;
    *buf = bytes[0] | (static_cast<lUInt16>(bytes[1]) << 8);
    return true;
}

bool LVFileMappedStream::Read(lUInt32* buf)
{
    lUInt8 bytes[4];
    if (!readExact(bytes, sizeof(bytes)))
        return false;
    *buf = bytes[0] | (static_cast<lUInt32>(bytes[1]) << 8) |
        (static_cast<lUInt32>(bytes[2]) << 16) | (static_cast<lUInt32>(bytes[3]) << 24);
    return true;
}

int LVFileMappedStream::ReadByte()
{
    lUInt8 byte;
    return readExact(&byte, 1) ? byte : -1;
}

#ifdef __linux__
lverror_t LVFileMappedStream::getcrc32(lUInt32 &dst)
{
    if (!m_map || m_mode != LVOM_READ)
        return LVNamedStream::getcrc32(dst);
    if (!_crc) {
        // The checksum must scan the whole archive, even if most assets
        // will be read much later. Drop our references to completed ranges.
        constexpr lvsize_t chunkSize = 512 * 1024;
        for (lvpos_t pos = 0; pos < m_size;) {
            const lvsize_t count = std::min(chunkSize, m_size - pos);
            _crc = lStr_crc32(_crc, m_map + pos, count);
            if (m_size > chunkSize)
                madvise(m_map + pos, count, MADV_DONTNEED);
            pos += count;
        }
    }
    dst = _crc;
    return LVERR_OK;
}

void LVFileMappedStream::releaseReadMapping()
{
    if (m_map && m_mode == LVOM_READ && !m_bufferCount)
        UnMap();
}
#endif

lverror_t LVFileMappedStream::Write(const void* buf, lvsize_t count, lvsize_t* nBytesWritten)
{
    if ( m_mode!=LVOM_APPEND )
        return LVERR_FAIL;
    lvsize_t maxSize = (lvsize_t)(m_size - m_pos);
    if ( maxSize<=0 )
        return LVERR_FAIL; // Writes are limited to the mapped extent.
    if ( count > maxSize || count > m_size )
        count = maxSize;
    memcpy( m_map + m_pos, buf, count );
    m_pos += count;
    if ( nBytesWritten )
        *nBytesWritten = count;
    return LVERR_OK;
}

LVFileMappedStream* LVFileMappedStream::CreateFileStream(lString32 fname, lvopen_mode_t mode, lvsize_t minSize)
{
    LVFileMappedStream * f = new LVFileMappedStream();
    if ( f->OpenFile( fname, mode, minSize )==LVERR_OK ) {
        return f;
    } else {
        delete f;
        return NULL;
    }
}

lverror_t LVFileMappedStream::Map()
{
    if (!m_size)
        return m_mode == LVOM_APPEND ? LVERR_OK : error();
#if defined(_WIN32)
    m_hMap = CreateFileMapping(
                 m_hFile,
                 NULL,
                 (m_mode==LVOM_READ)?PAGE_READONLY:PAGE_READWRITE, //flProtect,
                 0,
                 0,
                 NULL
                 );
    if ( m_hMap==NULL ) {
        DWORD err = GetLastError();
        CRLog::error( "LVFileMappedStream::Map() -- Cannot map file to memory, err=%08x, hFile=%p", err, m_hFile );
        return error();
    }
    m_map = (lUInt8*) MapViewOfFile(
                m_hMap,
                m_mode==LVOM_READ ? FILE_MAP_READ : FILE_MAP_READ|FILE_MAP_WRITE,
                0,
                0,
                m_size
                );
    if ( m_map==NULL ) {
        CRLog::error( "LVFileMappedStream::Map() -- Cannot map file to memory" );
        return error();
    }
    return LVERR_OK;
#else
    int mapFlags = (m_mode==LVOM_READ) ? PROT_READ : PROT_READ | PROT_WRITE;
    void *mapping = mmap(0, m_size, mapFlags, MAP_SHARED, m_fd, 0);
    if (mapping == MAP_FAILED) {
        CRLog::error("LVFileMappedStream::Map() -- Cannot map file to memory");
        return error();
    }
    m_map = static_cast<lUInt8 *>(mapping);
    return LVERR_OK;
#endif
}

lverror_t LVFileMappedStream::UnMap()
{
#if defined(_WIN32)
    lverror_t res = LVERR_OK;
    if ( m_map!=NULL ) {
        if ( !UnmapViewOfFile( m_map ) ) {
            CRLog::error("LVFileMappedStream::UnMap() -- Error while unmapping file");
            res = LVERR_FAIL;
        }
        m_map = NULL;
    }
    if ( m_hMap!=NULL ) {
        if ( !CloseHandle( m_hMap ) ) {
            CRLog::error("LVFileMappedStream::UnMap() -- Error while unmapping file");
            res = LVERR_FAIL;
        }
        m_hMap = NULL;
    }
    return res;
#else
    if (m_map && munmap(m_map, m_size) == -1) {
        CRLog::error("LVFileMappedStream::UnMap() -- Error while unmapping file");
        return LVERR_FAIL;
    }
    m_map = nullptr;
    return LVERR_OK;
#endif
}

lverror_t LVFileMappedStream::SetSize(lvsize_t size)
{
    if (m_mode != LVOM_APPEND)
        return LVERR_FAIL;
    if (size == m_size)
        return LVERR_OK;
    // A caller can keep a direct buffer alive independently of the stream.
    if (m_bufferCount || size > std::numeric_limits<size_t>::max())
        return LVERR_FAIL;
#if defined(_WIN32)
    using FileOffset = LONGLONG;
#elif LVLONG_FILE_SUPPORT == 1
    using FileOffset = off64_t;
#else
    using FileOffset = off_t;
#endif
    if (size > static_cast<lUInt64>(std::numeric_limits<FileOffset>::max()))
        return LVERR_FAIL;
    if (UnMap() != LVERR_OK)
        return error();

#if defined(_WIN32)
    LARGE_INTEGER end;
    end.QuadPart = static_cast<FileOffset>(size);
    const bool resized = SetFilePointerEx(m_hFile, end, nullptr, FILE_BEGIN) && SetEndOfFile(m_hFile);
#elif LVLONG_FILE_SUPPORT == 1
    const bool resized = ftruncate64(m_fd, static_cast<FileOffset>(size)) == 0;
#else
    const bool resized = ftruncate(m_fd, static_cast<FileOffset>(size)) == 0;
#endif
    if (!resized) {
        CRLog::error("LVFileMappedStream::SetSize() -- File resize error");
        Map(); // Keep the original file usable if it can still be mapped.
        return LVERR_FAIL;
    }
    m_size = size;
    if (m_pos > m_size)
        m_pos = m_size;
    return Map();
}

lverror_t LVFileMappedStream::OpenFile(lString32 fname, lvopen_mode_t mode, lvsize_t minSize)
{
    m_mode = mode;
    if ( mode!=LVOM_READ && mode!=LVOM_APPEND )
        return LVERR_FAIL; // not supported
    if ( minSize==(lvsize_t)-1 ) {
        if ( !LVFileExists(fname) )
            return LVERR_FAIL;
        minSize = 0;
    }
    //if ( mode==LVOM_APPEND && minSize<=0 )
    //    return LVERR_FAIL;
    SetName(fname.c_str());
    lString8 fn8 = UnicodeToUtf8( fname );
#if defined(_WIN32)
    //========================================================
    // WIN32 IMPLEMENTATION
    lUInt32 m = 0;
    lUInt32 s = 0;
    lUInt32 c = 0;
    lString16 fn16 = UnicodeToUtf16( fname );
    switch (mode) {
        case LVOM_READWRITE:
            m |= GENERIC_WRITE|GENERIC_READ;
            s |= FILE_SHARE_WRITE|FILE_SHARE_READ;
            c |= OPEN_ALWAYS;
            break;
        case LVOM_READ:
            m |= GENERIC_READ;
            s |= FILE_SHARE_READ;
            c |= OPEN_EXISTING;
            break;
        case LVOM_WRITE:
            m |= GENERIC_WRITE;
            s |= FILE_SHARE_WRITE;
            c |= CREATE_ALWAYS;
            break;
        case LVOM_APPEND:
            m |= GENERIC_WRITE|GENERIC_READ;
            s |= FILE_SHARE_WRITE;
            c |= OPEN_ALWAYS;
            break;
        case LVOM_CLOSED:
        case LVOM_ERROR:
            crFatalError();
            break;
    }
    m_hFile = CreateFileW( fn16.c_str(), m, s, NULL, c, FILE_ATTRIBUTE_NORMAL, NULL);
    if (m_hFile == INVALID_HANDLE_VALUE || !m_hFile) {
        // unicode not implemented?
        lUInt32 err = GetLastError();
        if (err==ERROR_CALL_NOT_IMPLEMENTED)
            m_hFile = CreateFileA( UnicodeToLocal(fname).c_str(), m, s, NULL, c, FILE_ATTRIBUTE_NORMAL, NULL);
        if ( (m_hFile == INVALID_HANDLE_VALUE) || (!m_hFile) ) {
            CRLog::error("Error opening file %s", fn8.c_str() );
            m_hFile = NULL;
            // error
            return error();
        }
    }
    LARGE_INTEGER size;
    if (!GetFileSizeEx(m_hFile, &size) || size.QuadPart < 0 ||
            static_cast<lUInt64>(size.QuadPart) > std::numeric_limits<lvsize_t>::max() ||
            static_cast<lUInt64>(size.QuadPart) > std::numeric_limits<size_t>::max())
        return error();
    m_size = static_cast<lvsize_t>(size.QuadPart);
#else
    //========================================================
    // LINUX IMPLEMENTATION
    m_fd = -1;

    int flags = (mode==LVOM_READ) ? O_RDONLY : O_RDWR | O_CREAT; // | O_SYNC
    m_fd = open( fn8.c_str(), flags, (mode_t)0666);
    if (m_fd == -1) {
        CRLog::error( "Error opening file %s for %s, errno=%d, msg=%s", fn8.c_str(), (mode==LVOM_READ) ? "reading" : "read/write",  (int)errno, strerror(errno) );
        return error();
    }
    struct stat stat;
    if ( fstat( m_fd, &stat ) ) {
        CRLog::error( "Cannot get file size for %s", fn8.c_str() );
        return error();
    }
    if (!S_ISREG(stat.st_mode) || stat.st_size < 0 ||
            static_cast<lUInt64>(stat.st_size) > std::numeric_limits<lvsize_t>::max() ||
            static_cast<lUInt64>(stat.st_size) > std::numeric_limits<size_t>::max())
        return error();
    m_size = static_cast<lvsize_t>(stat.st_size);
#endif
    if (mode == LVOM_APPEND && m_size < minSize)
        return SetSize(minSize);
    return Map();
}

LVFileMappedStream::LVFileMappedStream()
#if defined(_WIN32)
    : m_hFile(NULL), m_hMap(NULL),
      #else
    : m_fd(-1),
      #endif
      m_map(NULL), m_size(0), m_pos(0)
{
    m_mode=LVOM_ERROR;
}

LVFileMappedStream::~LVFileMappedStream()
{
    // reuse error() to close file
    error();
}
