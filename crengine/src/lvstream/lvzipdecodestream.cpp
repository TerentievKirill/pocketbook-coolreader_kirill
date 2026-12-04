/***************************************************************************
 *   CoolReader engine                                                     *
 *   Copyright (C) 2007-2012,2014,2015 Vadim Lopatin <coolreader.org@gmail.com>
 *   Copyright (C) 2018,2020 poire-z <poire-z@users.noreply.github.com>    *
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

#include "lvzipdecodestream.h"

#if (USE_ZLIB==1)

#include "lvstreamfragment.h"
#include "ziphdr.h"
#include "crlog.h"

//#define ARC_INBUF_SIZE  4096
//#define ARC_OUTBUF_SIZE 16384
#define ARC_INBUF_SIZE  5000
#define ARC_OUTBUF_SIZE 10000


LVZipDecodeStream::LVZipDecodeStream(LVStreamRef stream, lvsize_t packsize, lvsize_t unpacksize, lUInt32 crc)
    : m_stream(stream), m_packsize(packsize), m_unpacksize(unpacksize),
      m_inbytesleft(0), m_outbytesleft(0), m_zInitialized(false), m_decodedpos(0),
      m_inbuf(NULL), m_outbuf(NULL), m_originalCRC(crc), m_decodedCRC(0)
{
    m_inbuf = new lUInt8[ARC_INBUF_SIZE];
    m_outbuf = new lUInt8[ARC_OUTBUF_SIZE];
    rewind();
}

LVZipDecodeStream::~LVZipDecodeStream()
{
    zUninit();
    if (m_inbuf)
        delete[] m_inbuf;
    if (m_outbuf)
        delete[] m_outbuf;
}

void LVZipDecodeStream::zUninit()
{
    if (!m_zInitialized)
        return;
    inflateEnd(&m_zstream);
    m_zInitialized = false;
}

int LVZipDecodeStream::fillInBuf()
{
    if (m_zstream.avail_in < ARC_INBUF_SIZE / 4 && m_inbytesleft > 0)
    {
        int inpos = (int)(m_zstream.next_in ? (m_zstream.next_in - m_inbuf) : 0);
        if ( inpos > ARC_INBUF_SIZE/2 )
        {
            // move rest of data to beginning of buffer
            for ( int i=0; i<(int)m_zstream.avail_in; i++)
                m_inbuf[i] = m_inbuf[ i+inpos ];
            m_zstream.next_in = m_inbuf;
            inpos = 0;
        }
        int tailpos = inpos + m_zstream.avail_in;
        lvsize_t bytes_to_read = ARC_INBUF_SIZE - tailpos;
        if ( bytes_to_read > (lvsize_t)m_inbytesleft )
            bytes_to_read = (lvsize_t)m_inbytesleft;
        if (bytes_to_read > 0)
        {
            lvsize_t bytesRead = 0;
            if (m_stream->Read(m_inbuf + tailpos, bytes_to_read, &bytesRead) != LVERR_OK || !bytesRead)
                return -1;
            m_zstream.avail_in += static_cast<uInt>(bytesRead);
            m_inbytesleft -= bytesRead;
        }
    }
    return m_zstream.avail_in;
}

bool LVZipDecodeStream::rewind()
{
    zUninit();
    if (m_stream->Seek(0, LVSEEK_SET, nullptr) != LVERR_OK)
        return false;

    m_decodeFailed = false;
    memset( &m_zstream, 0, sizeof(m_zstream) );
    // inbuf
    m_inbytesleft = m_packsize;
    m_zstream.next_in = m_inbuf;
    m_zstream.avail_in = 0;
    // outbuf
    m_zstream.next_out = m_outbuf;
    m_zstream.avail_out = ARC_OUTBUF_SIZE;
    m_decodedpos = 0;
    m_outbytesleft = m_unpacksize;
    // Z
    if ( inflateInit2( &m_zstream, -15 ) != Z_OK )
    {
        return false;
    }
    m_zInitialized = true;
    return true;
}

int LVZipDecodeStream::decodeNext()
{
    if (!m_zInitialized || m_decodeFailed)
        return -1;
    if (!m_outbytesleft)
        return 0;
    int avail = getAvailBytes();
    if (avail > 0)
        return avail;

    // All buffered bytes have been read. Discard them only when we need room,
    // so short backward seeks can still reuse the current output block.
    if (m_decodedpos > ARC_OUTBUF_SIZE / 2 || m_zstream.avail_out < ARC_OUTBUF_SIZE / 4) {
        m_zstream.next_out = m_outbuf;
        m_zstream.avail_out = ARC_OUTBUF_SIZE;
        m_decodedpos = 0;
    }
    while (fillInBuf() >= 0) {
        const uInt before = m_zstream.avail_in;
        const int status = inflate(&m_zstream, m_inbytesleft ? Z_NO_FLUSH : Z_FINISH);
        if (status != Z_OK && status != Z_STREAM_END && status != Z_BUF_ERROR)
            break;
        avail = getAvailBytes();
        if (static_cast<lvsize_t>(avail) > m_outbytesleft)
            break;
        if (avail > 0)
            return avail;
        // An empty DEFLATE block can consume input without producing output.
        if (status == Z_STREAM_END || m_zstream.avail_in == before)
            break;
    }
    m_decodeFailed = true;
    return -1;
}

bool LVZipDecodeStream::skip(lvsize_t bytesToSkip)
{
    while (bytesToSkip) {
        const int avail = decodeNext();
        if (avail <= 0)
            return false;
        const int consumed = static_cast<lvsize_t>(avail) > bytesToSkip ? static_cast<int>(bytesToSkip) : avail;
        m_decodedpos += consumed;
        m_outbytesleft -= consumed;
        bytesToSkip -= consumed;
    }
    return true;
}

lverror_t LVZipDecodeStream::getcrc32(lUInt32 &dst)
{
    dst = m_originalCRC ? m_originalCRC : m_decodedCRC;
    if (dst || !m_unpacksize)
        return LVERR_OK;

    // The local header may leave the CRC in the ZIP data descriptor.
    const lvpos_t current = GetPos();
    if (Seek(0, LVSEEK_SET, nullptr) != LVERR_OK)
        return LVERR_FAIL;
    lUInt8 buffer[4096];
    lUInt32 crc = 0;
    bool complete = true;
    while (!Eof()) {
        lvsize_t count = 0;
        if (Read(buffer, sizeof(buffer), &count) != LVERR_OK || !count) {
            complete = false;
            break;
        }
        crc = lStr_crc32(crc, buffer, count);
    }
    if (!rewind() || !skip(current) || !complete)
        return LVERR_FAIL;
    dst = m_decodedCRC = crc;
    return LVERR_OK;
}

lverror_t LVZipDecodeStream::Seek(lvoffset_t offset, lvseek_origin_t origin, lvpos_t *newPos)
{
    const lvpos_t current = GetPos();
    lvpos_t position;
    if (!LVSeekWithin(current, m_unpacksize, offset, origin, position))
        return LVERR_FAIL;
    if (position < current) {
        const lvpos_t distance = current - position;
        if (!m_decodeFailed && distance <= static_cast<lvpos_t>(m_decodedpos)) {
            m_decodedpos -= static_cast<int>(distance);
            m_outbytesleft += distance;
        } else if (!rewind() || !skip(position)) {
            return LVERR_FAIL;
        }
    } else if (!skip(position - current)) {
        return LVERR_FAIL;
    }
    if (newPos)
        *newPos = position;
    return LVERR_OK;
}

lverror_t LVZipDecodeStream::Read(void *buf, lvsize_t count, lvsize_t *bytesRead)
{
    auto *output = static_cast<lUInt8 *>(buf);
    lvsize_t total = 0;
    while (total < count) {
        const int avail = decodeNext();
        if (avail <= 0) {
            if (bytesRead)
                *bytesRead = total;
            return avail < 0 ? LVERR_FAIL : LVERR_OK;
        }
        const int copied = static_cast<lvsize_t>(avail) > count - total ? static_cast<int>(count - total) : avail;
        memcpy(output + total, m_outbuf + m_decodedpos, copied);
        m_decodedpos += copied;
        m_outbytesleft -= copied;
        total += copied;
    }
    if (bytesRead)
        *bytesRead = total;
    return LVERR_OK;
}

LVStream *LVZipDecodeStream::Create(LVStreamRef stream, lvpos_t pos, lString32 name, lvsize_t srcPackSize, lvsize_t srcUnpSize)
{
    ZipLocalFileHdr hdr;
    unsigned hdr_size = 0x1E; //sizeof(hdr);
    if ( stream->Seek( pos, LVSEEK_SET, NULL )!=LVERR_OK )
        return NULL;
    lvsize_t ReadSize = 0;
    if ( stream->Read( &hdr, hdr_size, &ReadSize)!=LVERR_OK || ReadSize!=hdr_size )
        return NULL;
    hdr.byteOrderConv();

    lvsize_t packSize = (lvsize_t)hdr.getPackSize();
    lvsize_t unpSize = (lvsize_t)hdr.getUnpSize();

#if LVLONG_FILE_SUPPORT == 1
    // ZIP64: read extra data and use related fields
    int extraPosUnpSize = -1;
    int extraPosPackSize = -1;
    int extraLastPos = 0;
    Zip64ExtInfo* zip64ExtInfo = NULL;
    if (0xFFFFFFFF == hdr.getUnpSize()) {
        extraPosUnpSize = extraLastPos;
        extraLastPos += 8;
    }
    if (0xFFFFFFFF == hdr.getPackSize()) {
        extraPosPackSize = extraLastPos;
        extraLastPos += 8;
    }
    bool zip64 = extraLastPos > 0;
    if ( stream->Seek(hdr.getNameLen(), LVSEEK_CUR, NULL) != LVERR_OK) {
        return NULL;
    }
    // read extra data
    const lvsize_t max_EXTRA = 128;
    if (hdr.getAddLen() > max_EXTRA) {
        CRLog::error("ZIP entry extra length is too big: %d", (int)hdr.getAddLen());
        return NULL;
    }
    lvsize_t extraSizeToRead = (hdr.getAddLen() < max_EXTRA) ? hdr.getAddLen() : max_EXTRA;
    lUInt8 extra[max_EXTRA];
    lverror_t err = stream->Read(extra, extraSizeToRead, &ReadSize);
    if (err != LVERR_OK || ReadSize != extraSizeToRead) {
        CRLog::error("error while reading zip header extra data");
        return NULL;
    }
    // Find Zip64 extension if required
    lvsize_t offs = 0;
    Zip64ExtInfo* ext;
    if (zip64) {
        while (offs + 4 < extraSizeToRead) {
            ext = (Zip64ExtInfo*)&extra[offs];
            ext->byteOrderConv();
            if ( 0x0001 == ext->Tag ) {
                zip64ExtInfo = ext;
                break;
            } else {
                offs += 4 + ext->Size;
            }
        }
    }
    if (zip64ExtInfo != NULL) {
        if (extraPosUnpSize >= 0)
            unpSize = zip64ExtInfo->getField64(extraPosUnpSize);
        if (extraPosPackSize >= 0)
            packSize = zip64ExtInfo->getField64(extraPosPackSize);
    }
#endif
    const lvsize_t fileSize = stream->GetSize();
    const lvsize_t headerSize = 0x1e + hdr.getNameLen() + hdr.getAddLen();
    if (pos > fileSize || headerSize > fileSize - pos)
        return NULL;
    pos += headerSize;
#if LVLONG_FILE_SUPPORT != 1
    if ( stream->Seek( pos, LVSEEK_SET, NULL )!=LVERR_OK )
        return NULL;
#endif

    // When local header does not carry these sizes, use the ones
    // that come from zip central directory
    if ( packSize==0 ) packSize = srcPackSize;
    if ( unpSize==0 ) unpSize = srcUnpSize;

    if (packSize > fileSize - pos)
        return NULL;
    if (hdr.getMethod() == 0) {
        // store method, copy as is
        if ( packSize != unpSize )
            return NULL;
        LVStreamFragment * fragment = new LVStreamFragment( stream, pos, packSize);
        fragment->SetName( name.c_str() );
        return fragment;
    } else if (hdr.getMethod() == 8) {
        // deflate
        LVStreamRef srcStream( new LVStreamFragment( stream, pos, packSize) );
        LVZipDecodeStream * res = new LVZipDecodeStream( srcStream,
                                                         packSize, unpSize, hdr.getCRC() );
        res->SetName( name.c_str() );
        return res;
    } else {
        CRLog::error("Unimplemented compression method: 0x%02X", hdr.getMethod());
        return NULL;
    }
}

#endif  // (USE_ZLIB==1)
