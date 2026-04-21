#include "display.h"

#include <cstdint>

#include "game_logic.h"
#include "mbed.h"

namespace {

// =========================
// TFT ST7789 屏幕接线
// 电源线:
// GND -> GND
// VCC -> 3V3
// BL  -> 3V3 (背光常亮, 不经过 MCU 控制)
//
// SPI / 控制线:
// SCL    -> A4
// SDA    -> A6
// RES    -> D6
// DC/A0  -> D3
// CS     -> A3
//
// 原理说明:
// 1. 很多小屏模块丝印写的是 SCL / SDA, 但这里并不是 I2C.
//    这块 ST7789 现在工作在 4 线 SPI 模式:
//    - SCL 本质上是 SPI 时钟 SCK
//    - SDA 本质上是 SPI 主机发给屏幕的数据线 MOSI / SDI
// 2. 如果是 I2C, 通常只靠 SCL/SDA 两根信号线配合从机地址通信;
//    但这里额外还有 CS、DC、RES, 说明它走的是 SPI 风格控制方式.
// 3. 这个屏幕只需要“单向写入”, MCU 不需要从屏里读回像素数据,
//    所以 MISO 没接, 代码里对应位置写 NC.
// =========================
SPI lcd(A6, NC, A4);   // MOSI, MISO, SCK
DigitalOut lcd_cs(A3); // 片选 CS
DigitalOut lcd_dc(D3); // 数据/命令选择 DC / A0
DigitalOut lcd_rst(D6);// 硬件复位 RES

// 屏幕分辨率固定为 240x320.
constexpr int LCD_W = 240;
constexpr int LCD_H = 320;

// 显示原理补充:
// 1. ST7789 内部自带一块显存(常叫 GRAM / Frame Memory), 用来保存当前像素颜色.
// 2. MCU 不一定要在自己 RAM 里再准备一整帧缓冲区; 也可以像本项目这样,
//    直接把像素流一边算一边写进屏幕控制器.
// 3. 这种“直接写屏”的优点是省 RAM, 对 STM32L432 这种小 MCU 很友好;
//    缺点是如果频繁整屏重画, 有机会看到局部刷新过程, 所以本项目尽量局部更新.

// 统一管理界面会用到的颜色.
constexpr uint16_t BLACK       = 0x0000;
constexpr uint16_t WHITE       = 0xFFFF;
constexpr uint16_t RED         = 0xF800;
constexpr uint16_t GREEN       = 0x07E0;
constexpr uint16_t YELLOW      = 0xFFE0;
constexpr uint16_t CYAN        = 0x07FF;
constexpr uint16_t ORANGE      = 0xFD20;
constexpr uint16_t GRAY        = 0x8410;
constexpr uint16_t PANEL_BLUE  = 0x19D6;
constexpr uint16_t PANEL_GREEN = 0x2D26;
constexpr uint16_t PANEL_RED   = 0xC124;
constexpr uint16_t PANEL_DARK  = 0x10A2;

// 棋盘和状态栏在屏幕中的布局参数.
constexpr int BOARD_X = 30;
constexpr int BOARD_Y = 76;
constexpr int CELL = 60;
constexpr int STATUS_Y = 266;
constexpr int STATUS_H = 54;

struct Glyph {
    char ch;
    uint8_t rows[7];
};

// 5x7 点阵字库, 只保留本项目界面需要的字符.
const Glyph font[] = {
    {'A', {0x04,0x0A,0x11,0x1F,0x11,0x11,0x11}},
    {'B', {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E}},
    {'C', {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E}},
    {'D', {0x1E,0x11,0x11,0x11,0x11,0x11,0x1E}},
    {'E', {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F}},
    {'F', {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10}},
    {'G', {0x0E,0x11,0x10,0x17,0x11,0x11,0x0E}},
    {'H', {0x11,0x11,0x11,0x1F,0x11,0x11,0x11}},
    {'I', {0x1F,0x04,0x04,0x04,0x04,0x04,0x1F}},
    {'J', {0x07,0x02,0x02,0x02,0x12,0x12,0x0C}},
    {'K', {0x11,0x12,0x14,0x18,0x14,0x12,0x11}},
    {'L', {0x10,0x10,0x10,0x10,0x10,0x10,0x1F}},
    {'M', {0x11,0x1B,0x15,0x15,0x11,0x11,0x11}},
    {'N', {0x11,0x19,0x15,0x13,0x11,0x11,0x11}},
    {'O', {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E}},
    {'P', {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10}},
    {'Q', {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D}},
    {'R', {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11}},
    {'S', {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E}},
    {'T', {0x1F,0x04,0x04,0x04,0x04,0x04,0x04}},
    {'U', {0x11,0x11,0x11,0x11,0x11,0x11,0x0E}},
    {'V', {0x11,0x11,0x11,0x11,0x11,0x0A,0x04}},
    {'W', {0x11,0x11,0x11,0x15,0x15,0x15,0x0A}},
    {'X', {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11}},
    {'Y', {0x11,0x11,0x0A,0x04,0x04,0x04,0x04}},
    {'Z', {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F}},
    {'0', {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}},
    {'1', {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E}},
    {'2', {0x0E,0x11,0x01,0x02,0x04,0x08,0x1F}},
    {'3', {0x1E,0x01,0x01,0x0E,0x01,0x01,0x1E}},
    {'4', {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02}},
    {'5', {0x1F,0x10,0x10,0x1E,0x01,0x01,0x1E}},
    {'6', {0x0E,0x10,0x10,0x1E,0x11,0x11,0x0E}},
    {'7', {0x1F,0x01,0x02,0x04,0x08,0x08,0x08}},
    {'8', {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}},
    {'9', {0x0E,0x11,0x11,0x0F,0x01,0x01,0x0E}},
    {':', {0x00,0x04,0x04,0x00,0x04,0x04,0x00}},
    {'-', {0x00,0x00,0x00,0x1F,0x00,0x00,0x00}},
    {' ', {0x00,0x00,0x00,0x00,0x00,0x00,0x00}},
};

void lcd_select() {
    // 片选拉低, 开始一次 SPI 传输.
    lcd_cs = 0;
}

void lcd_deselect() {
    // 片选拉高, 结束一次 SPI 传输.
    lcd_cs = 1;
}

void lcd_write_cmd(uint8_t cmd) {
    // dc=0 表示接下来发送的是命令.
    lcd_dc = 0;
    lcd_select();
    lcd.write(cmd);
    lcd_deselect();
}

void lcd_write_data8(uint8_t data) {
    // dc=1 表示接下来发送的是数据.
    lcd_dc = 1;
    lcd_select();
    lcd.write(data);
    lcd_deselect();
}

void lcd_write_data_buf(const uint8_t* buf, int len) {
    // 连续写一小段数据, 常用于发窗口坐标.
    lcd_dc = 1;
    lcd_select();
    for (int i = 0; i < len; i++) {
        lcd.write(buf[i]);
    }
    lcd_deselect();
}

void lcd_reset() {
    // 按屏驱要求做一次硬复位.
    lcd_rst = 1;
    thread_sleep_for(20);
    lcd_rst = 0;
    thread_sleep_for(50);
    lcd_rst = 1;
    thread_sleep_for(120);
}

void lcd_set_window(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1) {
    // ST7789 画图时, 先设置“准备写入的矩形区域”, 再连续写像素流.
    // 这里的三个关键命令是:
    // 0x2A: 列地址范围(Column Address Set)
    // 0x2B: 行地址范围(Row Address Set)
    // 0x2C: 开始写显存(RAM Write)
    //
    // 一旦窗口设好, 后面连续写进去的像素会按行/列自动推进,
    // 不需要 MCU 每写一个像素就重新指定坐标.
    uint8_t data[4];

    lcd_write_cmd(0x2A);
    data[0] = x0 >> 8;
    data[1] = x0 & 0xFF;
    data[2] = x1 >> 8;
    data[3] = x1 & 0xFF;
    lcd_write_data_buf(data, 4);

    lcd_write_cmd(0x2B);
    data[0] = y0 >> 8;
    data[1] = y0 & 0xFF;
    data[2] = y1 >> 8;
    data[3] = y1 & 0xFF;
    lcd_write_data_buf(data, 4);

    lcd_write_cmd(0x2C);
}

void lcd_fill_color(uint16_t color) {
    // 整屏填充的做法很直接:
    // 1. 把窗口设成整块屏幕
    // 2. 连续写 LCD_W * LCD_H 个 RGB565 颜色值
    //
    // 因为窗口固定、颜色也固定, 所以这类“连续块写入”对 SPI 屏最友好.
    lcd_set_window(0, 0, LCD_W - 1, LCD_H - 1);

    lcd_dc = 1;
    lcd_select();
    for (int i = 0; i < LCD_W * LCD_H; i++) {
        lcd.write(color >> 8);
        lcd.write(color & 0xFF);
    }
    lcd_deselect();
}

void lcd_fill_rect(int x, int y, int w, int h, uint16_t color) {
    // 越界矩形直接忽略, 避免写坏显示区域.
    if (x < 0 || y < 0 || x + w > LCD_W || y + h > LCD_H) {
        return;
    }

    // 先限定区域, 再把区域内像素全部刷成同一颜色.
    // 这也是为什么矩形填充比“一个像素一个像素单独写”高效得多:
    // 窗口只设置一次, 后面是连续的数据流.
    lcd_set_window(x, y, x + w - 1, y + h - 1);

    lcd_dc = 1;
    lcd_select();
    for (int i = 0; i < w * h; i++) {
        lcd.write(color >> 8);
        lcd.write(color & 0xFF);
    }
    lcd_deselect();
}

void lcd_draw_pixel(int x, int y, uint16_t color) {
    // 单点绘制也要先做边界保护.
    if (x < 0 || x >= LCD_W || y < 0 || y >= LCD_H) {
        return;
    }

    // 单点绘制的代价比较高:
    // 每画一个点都要重新设置一次 1x1 窗口, 然后再写一个颜色值.
    // 所以像直线、圆这种图元虽然实现简单, 但本质上是很多次小写操作的组合.
    lcd_set_window(x, y, x, y);
    lcd_dc = 1;
    lcd_select();
    lcd.write(color >> 8);
    lcd.write(color & 0xFF);
    lcd_deselect();
}

void lcd_draw_line(int x0, int y0, int x1, int y1, uint16_t color) {
    // 用 Bresenham 直线算法, 不需要浮点运算, 适合 MCU.
    int dx = (x1 > x0) ? (x1 - x0) : (x0 - x1);
    int sx = (x0 < x1) ? 1 : -1;
    int dy = -((y1 > y0) ? (y1 - y0) : (y0 - y1));
    int sy = (y0 < y1) ? 1 : -1;
    int err = dx + dy;

    while (true) {
        lcd_draw_pixel(x0, y0, color);
        if (x0 == x1 && y0 == y1) {
            break;
        }

        int e2 = 2 * err;
        if (e2 >= dy) {
            err += dy;
            x0 += sx;
        }
        if (e2 <= dx) {
            err += dx;
            y0 += sy;
        }
    }
}

void lcd_draw_rect_outline(int x, int y, int w, int h, uint16_t color) {
    // 用四条线拼出矩形边框.
    lcd_draw_line(x, y, x + w - 1, y, color);
    lcd_draw_line(x, y, x, y + h - 1, color);
    lcd_draw_line(x + w - 1, y, x + w - 1, y + h - 1, color);
    lcd_draw_line(x, y + h - 1, x + w - 1, y + h - 1, color);
}

void lcd_draw_circle(int xc, int yc, int r, uint16_t color) {
    // 中点画圆算法, 利用八对称同时画圆.
    int x = r;
    int y = 0;
    int err = 0;

    while (x >= y) {
        lcd_draw_pixel(xc + x, yc + y, color);
        lcd_draw_pixel(xc + y, yc + x, color);
        lcd_draw_pixel(xc - y, yc + x, color);
        lcd_draw_pixel(xc - x, yc + y, color);
        lcd_draw_pixel(xc - x, yc - y, color);
        lcd_draw_pixel(xc - y, yc - x, color);
        lcd_draw_pixel(xc + y, yc - x, color);
        lcd_draw_pixel(xc + x, yc - y, color);

        y++;
        if (err <= 0) {
            err += 2 * y + 1;
        } else {
            x--;
            err += 2 * (y - x) + 1;
        }
    }
}

const Glyph* find_glyph(char ch) {
    // 在小字库里查字符, 找不到就回退到空格.
    for (size_t i = 0; i < sizeof(font) / sizeof(font[0]); i++) {
        if (font[i].ch == ch) {
            return &font[i];
        }
    }
    return &font[sizeof(font) / sizeof(font[0]) - 1];
}

int text_length(const char* text) {
    // 自己算长度, 避免再引入额外字符串工具.
    int length = 0;
    while (text[length] != '\0') {
        length++;
    }
    return length;
}

int text_width_pixels(const char* text, int scale) {
    // 每个字符实际占 5 列像素 + 1 列字间距.
    return text_length(text) * 6 * scale;
}

void lcd_draw_char(int x, int y, char ch, uint16_t color, uint16_t bg, int scale = 3) {
    const Glyph* glyph = find_glyph(ch);

    for (int row = 0; row < 7; row++) {
        for (int col = 0; col < 5; col++) {
            // 读取点阵中某一位, 决定画前景还是背景.
            bool on = (glyph->rows[row] >> (4 - col)) & 1;
            // 这里不是直接画“一个像素点”, 而是画一个 scale x scale 的小方块,
            // 这样同一份 5x7 字库就能被放大显示.
            lcd_fill_rect(x + col * scale, y + row * scale, scale, scale, on ? color : bg);
        }
    }
}

void lcd_draw_text(int x, int y, const char* text, uint16_t color, uint16_t bg, int scale = 3) {
    while (*text) {
        lcd_draw_char(x, y, *text, color, bg, scale);
        // 每个字符之间留 1 个像素单位的间距.
        x += 6 * scale;
        text++;
    }
}

void lcd_draw_text_centered(int y, const char* text, uint16_t color, uint16_t bg, int scale = 3) {
    // 根据文字宽度自动计算水平居中位置.
    int x = (LCD_W - text_width_pixels(text, scale)) / 2;
    lcd_draw_text(x, y, text, color, bg, scale);
}

void lcd_draw_text_centered_in_rect(int x, int y, int w, const char* text, uint16_t color, uint16_t bg, int scale = 3) {
    // 在给定矩形区域里水平居中.
    int textX = x + (w - text_width_pixels(text, scale)) / 2;
    lcd_draw_text(textX, y, text, color, bg, scale);
}

bool single_mode(const GameState& state) {
    // UI 里经常要判断是不是单人模式.
    return state.mode == PlayMode::SinglePlayer;
}

void draw_symbol_x(int cx, int cy, int size, uint16_t color) {
    // 用两条加粗对角线画出 X.
    int half = size / 2;
    lcd_draw_line(cx - half, cy - half, cx + half, cy + half, color);
    lcd_draw_line(cx - half, cy + half, cx + half, cy - half, color);
    lcd_draw_line(cx - half + 1, cy - half, cx + half, cy + half - 1, color);
    lcd_draw_line(cx - half + 1, cy + half, cx + half, cy - half + 1, color);
}

void draw_symbol_o(int cx, int cy, int size, uint16_t color) {
    // 画两圈, 让 O 更醒目.
    int radius = size / 2;
    lcd_draw_circle(cx, cy, radius, color);
    lcd_draw_circle(cx, cy, radius - 1, color);
}

void draw_menu_panel(int y, uint16_t fill, const char* topLine, const char* bottomLine) {
    // 欢迎页 / 模式页 / 难度页共用的面板组件.
    const int panelX = 20;
    const int panelW = 200;
    const int panelH = 54;

    lcd_fill_rect(panelX, y, panelW, panelH, fill);
    lcd_draw_rect_outline(panelX, y, panelW, panelH, WHITE);
    lcd_draw_text_centered_in_rect(panelX, y + 7, panelW, topLine, BLACK, fill, 2);
    lcd_draw_text_centered_in_rect(panelX, y + 28, panelW, bottomLine, BLACK, fill, 2);
}

void clear_cell_interior(int row, int col) {
    // 只清理格子内部, 不擦掉棋盘线条.
    int x = BOARD_X + col * CELL + 2;
    int y = BOARD_Y + row * CELL + 2;
    lcd_fill_rect(x, y, CELL - 3, CELL - 3, BLACK);
}

void draw_cell_hint(int row, int col) {
    // 空格子中间显示真实按键名, 方便对照实体按键操作.
    const char* label = kKeyNames[row * BOARD_SIZE + col];
    int x = BOARD_X + col * CELL + (CELL - text_width_pixels(label, 2)) / 2;
    int y = BOARD_Y + row * CELL + 22;
    lcd_draw_text(x, y, label, GRAY, BLACK, 2);
}

}  // namespace

const char* const kKeyNames[BOARD_SIZE * BOARD_SIZE] = {
    "S1", "S2", "S3",
    "S5", "S6", "S7",
    "S9", "S10", "S11"
};

void display_init() {
    // 初始化 SPI 和 LCD 控制脚.
    lcd_cs = 1;
    lcd_dc = 1;

    // ST7789 常用初始化流程.
    // 这里本质上是在告诉控制器:
    // 1. SPI 用什么数据格式
    // 2. 像素采用什么颜色格式
    // 3. 屏幕扫描方向怎么摆
    // 初始化完成后, 后续才能稳定地往显存写像素.
    lcd.format(8, 3);
    lcd.frequency(8000000);

    lcd_reset();

    lcd_write_cmd(0x01);
    thread_sleep_for(150);

    lcd_write_cmd(0x11);
    thread_sleep_for(120);

    // 16-bit RGB565 像素格式.
    // 也就是 1 个像素占 2 个字节:
    // R 5 bit + G 6 bit + B 5 bit.
    // 这是一种在颜色数量和带宽之间比较平衡的常见格式.
    lcd_write_cmd(0x3A);
    lcd_write_data8(0x55);

    // 调整扫描方向, 让显示方向符合当前接线方向.
    // 如果这个值不对, 常见现象是画面旋转、镜像, 或者坐标方向跟预期相反.
    lcd_write_cmd(0x36);
    lcd_write_data8(0x08);

    lcd_write_cmd(0x20);
    thread_sleep_for(10);

    lcd_write_cmd(0x29);
    thread_sleep_for(100);
}

void display_draw_status(const GameState& state) {
    // 先清空底部状态区, 再根据局面显示文字.
    lcd_fill_rect(0, STATUS_Y, LCD_W, STATUS_H, PANEL_DARK);
    lcd_draw_line(0, STATUS_Y, LCD_W - 1, STATUS_Y, GRAY);

    if (!state.gameOver) {
        if (single_mode(state)) {
            // 单人模式里, X 是玩家, O 是 AI.
            if (state.currentPlayer == PLAYER_X) {
                lcd_draw_text_centered(273, "YOUR TURN", YELLOW, PANEL_DARK, 2);
            } else {
                lcd_draw_text_centered(273, "AI TURN", YELLOW, PANEL_DARK, 2);
            }
            lcd_draw_text_centered(294, game_difficulty_name(state.difficulty), WHITE, PANEL_DARK, 2);
        } else {
            if (state.currentPlayer == PLAYER_X) {
                lcd_draw_text_centered(273, "TURN:X", YELLOW, PANEL_DARK, 2);
            } else {
                lcd_draw_text_centered(273, "TURN:O", YELLOW, PANEL_DARK, 2);
            }
            lcd_draw_text_centered(294, "DOUBLE MODE", WHITE, PANEL_DARK, 2);
        }
    } else {
        // 对局结束后显示结果, 并提示第三行按键返回菜单.
        if (state.result == PLAYER_X) {
            lcd_draw_text_centered(273, "WINNER:X", YELLOW, PANEL_DARK, 2);
        } else if (state.result == PLAYER_O) {
            lcd_draw_text_centered(273, "WINNER:O", YELLOW, PANEL_DARK, 2);
        } else {
            lcd_draw_text_centered(273, "DRAW GAME", YELLOW, PANEL_DARK, 2);
        }
        lcd_draw_text_centered(294, "S9 S10 S11 MENU", WHITE, PANEL_DARK, 2);
    }
}

void display_draw_cell(const GameState& state, int row, int col) {
    // 每次重画格子前, 先把旧内容清掉.
    clear_cell_interior(row, col);

    // 把棋盘坐标换算成屏幕中心点坐标.
    int cx = BOARD_X + col * CELL + CELL / 2;
    int cy = BOARD_Y + row * CELL + CELL / 2;

    // 这里采用“局部重绘”思路:
    // 只更新一个格子的内容, 不去整屏重画.
    // 这样一方面更快, 一方面可以减少 SPI 传输量和闪烁感.
    if (state.board[row][col] == PLAYER_X) {
        draw_symbol_x(cx, cy, 34, RED);
    } else if (state.board[row][col] == PLAYER_O) {
        draw_symbol_o(cx, cy, 34, GREEN);
    } else {
        draw_cell_hint(row, col);
    }
}

void display_draw_win_line(const GameState& state) {
    if (!state.winLine.active) {
        return;
    }

    // 把棋盘上的连线位置换算成屏幕像素坐标.
    int x0 = 0;
    int y0 = 0;
    int x1 = 0;
    int y1 = 0;

    if (state.winLine.row0 == state.winLine.row1) {
        // 同一行获胜.
        x0 = BOARD_X + 10;
        y0 = BOARD_Y + state.winLine.row0 * CELL + CELL / 2;
        x1 = BOARD_X + BOARD_SIZE * CELL - 10;
        y1 = y0;
    } else if (state.winLine.col0 == state.winLine.col1) {
        // 同一列获胜.
        x0 = BOARD_X + state.winLine.col0 * CELL + CELL / 2;
        y0 = BOARD_Y + 10;
        x1 = x0;
        y1 = BOARD_Y + BOARD_SIZE * CELL - 10;
    } else if (state.winLine.col0 == 0 && state.winLine.col1 == 2) {
        // 主对角线获胜.
        x0 = BOARD_X + 10;
        y0 = BOARD_Y + 10;
        x1 = BOARD_X + BOARD_SIZE * CELL - 10;
        y1 = BOARD_Y + BOARD_SIZE * CELL - 10;
    } else {
        // 副对角线获胜.
        x0 = BOARD_X + BOARD_SIZE * CELL - 10;
        y0 = BOARD_Y + 10;
        x1 = BOARD_X + 10;
        y1 = BOARD_Y + BOARD_SIZE * CELL - 10;
    }

    // 画三条相邻线, 让胜利线更粗更明显.
    lcd_draw_line(x0, y0, x1, y1, YELLOW);
    lcd_draw_line(x0 + 1, y0, x1 + 1, y1, YELLOW);
    lcd_draw_line(x0, y0 + 1, x1, y1 + 1, YELLOW);
}

void display_draw_game_screen(const GameState& state) {
    // 进入对局页时, 整屏重画一次.
    // 这是少数允许整页刷新的时机, 因为场景刚切换, 用户不会觉得突兀.
    lcd_fill_color(BLACK);

    lcd_draw_text_centered(10, "TIC-TAC-TOE", CYAN, BLACK, 2);
    if (single_mode(state)) {
        // 单人模式额外显示当前难度.
        lcd_draw_text_centered(34, "SINGLE", WHITE, BLACK, 2);
        lcd_draw_text_centered(54, game_difficulty_name(state.difficulty), ORANGE, BLACK, 2);
    } else {
        lcd_draw_text_centered(44, "DOUBLE MODE", WHITE, BLACK, 2);
    }

    lcd_draw_line(15, 70, 225, 70, GRAY);
    lcd_draw_rect_outline(BOARD_X, BOARD_Y, CELL * BOARD_SIZE, CELL * BOARD_SIZE, GRAY);

    for (int i = 1; i < BOARD_SIZE; i++) {
        int x = BOARD_X + i * CELL;
        int y = BOARD_Y + i * CELL;

        // 每条分割线画两条, 视觉上更扎实.
        lcd_draw_line(x, BOARD_Y, x, BOARD_Y + CELL * BOARD_SIZE, WHITE);
        lcd_draw_line(x + 1, BOARD_Y, x + 1, BOARD_Y + CELL * BOARD_SIZE, WHITE);
        lcd_draw_line(BOARD_X, y, BOARD_X + CELL * BOARD_SIZE, y, WHITE);
        lcd_draw_line(BOARD_X, y + 1, BOARD_X + CELL * BOARD_SIZE, y + 1, WHITE);
    }

    for (int row = 0; row < BOARD_SIZE; row++) {
        for (int col = 0; col < BOARD_SIZE; col++) {
            display_draw_cell(state, row, col);
        }
    }

    // 重画完整棋盘后, 再补上底部状态栏.
    display_draw_status(state);

    if (state.gameOver) {
        display_draw_win_line(state);
    }
}

void display_draw_splash() {
    // 欢迎页告诉用户: 有三档 AI, 按任意键进入菜单.
    lcd_fill_color(BLACK);
    lcd_draw_text_centered(18, "TIC-TAC-TOE", CYAN, BLACK, 2);
    lcd_draw_text_centered(46, "EASY:RANDOM", WHITE, BLACK, 2);
    lcd_draw_text_centered(70, "NORMAL:RULES", WHITE, BLACK, 2);
    lcd_draw_text_centered(94, "HARD:MINIMAX", WHITE, BLACK, 2);

    draw_menu_panel(150, PANEL_BLUE, "PRESS ANY KEY", "TO OPEN MENU");
    lcd_draw_text_centered(250, "S1-S7 SELECT", GREEN, BLACK, 2);
    lcd_draw_text_centered(274, "S9 S10 S11 MENU", GREEN, BLACK, 2);
}

void display_draw_mode_select() {
    // 模式页: 第一行按键代表单人, 第二行按键代表双人.
    lcd_fill_color(BLACK);
    lcd_draw_text_centered(22, "MODE SELECT", CYAN, BLACK, 2);
    lcd_draw_text_centered(48, "CHOOSE A MODE", WHITE, BLACK, 2);

    draw_menu_panel(90, PANEL_BLUE, "S1 S2 S3", "SINGLE");
    draw_menu_panel(164, PANEL_GREEN, "S5 S6 S7", "DOUBLE");

    lcd_draw_text_centered(252, "TOP:SINGLE", WHITE, BLACK, 2);
    lcd_draw_text_centered(276, "MID:DOUBLE", WHITE, BLACK, 2);
}

void display_draw_difficulty_select() {
    // 难度页: S1 / S2 / S3 直接选择三种难度.
    lcd_fill_color(BLACK);
    lcd_draw_text_centered(18, "AI LEVEL", CYAN, BLACK, 2);
    lcd_draw_text_centered(44, "PICK DIFFICULTY", WHITE, BLACK, 2);

    draw_menu_panel(82, PANEL_GREEN, "S1", "EASY");
    draw_menu_panel(142, ORANGE, "S2", "NORMAL");
    draw_menu_panel(202, PANEL_RED, "S3", "HARD");

    lcd_draw_text_centered(268, "S5 S6 S7 BACK", WHITE, BLACK, 2);
}
