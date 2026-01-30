#include <Arduino.h>
#include <LovyanGFX.hpp>
#include <lvgl.h>

/* ============================
   1. LovyanGFX 显示 + 触摸配置
   ============================ */
class LGFX : public lgfx::LGFX_Device {
  lgfx::Panel_ST7789 _panel_instance;
  lgfx::Bus_SPI _bus_instance;
  lgfx::Touch_CST816S _touch_instance;

public:
  LGFX(void) {
    {  // SPI
      auto cfg = _bus_instance.config();
      cfg.spi_host   = SPI2_HOST;
      cfg.spi_mode   = 0;
      cfg.freq_write = 40000000;
      cfg.freq_read  = 16000000;
      cfg.pin_mosi   = 11;
      cfg.pin_miso   = -1;
      cfg.pin_sclk   = 12;
      cfg.pin_dc     = 2;
      _bus_instance.config(cfg);
      _panel_instance.setBus(&_bus_instance);
    }
    {  // LCD
      auto cfg = _panel_instance.config();
      cfg.pin_cs        = 10;
      cfg.pin_rst       = 4;
      cfg.panel_width   = 240;
      cfg.panel_height  = 280;
      cfg.offset_y      = 20;
      cfg.invert        = true;
      _panel_instance.config(cfg);
    }
    {
  auto cfg = _touch_instance.config();
  cfg.pin_int = 16;
  cfg.pin_rst = 48;
  cfg.i2c_port = 1;
  cfg.i2c_addr = 0x15;
  cfg.pin_sda = 17;
  cfg.pin_scl = 18;
  cfg.freq = 400000;
  _touch_instance.config(cfg);

  // 关掉自动触摸，不再绑定
  _panel_instance.setTouch(&_touch_instance);
}

    setPanel(&_panel_instance);
  }
};

LGFX tft;

/* ============================
   2. LVGL 显示驱动
   ============================ */

static lv_disp_draw_buf_t draw_buf;
static lv_color_t buf1[280 * 20];    // 显示缓冲（20 行）

void my_disp_flush(lv_disp_drv_t *disp,
                   const lv_area_t *area,
                   lv_color_t *color_p)
{
  uint32_t w = area->x2 - area->x1 + 1;
  uint32_t h = area->y2 - area->y1 + 1;

  tft.startWrite();
  tft.setAddrWindow(area->x1, area->y1, w, h);
  tft.pushPixels((uint16_t *)color_p, w * h);
  tft.endWrite();
  lv_disp_flush_ready(disp);
}

/* ============================
   3. LVGL 触摸驱动（USB 在左侧）
   ============================ */
// void my_touchpad_read(lv_indev_drv_t * drv, lv_indev_data_t * data)
// {
//     uint16_t x, y;

//     // LovyanGFX 的自动触摸系统
//     if (!tft.getTouch(&x, &y)) {
//         data->state = LV_INDEV_STATE_RELEASED;
//         return;
//     }

//     data->state = LV_INDEV_STATE_PRESSED;

//     // 这里是真正需要修的映射
//     data->point.x = y;
//     data->point.y = x;
//     Serial0.printf("Touch: x=%d, y=%d\n", data->point.x, data->point.y);
// }
// 修改后的触摸回调函数
// 修改后的触摸回调函数 (增加 map 映射)
// 🔴 最终修正版触摸回调 (针对：增减正确，但轴搞反了的情况)
void my_touchpad_read(lv_indev_drv_t *indev_driver, lv_indev_data_t *data) {
  uint16_t touchX, touchY;
  
  // 读取原始数据
  bool touched = tft.getTouch(&touchX, &touchY);

  if (!touched) {
    data->state = LV_INDEV_STATE_REL;
  } else {
    data->state = LV_INDEV_STATE_PR;

    // === 🛠️ 关键修改在这里！ ===
    // 之前你可能是 data->point.x = map(touchY...) 
    // 现在我们要把 X 和 Y 的映射逻辑彻底对调
    
    // 【修正 X 轴】：也就是屏幕的“宽” (0-280)
    // 如果你发现左右滑不动，试着把 touchX 改成 touchY，或者反过来
    // 这里假设 touchX 对应屏幕的宽
    data->point.x = map(touchX, 0, 240, 0, 280); 
    
    // 【修正 Y 轴】：也就是屏幕的“高” (0-240)
    // 这里假设 touchY 对应屏幕的高
    data->point.y = map(touchY, 0, 280, 0, 240);

    // 限制范围防止溢出
    if (data->point.x < 0) data->point.x = 0;
    if (data->point.x > 279) data->point.x = 279;
    if (data->point.y < 0) data->point.y = 0;
    if (data->point.y > 239) data->point.y = 239;

    // 🔍 调试打印
    // 滑动时请盯着这个看：左右滑应该是 X 狂变，上下滑应该是 Y 狂变
    Serial0.printf("Mapped: X=%d, Y=%d\n", data->point.x, data->point.y);
  }
}

/* ============================
   4. 初始化 LVGL + 显示 + 触摸
   ============================ */
lv_disp_t *disp;
lv_indev_t *indev;

void init_lvgl()
{
  lv_init();

  lv_disp_draw_buf_init(&draw_buf, buf1, NULL, 280 * 20);

  // --- 显示驱动 ---
  static lv_disp_drv_t disp_drv;
  lv_disp_drv_init(&disp_drv);

  disp_drv.hor_res = 280;
  disp_drv.ver_res = 240;
  disp_drv.flush_cb = my_disp_flush;
  disp_drv.draw_buf = &draw_buf;

  disp = lv_disp_drv_register(&disp_drv);

  // --- 输入设备（触摸） ---
  static lv_indev_drv_t indev_drv;
  lv_indev_drv_init(&indev_drv);

  indev_drv.type = LV_INDEV_TYPE_POINTER;
  indev_drv.read_cb = my_touchpad_read;
  indev_drv.disp = disp;   // ⭐ 必须绑定显示设备（你之前缺少这一行！）

  indev = lv_indev_drv_register(&indev_drv);
}

/* ============================
   5. UI：多页面滑动
   ============================ */
// 简单的事件回调：点击按钮时打印
static void event_handler(lv_event_t * e) {
    lv_event_code_t code = lv_event_get_code(e);
    if(code == LV_EVENT_CLICKED) {
        Serial0.println("Button Clicked!");
    }
}

void setup_ui() {
    // 1. 创建 TileView (平铺视图容器)
    lv_obj_t *tv = lv_tileview_create(lv_scr_act());
    
    // ✅ 关键修正：只隐藏滚动条，不要禁止滚动！
    // 之前那句 lv_obj_clear_flag(tv, LV_OBJ_FLAG_SCROLLABLE) 是错的，它锁死了页面
    lv_obj_set_scrollbar_mode(tv, LV_SCROLLBAR_MODE_OFF);

    // --- 第 1 页：红色 (主页) ---
    // 允许向右滑 -> 去第 2 页
    lv_obj_t *t1 = lv_tileview_add_tile(tv, 0, 0, LV_DIR_RIGHT); 
    lv_obj_set_style_bg_color(t1, lv_palette_main(LV_PALETTE_RED), 0);
    
    // 加个按钮
    lv_obj_t *btn = lv_btn_create(t1);
    lv_obj_center(btn);
    lv_obj_add_event_cb(btn, event_handler, LV_EVENT_ALL, NULL);
    lv_label_set_text(lv_label_create(btn), "Slide Left >>");

    // --- 第 2 页：蓝色 (设置) ---
    // 允许向左滑回第 1 页，向右滑去第 3 页
    lv_obj_t *t2 = lv_tileview_add_tile(tv, 1, 0, LV_DIR_LEFT | LV_DIR_RIGHT); 
    lv_obj_set_style_bg_color(t2, lv_palette_main(LV_PALETTE_BLUE), 0);
    
    // 加个滑块
    lv_obj_t *slider = lv_slider_create(t2);
    lv_obj_center(slider);
    lv_obj_set_width(slider, 150);
    lv_label_set_text(lv_label_create(t2), "Page 2: Settings");

    // --- 第 3 页：绿色 (信息) ---
    // 只允许向左滑回第 2 页
    lv_obj_t *t3 = lv_tileview_add_tile(tv, 2, 0, LV_DIR_LEFT); 
    lv_obj_set_style_bg_color(t3, lv_palette_main(LV_PALETTE_GREEN), 0);
    
    // 加个开关
    lv_obj_t *sw = lv_switch_create(t3);
    lv_obj_center(sw);
    lv_label_set_text(lv_label_create(t3), "Page 3: End");
}

/* ============================
   6. 主程序
   ============================ */
// 只需要替换 setup() 函数，前面的配置代码不用动
void setup() {
  // 1. 先启动串口，不要等
  Serial0.begin(115200);
  
  // 2. 疯狂打印，直到串口连上
  // 如果你打开监视器看到很多 "Waiting...", 说明串口是活的
  int i = 0;
  while(i < 20) { 
    Serial0.print("."); 
    delay(100); 
    i++;
  }
  Serial0.println("\n--- Step 1: Serial Started ---");

  // 3. 初始化屏幕
  Serial0.println("--- Step 2: Init LGFX ---");
  tft.init();
  tft.setRotation(1);
  tft.setBrightness(255);
  Serial0.println("--- Step 3: LGFX Done ---");

  // 4. 初始化 LVGL
  Serial0.println("--- Step 4: Init LVGL ---");
  init_lvgl(); // 你的初始化函数
  Serial0.println("--- Step 5: LVGL Done ---");

  // 5. 创建 UI
  Serial0.println("--- Step 6: Create UI ---");
  setup_ui(); // 你的 UI 函数
  Serial0.println("--- Step 7: UI Created ---");

  Serial0.println("=== SYSTEM SUCCESS! ===");
}

void loop()
{
  lv_timer_handler();
  delay(5);
}













// #include <Arduino.h>
// #include <LovyanGFX.hpp>
// #include <lvgl.h>
// #include <SD.h>
// #include <SPI.h>
// #include "ui/ui.h"

// class LGFX : public lgfx::LGFX_Device {
//   lgfx::Panel_ST7789 _panel_instance;
//   lgfx::Bus_SPI _bus_instance;
//   lgfx::Touch_CST816S _touch_instance;

// public:
//   LGFX(void) {
//     { 
//       auto cfg = _bus_instance.config();
//       cfg.spi_host = SPI2_HOST;
//       cfg.spi_mode = 0;
//       cfg.freq_write = 10000000; // 10MHz (线太长只能这么慢，想快必须剪短线)
//       cfg.freq_read = 16000000;
//       cfg.pin_mosi = 11;
//       cfg.pin_sclk = 12;
//       cfg.pin_miso = -1;
//       cfg.pin_dc = 2;
//       _bus_instance.config(cfg);
//       _panel_instance.setBus(&_bus_instance);
//     }
//     { 
//       auto cfg = _panel_instance.config();
//       cfg.pin_cs = 10;
//       cfg.pin_rst = 4;
//       cfg.panel_width = 240;
//       cfg.panel_height = 280;
//       cfg.offset_y = 20;
//       cfg.invert = false;
//       cfg.rgb_order = false;
//       _panel_instance.config(cfg);
//     }
//     { 
//       auto cfg = _touch_instance.config();
//       cfg.pin_int = 16;
//       cfg.pin_rst = 48;
//       cfg.i2c_port = 1;
//       cfg.i2c_addr = 0x15;
//       cfg.pin_sda = 17;
//       cfg.pin_scl = 18;
//       cfg.freq = 100000;
//       cfg.offset_rotation = 0; 
//       cfg.x_min = 0; cfg.x_max = 239;
//       cfg.y_min = 0; cfg.y_max = 279;
//       _touch_instance.config(cfg);
//       _panel_instance.setTouch(&_touch_instance);
//     }
//     setPanel(&_panel_instance);
//   }
// };

// LGFX tft;

// // ==========================================
// // 全屏双缓冲 (PSRAM)
// // ==========================================
// static lv_disp_draw_buf_t draw_buf;
// static lv_color_t *buf1;
// static lv_color_t *buf2;

// void my_disp_flush(lv_disp_drv_t *disp, const lv_area_t *area, lv_color_t *color_p) {
//   // DMA 传输全屏数据
//   uint32_t w = (area->x2 - area->x1 + 1);
//   uint32_t h = (area->y2 - area->y1 + 1);

//   tft.startWrite();
//   tft.setAddrWindow(area->x1, area->y1, w, h);
//   tft.pushColors((uint16_t *)&color_p->full, w * h, true);
//   tft.endWrite();

//   lv_disp_flush_ready(disp);
// }

// void my_touchpad_read(lv_indev_drv_t *indev_driver, lv_indev_data_t *data) {
//   uint16_t touchX, touchY;
//   bool touched = tft.getTouch(&touchX, &touchY);
//   if (!touched) {
//     data->state = LV_INDEV_STATE_REL;
//   } else {
//     data->state = LV_INDEV_STATE_PR;
//     data->point.x = map(touchY, 0, 280, 0, 280); 
//     data->point.y = map(touchX, 0, 240, 0, 240); 
//   }
// }

// void setup() {
//   delay(1000);
//   Serial0.begin(115200);

//   tft.init();
//   tft.setRotation(1);
//   tft.setBrightness(255);

//   lv_init();

//   // === 🔥 申请巨型显存 (放到 PSRAM) ===
//   // 屏幕分辨率 280 x 240
//   // 双缓冲 = 280 * 240 * 2个 * 2字节 = 约 268 KB
//   // 这在 SRAM 里放不下，但在 PSRAM 里只是九牛一毛
//   const uint32_t screen_pixels = 280 * 240; 
  
//   // 使用 MALLOC_CAP_SPIRAM 强制分配到 PSRAM
//   buf1 = (lv_color_t *)heap_caps_malloc(screen_pixels * sizeof(lv_color_t), MALLOC_CAP_SPIRAM);
//   buf2 = (lv_color_t *)heap_caps_malloc(screen_pixels * sizeof(lv_color_t), MALLOC_CAP_SPIRAM);

//   if (!buf1 || !buf2) {
//       Serial0.println("❌ PSRAM Malloc Failed! Check platformio.ini");
//       // 降级方案：如果 PSRAM 没开，就在 SRAM 开个小的
//       buf1 = (lv_color_t *)heap_caps_malloc(280 * 20 * sizeof(lv_color_t), MALLOC_CAP_INTERNAL);
//       buf2 = (lv_color_t *)heap_caps_malloc(280 * 20 * sizeof(lv_color_t), MALLOC_CAP_INTERNAL);
//       lv_disp_draw_buf_init(&draw_buf, buf1, buf2, 280 * 20);
//   } else {
//       Serial0.println("✅ Full-Screen Buffers in PSRAM Created!");
//       // 初始化为全屏大小
//       lv_disp_draw_buf_init(&draw_buf, buf1, buf2, screen_pixels);
//   }

//   static lv_disp_drv_t disp_drv;
//   lv_disp_drv_init(&disp_drv);
//   disp_drv.hor_res = 280;
//   disp_drv.ver_res = 240;
//   disp_drv.flush_cb = my_disp_flush;
//   disp_drv.draw_buf = &draw_buf;
  
//   // 🔥 全屏缓冲模式下，开启 full_refresh 有时能减少伪影
//   // disp_drv.full_refresh = 1; 
  
//   lv_disp_drv_register(&disp_drv);

//   static lv_indev_drv_t indev_drv;
//   lv_indev_drv_init(&indev_drv);
//   indev_drv.type = LV_INDEV_TYPE_POINTER;
//   indev_drv.read_cb = my_touchpad_read;
//   lv_indev_drv_register(&indev_drv);

//   ui_init(); 
//   Serial0.println("System Ready!");
// }

// void loop() {
//   lv_timer_handler(); 
//   delay(3);
// }

// #include <Arduino.h>
// #include <LovyanGFX.hpp>
// #include <lvgl.h>

// // 包含SquareLine UI头文件
// extern "C" {
// #include "ui/ui.h"
// #include "ui/ui_helpers.h"
// #include "ui/ui_events.h"
// }

// // ==========================================
// // LGFX 配置（针对240x280屏幕 - 竖屏）
// // ==========================================
// class LGFX : public lgfx::LGFX_Device {
//   lgfx::Panel_ST7789 _panel_instance;
//   lgfx::Bus_SPI _bus_instance;
//   lgfx::Touch_CST816S _touch_instance;

// public:
//   LGFX(void) {
//     { 
//       auto cfg = _bus_instance.config();
//       cfg.spi_host = SPI2_HOST;
//       cfg.spi_mode = 0;
//       cfg.freq_write = 40000000;  // 40MHz SPI
//       cfg.freq_read = 16000000;
//       cfg.pin_mosi = 11;
//       cfg.pin_sclk = 12;
//       cfg.pin_miso = -1;
//       cfg.pin_dc = 2;
//       _bus_instance.config(cfg);
//       _panel_instance.setBus(&_bus_instance);
//     }
//     { 
//       auto cfg = _panel_instance.config();
//       cfg.pin_cs = 10;
//       cfg.pin_rst = 4;
//       cfg.panel_width = 240;     // 屏幕物理宽度
//       cfg.panel_height = 280;    // 屏幕物理高度
//       cfg.offset_y = 20;
//       cfg.invert = false;
//       cfg.rgb_order = false;
//       cfg.memory_width = 240;
//       cfg.memory_height = 280;
//       _panel_instance.config(cfg);
//     }
//     { 
//       auto cfg = _touch_instance.config();
//       cfg.pin_int = 16;
//       cfg.pin_rst = 48;
//       cfg.i2c_port = 1;
//       cfg.i2c_addr = 0x15;
//       cfg.pin_sda = 17;
//       cfg.pin_scl = 18;
//       cfg.freq = 400000;  // 400kHz I2C
//       _touch_instance.config(cfg);
//       _panel_instance.setTouch(&_touch_instance);
//     }
//     setPanel(&_panel_instance);
//   }
// };

// LGFX tft;

// // ==========================================
// // LVGL 全局变量
// // ==========================================
// static lv_disp_draw_buf_t draw_buf;
// static lv_color_t *buf1;
// static lv_color_t *buf2;

// // 性能监控
// static uint32_t frame_count = 0;
// static uint32_t last_fps_time = 0;

// // 触摸校准变量
// static int16_t touch_x_min = 0, touch_x_max = 240;
// static int16_t touch_y_min = 0, touch_y_max = 280;

// // ==========================================
// // 显示刷新回调
// // ==========================================
// void my_disp_flush(lv_disp_drv_t *disp, const lv_area_t *area, lv_color_t *color_p) {
//   uint32_t w = area->x2 - area->x1 + 1;
//   uint32_t h = area->y2 - area->y1 + 1;

//   tft.startWrite();
//   tft.setAddrWindow(area->x1, area->y1, w, h);
//   tft.pushPixels((uint16_t *)color_p, w * h, true);
//   tft.endWrite();

//   lv_disp_flush_ready(disp);
// }

// // ==========================================
// // 触摸读取回调（保持原有映射不变）
// // ==========================================
// void my_touchpad_read(lv_indev_drv_t *indev_driver, lv_indev_data_t *data) {
//   uint16_t touchX = 0, touchY = 0;
  
//   // 读取原始触摸数据
//   bool touched = tft.getTouch(&touchX, &touchY);
  
//   if (!touched) {
//     data->state = LV_INDEV_STATE_REL;
//   } else {
//     data->state = LV_INDEV_STATE_PR;
    
//     // 🔴 竖屏映射（保持原有映射不变）
//     // 物理屏幕：240x280（宽x高）
//     // LVGL显示：240x280（竖屏）
//     // 
//     // 直接映射，不做旋转调整
//     data->point.x = touchX;
//     data->point.y = touchY;
    
//     // 限制范围
//     if (data->point.x < 0) data->point.x = 0;
//     if (data->point.x > 239) data->point.x = 239;
//     if (data->point.y < 0) data->point.y = 0;
//     if (data->point.y > 279) data->point.y = 279;
    
//     // 调试输出（取消注释查看触摸坐标）
//     static uint32_t last_debug = 0;
//     static uint32_t debug_count = 0;
//     debug_count++;
    
//     if (debug_count % 5 == 0 && millis() - last_debug > 100) {
//       Serial.printf("Touch - Raw: X=%d, Y=%d -> Mapped: X=%d, Y=%d\n", 
//                     touchX, touchY, data->point.x, data->point.y);
//       last_debug = millis();
//     }
//   }
// }

// // ==========================================
// // 触摸校准函数（可选）
// // ==========================================
// void calibrate_touch() {
//   Serial.println("\n=== 触摸校准 ===");
//   Serial.println("请触摸屏幕四个角...");
  
//   // 这里可以添加触摸校准逻辑
//   // 暂时使用默认值
//   touch_x_min = 0;
//   touch_x_max = 240;
//   touch_y_min = 0;
//   touch_y_max = 280;
  
//   Serial.printf("触摸范围: X[%d, %d], Y[%d, %d]\n", 
//                 touch_x_min, touch_x_max, touch_y_min, touch_y_max);
// }

// // ==========================================
// // 性能监控任务
// // ==========================================
// void perf_monitor(void *parameter) {
//   while (1) {
//     delay(1000);  // 每秒更新一次
    
//     uint32_t current_time = millis();
//     uint32_t elapsed = current_time - last_fps_time;
    
//     if (elapsed >= 1000) {
//       uint32_t fps = (frame_count * 1000) / elapsed;
//       Serial.printf("FPS: %d, Free PSRAM: %dKB, Free Heap: %dKB\n", 
//                     fps, 
//                     heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024,
//                     esp_get_free_heap_size() / 1024);
//       frame_count = 0;
//       last_fps_time = current_time;
//     }
//   }
// }

// // ==========================================
// // 初始化LVGL和硬件
// // ==========================================
// void setup_lvgl() {
//   // 初始化LVGL
//   lv_init();
  
//   // 计算缓冲区大小（使用1/4屏大小）
//   const size_t screen_pixels = 240 * 280;
//   const size_t buffer_pixels = screen_pixels / 4;  // 1/4屏缓冲
  
//   // 尝试在PSRAM分配内存
//   buf1 = (lv_color_t *)heap_caps_malloc(buffer_pixels * sizeof(lv_color_t), 
//                                        MALLOC_CAP_SPIRAM);
//   buf2 = (lv_color_t *)heap_caps_malloc(buffer_pixels * sizeof(lv_color_t), 
//                                        MALLOC_CAP_SPIRAM);
  
//   if (buf1 && buf2) {
//     lv_disp_draw_buf_init(&draw_buf, buf1, buf2, buffer_pixels);
//     Serial.println("✅ PSRAM buffers allocated successfully");
//   } else {
//     // 回退到SRAM（更小的缓冲区）
//     Serial.println("⚠️ PSRAM allocation failed, using SRAM");
//     buf1 = (lv_color_t *)malloc(240 * 40 * sizeof(lv_color_t));
//     buf2 = (lv_color_t *)malloc(240 * 40 * sizeof(lv_color_t));
//     lv_disp_draw_buf_init(&draw_buf, buf1, buf2, 240 * 40);
//   }
  
//   // 初始化显示驱动
//   static lv_disp_drv_t disp_drv;
//   lv_disp_drv_init(&disp_drv);
//   disp_drv.hor_res = 240;  // 竖屏宽度
//   disp_drv.ver_res = 280;  // 竖屏高度
//   disp_drv.flush_cb = my_disp_flush;
//   disp_drv.draw_buf = &draw_buf;
//   disp_drv.full_refresh = 0;
  
//   // 设置为竖屏，不进行软件旋转
//   disp_drv.sw_rotate = 0;
//   disp_drv.rotated = LV_DISP_ROT_NONE;
  
//   // 注册显示驱动
//   lv_disp_drv_register(&disp_drv);
  
//   // 初始化触摸驱动
//   static lv_indev_drv_t indev_drv;
//   lv_indev_drv_init(&indev_drv);
//   indev_drv.type = LV_INDEV_TYPE_POINTER;
//   indev_drv.read_cb = my_touchpad_read;
  
//   // 注册触摸驱动
//   lv_indev_t *indev = lv_indev_drv_register(&indev_drv);
// }

// // ==========================================
// // Arduino setup() 函数
// // ==========================================
// void setup() {
//   // 初始化串口
//   Serial.begin(115200);
//   delay(500);
//   Serial.println("\n\n=== ESP32-S3 SquareLine UI Project ===");
//   Serial.println("📱 竖屏模式 (不旋转)");
  
//   // 初始化屏幕硬件
//   Serial.println("1. 初始化屏幕...");
//   tft.init();
//   tft.setRotation(0);  // 设置为0度（竖屏）
//   tft.setBrightness(255);
//   tft.fillScreen(TFT_BLACK);
  
//   // 显示测试图案
//   tft.setTextColor(TFT_WHITE, TFT_BLACK);
//   tft.setTextSize(2);
//   tft.setCursor(80, 120);
//   tft.print("Initializing...");
  
//   // 初始化LVGL
//   Serial.println("2. 初始化LVGL...");
//   setup_lvgl();
  
//   // 触摸校准
//   Serial.println("3. 触摸校准...");
//   calibrate_touch();
  
//   // 初始化SquareLine UI
//   Serial.println("4. 初始化SquareLine UI...");
//   ui_init();
  
//   // 创建性能监控任务
//   Serial.println("5. 创建性能监控...");
//   last_fps_time = millis();
//   xTaskCreatePinnedToCore(
//     perf_monitor,
//     "PerfMonitor",
//     4096,
//     NULL,
//     1,
//     NULL,
//     0
//   );
  
//   Serial.println("✅ 系统启动完成!");
//   Serial.println("🔧 竖屏模式：显示不旋转，触摸保持原有映射");
  
//   // 清除测试文字
//   delay(100);
//   tft.fillScreen(TFT_BLACK);
// }

// // ==========================================
// // Arduino loop() 函数
// // ==========================================
// void loop() {
//   uint32_t start_time = micros();
  
//   // 运行LVGL任务处理器
//   lv_timer_handler();
//   frame_count++;
  
//   // 控制帧率（目标30-40FPS）
//   uint32_t elapsed_time = micros() - start_time;
//   uint32_t target_time = 25000;  // 40FPS = 25ms
  
//   // 如果处理时间小于目标时间，则延迟剩余时间
//   if (elapsed_time < target_time) {
//     delayMicroseconds(target_time - elapsed_time);
//   }
  
//   // 简单的看门狗，防止任务阻塞
//   static uint32_t last_loop = 0;
//   uint32_t now = millis();
//   if (now - last_loop > 5000) {
//     Serial.println("主循环运行中...");
//     last_loop = now;
//   }
// }