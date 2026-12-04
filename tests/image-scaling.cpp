#include "crengine.h"
#include "lvgraydrawbuf.h"
#include "lvimagedecodercallback.h"
#include "testutil.h"
#include <cstring>
#include <vector>
#if USE_LIBPNG == 1
#include <png.h>
#endif

lString32 pbSkinFileName, openedCacheFile, currentCacheDir;

#if USE_LIBPNG == 1
class PngRowCheck : public LVImageDecoderCallback {
    const std::vector<lUInt32> &_expected;
    int _width;
public:
    int lines = 0;
    bool matches = true;
    bool complete = false;
    bool failed = false;

    PngRowCheck(const std::vector<lUInt32> &expected, int width) : _expected(expected), _width(width) {}
    void OnStartDecode(LVImageSource *source) override
    {
        matches = source->GetWidth() == _width && source->GetHeight() == int(_expected.size()) / _width;
    }
    bool OnLineDecoded(LVImageSource *, int y, lUInt32 *pixels) override
    {
        if (y != lines || size_t(y) >= _expected.size() / _width)
            matches = false;
        else if (std::memcmp(pixels, _expected.data() + y * _width, _width * sizeof(lUInt32)))
            matches = false;
        ++lines;
        return true;
    }
    void OnEndDecode(LVImageSource *, bool errors) override
    {
        failed = errors;
        complete = !errors && matches && size_t(lines) * _width == _expected.size();
    }
};

static int checkPngRows(int interlace)
{
    constexpr int width = 9, height = 7;
    png_byte rgba[height][width * 4];
    png_bytep rows[height];
    std::vector<lUInt32> expected;
    for (int y = 0; y < height; ++y) {
        rows[y] = rgba[y];
        for (int x = 0; x < width; ++x) {
            const png_byte r = x * 27, g = y * 31, b = x * 9 + y * 13, a = x * 17 + y * 12;
            auto *pixel = rgba[y] + x * 4;
            pixel[0] = r;
            pixel[1] = g;
            pixel[2] = b;
            pixel[3] = a;
            expected.push_back((lUInt32(255 - a) << 24) | (lUInt32(r) << 16) | (lUInt32(g) << 8) | b);
        }
    }
    std::vector<png_byte> encoded;
    png_structp writer = png_create_write_struct(PNG_LIBPNG_VER_STRING, nullptr, nullptr, nullptr);
    CHECK(writer);
    png_infop info = png_create_info_struct(writer);
    CHECK(info);
    png_set_write_fn(writer, &encoded, [](png_structp png, png_bytep bytes, png_size_t size) {
        auto &out = *static_cast<std::vector<png_byte> *>(png_get_io_ptr(png));
        out.insert(out.end(), bytes, bytes + size);
    }, nullptr);
    png_set_IHDR(writer, info, width, height, 8, PNG_COLOR_TYPE_RGBA, interlace,
                 PNG_COMPRESSION_TYPE_BASE, PNG_FILTER_TYPE_BASE);
    png_write_info(writer, info);
    png_write_image(writer, rows);
    png_write_end(writer, info);
    png_destroy_write_struct(&writer, &info);

    auto decodePng = [&](size_t size) {
        return LVCreateStreamImageSource(LVCreateMemoryStream(encoded.data(), size, false, LVOM_READ));
    };
    auto image = decodePng(encoded.size());
    PngRowCheck decoded(expected, width);
    CHECK(!image.isNull() && image->Decode(&decoded) && decoded.complete);
    // Drop the IEND chunk to exercise a read failure after allocating image storage.
    auto truncated = decodePng(encoded.size() - 12);
    PngRowCheck failed(expected, width);
    CHECK(!truncated.isNull() && !truncated->Decode(&failed) && failed.failed && !failed.complete);
    return 0;
}
#endif

class TestImage : public LVImageSource {
    int _width, _height;
    std::vector<lUInt32> _pixels;
    bool _offerRaster;
public:
    TestImage(int width, int height, int originalWidth, int originalHeight, bool offerRaster = false)
        : _width(width), _height(height), _pixels(width * height), _offerRaster(offerRaster)
    {
        for (int y = 0; y < height; ++y) {
            const int sy = y * originalHeight / height;
            for (int x = 0; x < width; ++x) {
                const int sx = x * originalWidth / width;
                const lUInt32 rgb = (sx * 3280271 + sy * 1953029) & 0xFFFFFF;
                const lUInt32 alpha[] = {0, 0x77000000, 0xFF000000};
                _pixels[y * width + x] = alpha[(sx + sy) % 3] | rgb;
            }
        }
    }
    ldomNode *GetSourceNode() override { return NULL; }
    LVStream *GetSourceStream() override { return NULL; }
    int GetWidth() const override { return _width; }
    int GetHeight() const override { return _height; }
    void Compact() override {}
    bool Decode(LVImageDecoderCallback *callback) override
    {
        if (!callback)
            return true;
        if (_offerRaster && callback->OnDecodedImage(this, _pixels.data()))
            return true;
        callback->OnStartDecode(this);
        // The scaling callback must support decoders that emit rows out of order.
        for (int y = _height - 1; y >= 0; --y)
            callback->OnLineDecoded(this, y, &_pixels[y * _width]);
        callback->OnEndDecode(this, false);
        return true;
    }
};

int main()
{
#if USE_LIBPNG == 1
    CHECK(checkPngRows(PNG_INTERLACE_NONE) == 0);
    CHECK(checkPngRows(PNG_INTERLACE_ADAM7) == 0);
    puts("Sequential and Adam7 PNG pixels match, and incomplete PNGs report errors");
#endif
    const int sizes[][4] = {{23, 19, 11, 6}, {7, 9, 17, 15}, {1, 1, 15, 9}, {33, 31, 1, 1},
                            {23, 19, 23, 5}, {23, 19, 8, 19}};
    const lvRect clip(2, 1, 15, 13);
    for (const auto &size : sizes) {
        const int sw = size[0], sh = size[1], dw = size[2], dh = size[3];
        LVImageSourceRef source(new TestImage(sw, sh, sw, sh));
        LVImageSourceRef raster(new TestImage(sw, sh, sw, sh, true));
        LVImageSourceRef reference(new TestImage(dw, dh, sw, sh));
        for (int bpp : {2, 3, 4, 8}) {
            for (bool dither : {false, true}) {
                for (bool invert : {false, true}) {
                    LVGrayDrawBuf scaled(20, 16, bpp), cached(20, 16, bpp), expected(20, 16, bpp);
                    for (auto *buffer : {&scaled, &cached, &expected}) {
                        buffer->Clear(0xA8A8A8);
                        buffer->SetClipRect(&clip);
                        buffer->setDitherImages(dither);
                        buffer->setInvertImages(invert);
                    }
                    // Keep one destination pixel visible even when scaling down to 1x1.
                    const int x = dw == 1 ? 4 : -2, y = dh == 1 ? 3 : -1;
                    scaled.Draw(source, x, y, dw, dh, dither);
                    cached.Draw(raster, x, y, dw, dh, dither);
                    expected.Draw(reference, x, y, dw, dh, dither);
                    for (int row = 0; row < scaled.GetHeight(); ++row) {
                        CHECK(std::memcmp(scaled.GetScanLine(row), expected.GetScanLine(row),
                                          scaled.GetRowSize()) == 0);
                        CHECK(std::memcmp(cached.GetScanLine(row), expected.GetScanLine(row),
                                          cached.GetRowSize()) == 0);
                    }
                }
            }
        }
    }
    puts("Decoded scanlines and read-only rasters match the nearest-neighbor reference");
    return 0;
}
