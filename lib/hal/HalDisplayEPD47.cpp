#include <HalDisplay.h>

#if defined(BOARD_LILYGO_EPD47_S3)

#include <Board.h>
#include <Logging.h>
#include <epd_driver.h>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

#include <cassert>
#include <cstring>

// Lower-level functions of LilyGo-EPD47. Its ed047tc1.h also defines pin macros such as D0, so it is not included.
extern "C" {
void epd_base_init(uint32_t epd_row_width);
void epd_start_frame();
void epd_end_frame();
void epd_output_row(uint32_t output_time_dus);
uint8_t* epd_get_current_buffer();
void calc_epd_input_4bpp(uint32_t* line_data, uint8_t* epd_input, uint8_t k, uint8_t* conversion_lut);
}

HalDisplay display;

namespace {
constexpr uint32_t kMiddleRefreshThreshold = 8;
constexpr uint32_t kQualityRefreshThreshold = 18;
constexpr size_t kPackedBufferSize =
    static_cast<size_t>(HalDisplay::DISPLAY_WIDTH) * HalDisplay::DISPLAY_HEIGHT / 2;

uint8_t* allocatePsramBuffer(const size_t size) {
  auto* buffer = static_cast<uint8_t*>(heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (!buffer) {
    buffer = static_cast<uint8_t*>(malloc(size));
  }
  return buffer;
}

Rect_t fullScreenRect() {
  return Rect_t{.x = 0,
                .y = 0,
                .width = static_cast<int32_t>(HalDisplay::DISPLAY_WIDTH),
                .height = static_cast<int32_t>(HalDisplay::DISPLAY_HEIGHT)};
}

/**
 * Draws a full-screen 4-bit image without allocating memory.
 *
 * epd_draw_grayscale_image() creates two tasks with 8 KB stacks for each of its 15 frames and does not check whether
 * that worked. When memory is short, for example during a TLS connection, it waits forever for a task that does not
 * exist, while the render lock is held. That locks the whole reader. This sends the same signals to the screen from
 * two permanent tasks with static memory.
 */
class ImageDrawer {
 public:
  void begin() {
    lut = static_cast<uint8_t*>(heap_caps_malloc(kLutSize, MALLOC_CAP_8BIT));
    assert(lut != nullptr);
    rows = xQueueCreateStatic(kQueuedRows, kRowBytes, rowStorage, &rowQueue);
    finished = xSemaphoreCreateCountingStatic(2, 0, &finishedSemaphore);
    reader = xTaskCreateStaticPinnedToCore(&readerMain, "EpdRead", kStackBytes, this, kPriority, readerStack,
                                           &readerTask, 0);
    writer = xTaskCreateStaticPinnedToCore(&writerMain, "EpdWrite", kStackBytes, this, kPriority, writerStack,
                                           &writerTask, 1);
  }

  void draw(const uint8_t* packedImage) {
    image = packedImage;
    vTaskDelay(pdMS_TO_TICKS(kClearPauseMs));
    for (frame = 0; frame < kFrames; frame++) {
      xTaskNotifyGive(reader);
      xTaskNotifyGive(writer);
      xSemaphoreTake(finished, portMAX_DELAY);
      xSemaphoreTake(finished, portMAX_DELAY);
      vTaskDelay(pdMS_TO_TICKS(kFramePauseMs));
    }
  }

 private:
  static constexpr size_t kLutSize = 1 << 16;
  static constexpr size_t kRowBytes = HalDisplay::DISPLAY_WIDTH / 2;
  static constexpr UBaseType_t kQueuedRows = 32;
  static constexpr uint32_t kStackBytes = 6144;
  static constexpr UBaseType_t kPriority = 10;
  static constexpr int kFrames = 15;
  // The pixels keep their charge between two frames, so this pause also darkens the image. A shorter one makes page turns
  // faster and the letters, above all their gray edges, lighter. The LilyGo driver waits about 10 ms.
  static constexpr uint32_t kFramePauseMs = 5;
  // Lets the white of the clearing settle. The same pause as in the LilyGo driver.
  static constexpr uint32_t kClearPauseMs = 10;
  // How long each frame drives the pixels, in 0.1 us. Same values as the LilyGo driver.
  static constexpr uint16_t kFrameTimes[kFrames] = {30, 30, 20, 20, 30, 30, 30, 40, 40, 50, 50, 50, 100, 200, 300};

  static void readerMain(void* self) { static_cast<ImageDrawer*>(self)->readRows(); }
  static void writerMain(void* self) { static_cast<ImageDrawer*>(self)->writeRows(); }

  // Each entry maps four 4-bit pixels to the 2-bit drive signals of one frame. A pixel is driven dark until the frame
  // that matches its gray level.
  void updateLut() {
    if (frame == 0) memset(lut, 0x55, kLutSize);
    const size_t level = 15 - frame;
    for (int pixel = 0; pixel < 4; pixel++) {
      const size_t run = size_t{1} << (4 * pixel);
      const auto keep = static_cast<uint8_t>(~(0x03 << (2 * pixel)));
      for (size_t start = level * run; start < kLutSize; start += run * 16) {
        for (size_t i = 0; i < run; i++) lut[start + i] &= keep;
      }
    }
  }

  // The image is in PSRAM, which is slow, so the rows are fetched on the other core.
  void readRows() {
    while (true) {
      ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
      updateLut();
      for (size_t y = 0; y < HalDisplay::DISPLAY_HEIGHT; y++) {
        xQueueSendToBack(rows, image + y * kRowBytes, portMAX_DELAY);
      }
      xSemaphoreGive(finished);
    }
  }

  void writeRows() {
    alignas(4) uint8_t row[kRowBytes];
    while (true) {
      ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
      const uint16_t time = kFrameTimes[frame];
      epd_start_frame();
      for (size_t y = 0; y < HalDisplay::DISPLAY_HEIGHT; y++) {
        // Wait for a row before touching the lookup table: the reader updates it before it sends the first one.
        xQueueReceive(rows, row, portMAX_DELAY);
        calc_epd_input_4bpp(reinterpret_cast<uint32_t*>(row), epd_get_current_buffer(), frame, lut);
        epd_output_row(time);
      }
      // Each call shows the row sent by the one before, so the last row needs one more.
      epd_output_row(time);
      epd_end_frame();
      xSemaphoreGive(finished);
    }
  }

  const uint8_t* image = nullptr;
  volatile int frame = 0;
  uint8_t* lut = nullptr;
  QueueHandle_t rows = nullptr;
  SemaphoreHandle_t finished = nullptr;
  TaskHandle_t reader = nullptr;
  TaskHandle_t writer = nullptr;

  StaticQueue_t rowQueue;
  uint8_t rowStorage[kQueuedRows * kRowBytes];
  StaticSemaphore_t finishedSemaphore;
  StaticTask_t readerTask;
  StaticTask_t writerTask;
  StackType_t readerStack[kStackBytes];
  StackType_t writerStack[kStackBytes];
};

ImageDrawer imageDrawer;

void clearForMode(const HalDisplay::RefreshMode mode) {
  switch (mode) {
    case HalDisplay::FULL_REFRESH:
      epd_clear();
      break;
    case HalDisplay::HALF_REFRESH:
      epd_clear_area_cycles(fullScreenRect(), 2, 45);
      break;
    case HalDisplay::BALANCED_REFRESH:
      epd_clear_area_cycles(fullScreenRect(), 1, 40);
      break;
    case HalDisplay::FAST_REFRESH:
    default:
      epd_clear_area_cycles(fullScreenRect(), 1, 30);
      break;
  }
}

uint8_t grayscaleNibble(const uint8_t baseByte, const uint8_t lsbByte, const uint8_t msbByte, const uint8_t mask) {
  if (baseByte & mask) {
    return 0x0F;
  }
  const bool lsb = (lsbByte & mask) != 0;
  const bool msb = (msbByte & mask) != 0;
  if (msb && !lsb) {
    return 0x0A;
  }
  if (lsb || msb) {
    return 0x05;
  }
  return 0x00;
}
}  // namespace

HalDisplay::HalDisplay() = default;

HalDisplay::~HalDisplay() {
  free(epdFrameBuffer);
  free(shownBuffer);
  free(frameBuffer);
  free(grayscaleLsbBuffer);
  free(grayscaleMsbBuffer);
  free(grayscaleBaseBuffer);
}

uint8_t* HalDisplay::allocatePlane() {
  return allocatePsramBuffer(BUFFER_SIZE);
}

void HalDisplay::begin() {
  if (!frameBuffer) {
    frameBuffer = allocatePlane();
  }
  if (!epdFrameBuffer) {
    epdFrameBuffer = allocatePsramBuffer(kPackedBufferSize);
  }
  if (!shownBuffer) {
    shownBuffer = allocatePlane();
  }
  if (!frameBuffer || !epdFrameBuffer) {
    LOG_ERR("DSP", "Failed to allocate EPD47 framebuffers");
    return;
  }

  // Not epd_init(): it also reserves a queue and a table for the drawing functions that ImageDrawer replaces.
  epd_base_init(DISPLAY_WIDTH);
  imageDrawer.begin();
  clearScreen(0xFF);
  displayReady = true;
  forceFullRefresh = true;
  forcedRefreshPending = false;
  pendingDisplayEffect = EFFECT_NONE;
  refreshCycleCount = 0;
  grayscaleBaseCaptured = false;
  LOG_INF("DSP", "EPD47 display initialized: %ux%u visible, %ux%u scan", VISIBLE_WIDTH, VISIBLE_HEIGHT,
          DISPLAY_WIDTH, DISPLAY_HEIGHT);
}

void HalDisplay::clearScreen(const uint8_t color) const {
  if (frameBuffer) {
    memset(frameBuffer, color, BUFFER_SIZE);
  }
}

void HalDisplay::drawImage(const uint8_t* imageData, const uint16_t x, const uint16_t y, const uint16_t w,
                           const uint16_t h, const bool fromProgmem) const {
  if (!frameBuffer || !imageData || x >= DISPLAY_WIDTH || y >= DISPLAY_HEIGHT) {
    return;
  }
  const uint16_t imageWidthBytes = w / 8;
  const uint16_t destByteX = x / 8;
  for (uint16_t row = 0; row < h; ++row) {
    const uint16_t destY = y + row;
    if (destY >= DISPLAY_HEIGHT) {
      break;
    }
    const uint32_t destOffset = static_cast<uint32_t>(destY) * DISPLAY_WIDTH_BYTES + destByteX;
    const uint32_t srcOffset = static_cast<uint32_t>(row) * imageWidthBytes;
    for (uint16_t col = 0; col < imageWidthBytes && destByteX + col < DISPLAY_WIDTH_BYTES; ++col) {
      frameBuffer[destOffset + col] =
          fromProgmem ? pgm_read_byte(&imageData[srcOffset + col]) : imageData[srcOffset + col];
    }
  }
}

void HalDisplay::drawImageTransparent(const uint8_t* imageData, const uint16_t x, const uint16_t y, const uint16_t w,
                                      const uint16_t h, const bool fromProgmem) const {
  if (!frameBuffer || !imageData || x >= DISPLAY_WIDTH || y >= DISPLAY_HEIGHT) {
    return;
  }
  const uint16_t imageWidthBytes = w / 8;
  const uint16_t destByteX = x / 8;
  for (uint16_t row = 0; row < h; ++row) {
    const uint16_t destY = y + row;
    if (destY >= DISPLAY_HEIGHT) {
      break;
    }
    const uint32_t destOffset = static_cast<uint32_t>(destY) * DISPLAY_WIDTH_BYTES + destByteX;
    const uint32_t srcOffset = static_cast<uint32_t>(row) * imageWidthBytes;
    for (uint16_t col = 0; col < imageWidthBytes && destByteX + col < DISPLAY_WIDTH_BYTES; ++col) {
      const uint8_t source =
          fromProgmem ? pgm_read_byte(&imageData[srcOffset + col]) : imageData[srcOffset + col];
      frameBuffer[destOffset + col] &= source;
    }
  }
}

// Expands 1-bit pixels, 1 = white, to the 4-bit image that is sent to the panel. getByte returns a byte of the 1-bit
// image.
template <typename GetByte>
void HalDisplay::packForPanel(const GetByte& getByte) {
  size_t packedIndex = 0;
  for (uint32_t i = 0; i < BUFFER_SIZE; ++i) {
    const uint8_t source = getByte(i);
    for (uint8_t bit = 0; bit < 8; bit += 2) {
      const uint8_t left = (source & (0x80 >> bit)) ? 0x0F : 0x00;
      const uint8_t right = (source & (0x40 >> bit)) ? 0x0F : 0x00;
      const uint8_t packed = static_cast<uint8_t>(left | (right << 4));
      epdFrameBuffer[flipOutput ? kPackedBufferSize - 1 - packedIndex : packedIndex] =
          flipOutput ? static_cast<uint8_t>((packed >> 4) | (packed << 4)) : packed;
      packedIndex++;
    }
  }
}

void HalDisplay::displayBuffer(RefreshMode mode, bool turnOffScreen) {
  (void)turnOffScreen;
  if (!displayReady || !frameBuffer || !epdFrameBuffer) {
    return;
  }

  if (forcedRefreshPending && (mode == FAST_REFRESH || mode == BALANCED_REFRESH)) {
    mode = forcedRefreshMode;
  }
  if (forceFullRefresh && mode != FULL_REFRESH) {
    mode = FULL_REFRESH;
  }
  if (mode == FAST_REFRESH) {
    if (refreshCycleCount >= kQualityRefreshThreshold) {
      mode = FULL_REFRESH;
      refreshCycleCount = 0;
    } else if (refreshCycleCount >= kMiddleRefreshThreshold &&
               refreshCycleCount % kMiddleRefreshThreshold == 0) {
      mode = BALANCED_REFRESH;
    }
  }

  // The LilyGo 1-bit output path does not use DrawMode_t and produces a
  // different scan ordering from the supported 4-bit path. Expand the logical
  // 1=white, 0=black framebuffer to pure 4-bit white/black pixels instead.
  packForPanel([this](const uint32_t i) { return frameBuffer[i]; });
  if (shownBuffer) {
    memcpy(shownBuffer, frameBuffer, BUFFER_SIZE);
    shownBufferValid = true;
  }

  epd_poweron();
  clearForMode(mode);
  imageDrawer.draw(epdFrameBuffer);
  epd_poweroff_all();

  refreshCycleCount = mode == FAST_REFRESH ? refreshCycleCount + 1 : 0;
  forcedRefreshPending = false;
  forceFullRefresh = false;
  pendingDisplayEffect = EFFECT_NONE;
}

void HalDisplay::displayChanges() {
  if (!displayReady || !frameBuffer || !epdFrameBuffer) {
    return;
  }
  if (!shownBufferValid || forceFullRefresh || forcedRefreshPending) {
    displayBuffer(FAST_REFRESH);
    return;
  }

  uint32_t firstByte = DISPLAY_WIDTH_BYTES;
  uint32_t lastByte = 0;
  uint32_t firstRow = DISPLAY_HEIGHT;
  uint32_t lastRow = 0;
  bool erases = false;
  for (uint32_t row = 0; row < DISPLAY_HEIGHT; ++row) {
    for (uint32_t byte = 0; byte < DISPLAY_WIDTH_BYTES; ++byte) {
      const uint32_t i = row * DISPLAY_WIDTH_BYTES + byte;
      const uint8_t changed = frameBuffer[i] ^ shownBuffer[i];
      if (changed == 0) continue;
      if (byte < firstByte) firstByte = byte;
      if (byte > lastByte) lastByte = byte;
      if (row < firstRow) firstRow = row;
      lastRow = row;
      erases = erases || (changed & frameBuffer[i]) != 0;
    }
  }
  if (firstRow == DISPLAY_HEIGHT) {
    return;
  }
  // epd_clear_area_cycles() swaps the two halves of every 16 pixels, so an area that starts or ends between them clears
  // the wrong 8 pixels. Widen the area to whole groups of 16.
  firstByte &= ~1u;
  lastByte |= 1u;

  // White pixels of the image are not driven, so whatever is left white here stays as it is on the screen.
  epd_poweron();
  if (erases) {
    packForPanel([&](const uint32_t i) -> uint8_t {
      const uint32_t row = i / DISPLAY_WIDTH_BYTES;
      const uint32_t byte = i % DISPLAY_WIDTH_BYTES;
      const bool inside = row >= firstRow && row <= lastRow && byte >= firstByte && byte <= lastByte;
      return inside ? frameBuffer[i] : 0xFF;
    });
    Rect_t area{.x = static_cast<int32_t>(firstByte * 8),
                .y = static_cast<int32_t>(firstRow),
                .width = static_cast<int32_t>((lastByte - firstByte + 1) * 8),
                .height = static_cast<int32_t>(lastRow - firstRow + 1)};
    if (flipOutput) {
      area.x = DISPLAY_WIDTH - area.x - area.width;
      area.y = DISPLAY_HEIGHT - area.y - area.height;
    }
    epd_clear_area_cycles(area, 1, 30);
  } else {
    // Only new black pixels: nothing has to be cleared, so nothing flashes.
    packForPanel(
        [this](const uint32_t i) -> uint8_t { return frameBuffer[i] | static_cast<uint8_t>(~shownBuffer[i]); });
  }
  imageDrawer.draw(epdFrameBuffer);
  epd_poweroff_all();
  memcpy(shownBuffer, frameBuffer, BUFFER_SIZE);
  pendingDisplayEffect = EFFECT_NONE;
}

void HalDisplay::refreshDisplay(const RefreshMode mode, const bool turnOffScreen) { displayBuffer(mode, turnOffScreen); }

void HalDisplay::setFlipOutput(const bool enabled) {
  if (flipOutput == enabled) {
    return;
  }
  flipOutput = enabled;
  forceFullRefresh = true;
}

void HalDisplay::requestNextRefresh(const RefreshMode mode) {
  forcedRefreshMode = mode;
  forcedRefreshPending = true;
}

void HalDisplay::requestNextDisplayEffect(const DisplayEffect effect) { pendingDisplayEffect = effect; }

void HalDisplay::suppressInitialFullRefresh() { forceFullRefresh = false; }

// HalGPIO::startDeepSleep() releases the pins. It has to reach the touch controller over I2C before that.
void HalDisplay::deepSleep() { epd_poweroff_all(); }

uint8_t* HalDisplay::getFrameBuffer() const { return frameBuffer; }

bool HalDisplay::prepareGrayscalePlanes(uint8_t** lsbPlane, uint8_t** msbPlane) {
  if (!grayscaleLsbBuffer) {
    grayscaleLsbBuffer = allocatePlane();
  }
  if (!grayscaleMsbBuffer) {
    grayscaleMsbBuffer = allocatePlane();
  }
  if (!grayscaleLsbBuffer || !grayscaleMsbBuffer) {
    return false;
  }
  memset(grayscaleLsbBuffer, 0, BUFFER_SIZE);
  memset(grayscaleMsbBuffer, 0, BUFFER_SIZE);
  *lsbPlane = grayscaleLsbBuffer;
  *msbPlane = grayscaleMsbBuffer;
  return true;
}

void HalDisplay::copyGrayscaleBuffers(const uint8_t* lsbBuffer, const uint8_t* msbBuffer) {
  copyGrayscaleLsbBuffers(lsbBuffer);
  copyGrayscaleMsbBuffers(msbBuffer);
}

void HalDisplay::copyGrayscaleLsbBuffers(const uint8_t* lsbBuffer) {
  if (!lsbBuffer) {
    return;
  }
  if (!grayscaleLsbBuffer) {
    grayscaleLsbBuffer = allocatePlane();
  }
  if (grayscaleLsbBuffer) {
    memcpy(grayscaleLsbBuffer, lsbBuffer, BUFFER_SIZE);
  }
}

void HalDisplay::copyGrayscaleMsbBuffers(const uint8_t* msbBuffer) {
  if (!msbBuffer) {
    return;
  }
  if (!grayscaleMsbBuffer) {
    grayscaleMsbBuffer = allocatePlane();
  }
  if (grayscaleMsbBuffer) {
    memcpy(grayscaleMsbBuffer, msbBuffer, BUFFER_SIZE);
  }
}

bool HalDisplay::captureGrayscaleBaseBuffer(const uint8_t* bwBuffer) {
  if (!bwBuffer) {
    return false;
  }
  if (!grayscaleBaseBuffer) {
    grayscaleBaseBuffer = allocatePlane();
  }
  if (!grayscaleBaseBuffer) {
    grayscaleBaseCaptured = false;
    return false;
  }
  memcpy(grayscaleBaseBuffer, bwBuffer, BUFFER_SIZE);
  grayscaleBaseCaptured = true;
  return true;
}

void HalDisplay::cleanupGrayscaleBuffers(const uint8_t* bwBuffer) {
  if (frameBuffer && bwBuffer && frameBuffer != bwBuffer) {
    memcpy(frameBuffer, bwBuffer, BUFFER_SIZE);
  }
  grayscaleBaseCaptured = false;
}

void HalDisplay::displayGrayBuffer(RefreshMode mode) {
  if (!displayReady || !grayscaleLsbBuffer || !grayscaleMsbBuffer) {
    return;
  }
  if (!grayscaleBaseCaptured && !captureGrayscaleBaseBuffer(frameBuffer)) {
    return;
  }

  if (!epdFrameBuffer) {
    return;
  }

  size_t packedIndex = 0;
  for (uint32_t byteIndex = 0; byteIndex < BUFFER_SIZE; ++byteIndex) {
    const uint8_t base = grayscaleBaseBuffer[byteIndex];
    const uint8_t lsb = grayscaleLsbBuffer[byteIndex];
    const uint8_t msb = grayscaleMsbBuffer[byteIndex];
    for (uint8_t bit = 0; bit < 8; bit += 2) {
      const uint8_t left = grayscaleNibble(base, lsb, msb, static_cast<uint8_t>(0x80 >> bit));
      const uint8_t right = grayscaleNibble(base, lsb, msb, static_cast<uint8_t>(0x40 >> bit));
      // LilyGo-EPD47 stores even X in the low nibble and odd X in the high nibble.
      const uint8_t packed = static_cast<uint8_t>(left | (right << 4));
      epdFrameBuffer[flipOutput ? kPackedBufferSize - 1 - packedIndex : packedIndex] =
          flipOutput ? static_cast<uint8_t>((packed >> 4) | (packed << 4)) : packed;
      packedIndex++;
    }
  }

  if (forcedRefreshPending && (mode == FAST_REFRESH || mode == BALANCED_REFRESH)) {
    mode = forcedRefreshMode;
  }
  if (forceFullRefresh && mode != FULL_REFRESH) {
    mode = FULL_REFRESH;
  }
  epd_poweron();
  clearForMode(mode);
  imageDrawer.draw(epdFrameBuffer);
  epd_poweroff_all();

  shownBufferValid = false;
  refreshCycleCount = 0;
  forcedRefreshPending = false;
  forceFullRefresh = false;
  pendingDisplayEffect = EFFECT_NONE;
  grayscaleBaseCaptured = false;
}

uint16_t HalDisplay::getDisplayWidth() const { return DISPLAY_WIDTH; }

uint16_t HalDisplay::getDisplayHeight() const { return DISPLAY_HEIGHT; }

uint16_t HalDisplay::getVisibleWidth() const { return VISIBLE_WIDTH; }

uint16_t HalDisplay::getVisibleHeight() const { return VISIBLE_HEIGHT; }

uint16_t HalDisplay::getDisplayWidthBytes() const { return DISPLAY_WIDTH_BYTES; }

uint32_t HalDisplay::getBufferSize() const { return BUFFER_SIZE; }

#endif  // BOARD_LILYGO_EPD47_S3
