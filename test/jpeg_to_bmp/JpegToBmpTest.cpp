#include <JpegToBmpConverter.h>
#include <Print.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string>
#include <vector>

namespace {
using Bytes = std::vector<uint8_t>;

class Output final : public Print {
 public:
  Bytes bytes;
  size_t write(uint8_t value) override { return write(&value, 1); }
  size_t write(const uint8_t* data, size_t count) override {
    bytes.insert(bytes.end(), data, data + count);
    return count;
  }
};

// A plain gray JPEG in which every block of 8x8 dots has one level.
class JpegWriter {
 public:
  Bytes bytes{0xFF, 0xD8};

  void segment(uint8_t marker, const Bytes& data) {
    const size_t length = data.size() + 2;
    bytes.insert(bytes.end(), {0xFF, marker, static_cast<uint8_t>(length >> 8), static_cast<uint8_t>(length)});
    bytes.insert(bytes.end(), data.begin(), data.end());
  }
  void bits(uint32_t value, int count) {
    while (count-- > 0) {
      pending = static_cast<uint8_t>(pending << 1 | (value >> count & 1));
      if (++pendingBits < 8) continue;
      bytes.push_back(pending);
      if (pending == 0xFF) bytes.push_back(0);
      pending = 0;
      pendingBits = 0;
    }
  }
  void finish() {
    while (pendingBits != 0) bits(1, 1);
    bytes.insert(bytes.end(), {0xFF, 0xD9});
  }

 private:
  uint8_t pending = 0;
  int pendingBits = 0;
};

using Level = std::function<int(int x, int y)>;  // of the block that starts there

Bytes makeJpeg(int width, int height, const Level& level, uint8_t orientation = 0) {
  JpegWriter jpeg;
  if (orientation != 0) {
    jpeg.segment(0xE1, {'E', 'x', 'i', 'f', 0, 0, 'I', 'I', 42, 0, 8, 0, 0,           0, 1, 0,
                        0x12, 1, 3,   0,   1, 0, 0,   0,   orientation, 0, 0, 0, 0, 0, 0, 0});
  }
  Bytes quantizers(65, 1);
  quantizers[0] = 0;
  jpeg.segment(0xDB, quantizers);
  jpeg.segment(0xC0, {8, static_cast<uint8_t>(height >> 8), static_cast<uint8_t>(height),
                      static_cast<uint8_t>(width >> 8), static_cast<uint8_t>(width), 1, 1, 0x11, 0});
  // Twelve sizes of a step in level, four bits each; and "nothing more in this block", in two.
  jpeg.segment(0xC4, {0x00, 0, 0, 0, 12, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11});
  jpeg.segment(0xC4, {0x10, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x00, 0x01});
  jpeg.segment(0xDA, {1, 1, 0x00, 0, 63, 0});
  int before = 0;
  for (int y = 0; y < height; y += 8) {
    for (int x = 0; x < width; x += 8) {
      const int now = (level(x, y) - 128) * 8;
      const int step = now - before;
      before = now;
      int size = 0;
      while (std::abs(step) >> size) ++size;
      jpeg.bits(size, 4);
      jpeg.bits(step >= 0 ? step : step + (1 << size) - 1, size);
      jpeg.bits(0, 2);
    }
  }
  jpeg.finish();
  return jpeg.bytes;
}

int32_t le32(const Bytes& bytes, size_t at) {
  return static_cast<int32_t>(uint32_t{bytes[at]} | uint32_t{bytes[at + 1]} << 8 | uint32_t{bytes[at + 2]} << 16 |
                              uint32_t{bytes[at + 3]} << 24);
}

class JpegToBmpTest : public ::testing::Test {
 protected:
  std::filesystem::path path =
      std::filesystem::temp_directory_path() /
      (std::string("crossdeck-jpeg-") + ::testing::UnitTest::GetInstance()->current_test_info()->name() + ".jpg");
  HalFile file;
  Output output;

  void TearDown() override {
    file.close();
    std::filesystem::remove(path);
  }
  void open(const Bytes& jpeg) {
    {
      std::ofstream stream(path, std::ios::binary);
      ASSERT_TRUE(stream.write(reinterpret_cast<const char*>(jpeg.data()), static_cast<std::streamsize>(jpeg.size())));
    }
    ASSERT_TRUE(file.open(path.string().c_str(), "rb"));
  }
  int width() const { return le32(output.bytes, 18); }
  int height() const { return -le32(output.bytes, 22); }
  // How much of a part is white, in per cent. Only for one bit a dot.
  int white(int x0, int y0, int x1, int y1) const {
    const int stride = (width() + 31) / 32 * 4;
    int count = 0;
    for (int y = y0; y < y1; ++y) {
      for (int x = x0; x < x1; ++x) count += output.bytes[62 + y * stride + x / 8] >> (7 - x % 8) & 1;
    }
    return count * 100 / ((x1 - x0) * (y1 - y0));
  }
};

int leftBlack(int x, int) { return x < 2000 ? 0 : 255; }

TEST_F(JpegToBmpTest, APhotoFromAPhoneIsMadeSmaller) {
  ASSERT_NO_FATAL_FAILURE(open(makeJpeg(4000, 3000, leftBlack)));
  ASSERT_EQ(JpegToBmpConverter::jpegFileToBmpStreamForPlace(file, output, 480, 800, true, true, false), 0);
  EXPECT_GE(width(), 1060);
  EXPECT_EQ(height(), 800);
  EXPECT_EQ(output.bytes.size(), 62u + (width() + 31) / 32 * 4 * height());
  EXPECT_LE(white(0, 0, width() / 2 - 8, height()), 1);
  EXPECT_GE(white(width() / 2 + 8, 0, width(), height()), 99);
}

TEST_F(JpegToBmpTest, AVeryLargeOneToo) {
  ASSERT_NO_FATAL_FAILURE(open(makeJpeg(8000, 6000, [](int, int y) { return y < 3000 ? 255 : 0; })));
  ASSERT_EQ(JpegToBmpConverter::jpegFileToBmpStreamForPlace(file, output, 480, 800, true, false, false), 0);
  EXPECT_EQ(width(), 480);
  EXPECT_EQ(height(), 360);
  EXPECT_GE(white(0, 0, width(), 176), 99);
  EXPECT_LE(white(0, 184, width(), height()), 1);
}

TEST_F(JpegToBmpTest, ItsSizeNeedNotBeEven) {
  ASSERT_NO_FATAL_FAILURE(open(makeJpeg(4001, 3003, leftBlack)));
  ASSERT_EQ(JpegToBmpConverter::jpegFileToBmpStreamForPlace(file, output, 480, 800, true, false, false), 0);
  EXPECT_EQ(width(), 480);
  EXPECT_EQ(height(), 360);
  EXPECT_LE(white(0, 0, 232, height()), 1);
  EXPECT_GE(white(248, 0, width(), height()), 99);
}

TEST_F(JpegToBmpTest, ItsLevelsStay) {
  ASSERT_NO_FATAL_FAILURE(open(makeJpeg(4000, 3000, [](int, int) { return 128; })));
  ASSERT_EQ(JpegToBmpConverter::jpegFileToBmpStreamForPlace(file, output, 480, 800, true, false, false), 0);
  EXPECT_NEAR(white(0, 0, width(), height()), 50, 12);
}

// Turned by a quarter, a wide photo fits a tall place as a tall one does.
TEST_F(JpegToBmpTest, TheSideThatIsUpIsTold) {
  const int turns[] = {0, 0, 0, 2, 2, 1, 1, 3, 3};
  for (uint8_t orientation = 1; orientation <= 8; ++orientation) {
    output.bytes.clear();
    file.close();
    ASSERT_NO_FATAL_FAILURE(open(makeJpeg(800, 480, leftBlack, orientation)));
    ASSERT_EQ(JpegToBmpConverter::jpegFileToBmpStreamForPlace(file, output, 480, 800, true, false, false),
              turns[orientation])
        << int{orientation};
    EXPECT_EQ(width(), turns[orientation] % 2 ? 800 : 480) << int{orientation};
    EXPECT_EQ(height(), turns[orientation] % 2 ? 480 : 288) << int{orientation};
  }
}

TEST_F(JpegToBmpTest, SomethingElseIsRefused) {
  ASSERT_NO_FATAL_FAILURE(open(Bytes(2000, 'x')));
  EXPECT_EQ(JpegToBmpConverter::jpegFileToBmpStreamForPlace(file, output, 480, 800, true, false, false), -1);
}
}  // namespace
