#pragma once

#include "game_types.h"

// 棋盘九个位置在 UI 上显示的真实按键名。
extern const char* const kKeyNames[BOARD_SIZE * BOARD_SIZE];

// 初始化 LCD。
void display_init();

// 绘制各个界面。
void display_draw_splash();
void display_draw_mode_select();
void display_draw_difficulty_select();
void display_draw_game_screen(const GameState& state);

// 局部刷新接口：落子后只重画一个格子 / 状态栏 / 胜利线。
void display_draw_cell(const GameState& state, int row, int col);
void display_draw_status(const GameState& state);
void display_draw_win_line(const GameState& state);
