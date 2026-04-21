#pragma once

#include <cstdint>

#include "game_types.h"

// 重置一局游戏，同时设置模式和难度。
void game_reset(GameState& state, PlayMode mode, Difficulty difficulty);

// 按指定行列落子；如果越界、落在非空位置、或游戏已结束，会返回 false。
bool game_apply_move(GameState& state, int row, int col);

// 当前是否轮到 AI 落子。
bool game_is_ai_turn(const GameState& state);

// 根据难度选择 AI 的下一步。
Move game_choose_ai_move(GameState& state);

// 把难度枚举转换成界面显示用的英文字符串。
const char* game_difficulty_name(Difficulty difficulty);

// 混入一点按键时序，让 Easy / Normal 模式不要每次都像完全固定脚本。
void game_mix_random_seed(uint32_t value);
